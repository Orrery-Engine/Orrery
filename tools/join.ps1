#Requires -Version 7
# Joins finished pull requests into one, so that GitHub tests them together once.
#   tools/join.ps1 108 111
# They go in by a merge commit each, in the order given. If one can't, nothing is pushed or opened.
# It never merges a pull request, moves a branch that's there already or edits an issue. Reading the
# work and merging it stay with the chief engineer.
param([Parameter(Mandatory, ValueFromRemainingArguments)][int[]]$numbers)

$ErrorActionPreference = 'Stop'

# What the Checked row of a draft's box has to begin with. Any other draft isn't finished.
$finished = 'Finished, waiting to be joined'


# Asks GitHub something and gives back its answer.
function Get-Answer([string[]]$words) {
    $said = gh @words
    if ($LASTEXITCODE) { throw "GitHub didn't answer this: gh $words" }

    ($said -join "`n") | ConvertFrom-Json
}


# How a job of a run ended, or nothing when the run hasn't got it. A workflow that ci.yml calls shows
# as "build / build", and as "build" when it was skipped.
function Get-Ending($run, $name) {
    $job = $run.jobs | Where-Object { $_.name -ceq $name -or $_.name -clike "$name / *" }
    @($job)[0].conclusion
}


# Whether a commit is in another's history.
function Test-Inside($commit, $other) {
    git merge-base --is-ancestor $commit $other
    if ($LASTEXITCODE -gt 1) { throw "Git couldn't compare $commit with $other." }

    $LASTEXITCODE -eq 0
}


# What GitHub knows of a pull request: its last commit, its issue lines, how its own tests went, and
# every reason it can't be joined.
function Read-Member($number) {
    $fields = 'number,title,body,state,isDraft,baseRefName,headRefOid'
    $pull = Get-Answer 'pr', 'view', $number, '--json', $fields
    $faults = [Collections.Generic.List[string]]::new()

    if ($pull.state -cne 'OPEN') { $faults.Add("it's $($pull.state.ToLower())") }
    if ($pull.baseRefName -cne 'main') { $faults.Add("it's aimed at $($pull.baseRefName)") }

    # The template's comments name the same lines, so comments come out before anything is read.
    $body = $pull.body -replace '<!--[\s\S]*?-->'
    $checked = [regex]::Match($body, '(?m)^\|\s*\*\*Checked\*\*\s*\|[ \t]*(.*)$').Groups[1].Value
    if ($pull.isDraft -and -not $checked.StartsWith($finished, 'Ordinal')) {
        $faults.Add("it's a draft, and the Checked row of its box doesn't begin with '$finished'")
    }

    # As issue.ps1 reads them for CI.
    $line = '(?im)^[ \t]*(?:[-*+][ \t]+)?((?:closes|fixes|part of) #\d+|no issue:[ \t]*\S.*)'
    $issues = @([regex]::Matches($body, $line) | ForEach-Object { $_.Groups[1].Value.Trim() })

    $list = 'run', 'list', '--commit', $pull.headRefOid, '--workflow', 'ci.yml',
        '--event', 'pull_request', '--json', 'databaseId,createdAt'
    $runs = @(Get-Answer $list | Sort-Object createdAt -Descending | ForEach-Object {
            $jobs = (Get-Answer 'run', 'view', $_.databaseId, '--json', 'jobs').jobs
            [pscustomobject]@{ createdAt = $_.createdAt; jobs = $jobs }
        })
    if (-not $runs) { $faults.Add('its last commit has no checks') }

    # Only the newest run counts for these, as an older one may have read an older description.
    foreach ($name in 'rules', 'lint') {
        if ($runs -and (Get-Ending $runs[0] $name) -cne 'success') {
            $faults.Add("its $name isn't green")
        }
    }

    # A draft's newest run skips the build, so its tests may be in an older run of the same commit.
    $tested = $runs | Where-Object { (Get-Ending $_ 'build') -cin 'success', 'failure' } |
        Select-Object -First 1
    if ($tested -and (Get-Ending $tested 'build') -ceq 'failure') {
        $faults.Add('its own tests failed')
    }

    [pscustomobject]@{
        number   = $pull.number
        title    = $pull.title
        draft    = $pull.isDraft
        commit   = $pull.headRefOid
        issues   = $issues
        faults   = $faults
        testedAt = $tested.createdAt
        # gate passes with no build only when nothing in the change can alter it.
        untested = -not $tested -and $runs -and (Get-Ending $runs[0] 'gate') -cne 'success'
        inside   = 0 # the earlier member that already carries this one
    }
}


# One sentence on what a member's own tests are worth, now that main is where it is.
function Get-Tested($member, $main, $moved) {
    if ($member.testedAt) {
        if ([DateTimeOffset]$member.testedAt -lt $moved) {
            return 'Its own tests last ran before main moved.'
        }
        return 'Its own tests passed on main as it is now.'
    }
    if (-not $member.untested) { return 'It changes nothing that gets tested.' }

    if (Test-Inside $main $member.commit) {
        return 'GitHub has not tested this commit. Its branch has the newest main.'
    }
    'GitHub has not tested this commit, and its branch does not have the newest main.'
}


$encoding = [Console]::OutputEncoding
Push-Location "$PSScriptRoot/.."
try {
    # Titles come back in UTF-8, whatever the terminal is set to.
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

    if (@($numbers | Select-Object -Unique).Count -lt $numbers.Count) {
        throw 'A pull request is named twice.'
    }
    if ($numbers.Count -lt 2) { throw 'Joining takes two or more pull requests.' }

    $members = @($numbers | ForEach-Object { Read-Member $_ })
    $refused = @(foreach ($member in $members) {
            foreach ($fault in $member.faults) { "Pull request $($member.number): $fault." }
        })
    if ($refused) { throw ($refused -join "`n") }

    # The commits whose checks were read, by name, so that one pushed since can't slip in.
    git fetch --quiet origin '+refs/heads/main:refs/remotes/origin/main' $members.commit
    if ($LASTEXITCODE) { throw "Git couldn't fetch main and the members." }
    $main = git rev-parse origin/main
    $moved = [DateTimeOffset](git log -1 --format=%cI $main)

    # The first issue's number goes in front, as it does on every branch.
    $issues = @($members.issues | Select-Object -Unique)
    $first = [regex]::Match("$issues", '#(\d+)').Groups[1].Value
    $branch = "$first-join-$($numbers -join '-')".TrimStart('-')
    $taken = git ls-remote --heads origin "refs/heads/$branch"
    if ($LASTEXITCODE) { throw "Git couldn't ask which branches there are." }
    if ($taken) {
        throw "The branch $branch is taken. A late fix goes into it by an ordinary merge."
    }

    # The merges are made without a checkout, so nobody's folder changes and a clash leaves nothing.
    $joined = $main
    foreach ($member in $members) {
        $name = "Pull request $($member.number)"
        if (Test-Inside $member.commit $main) { throw "${name}: main already has all of it." }

        if (Test-Inside $member.commit $joined) {
            $carrier = $members | Where-Object { Test-Inside $member.commit $_.commit }
            $member.inside = @($carrier)[0].number
            continue
        }

        $merge = 'merge-tree', '--write-tree', '--name-only', $joined, $member.commit
        $tree = @(git -c core.quotePath=false @merge)
        if ($LASTEXITCODE -gt 1) { throw "${name}: Git couldn't merge it." }
        if ($LASTEXITCODE) {
            # The tree comes first, then a file on each line up to an empty one.
            $files = $tree[1..($tree.IndexOf('') - 1)] -join ', '
            git merge-tree --write-tree --quiet $main $member.commit
            $with = if ($LASTEXITCODE) { 'main' } else { 'the ones before it' }
            throw "${name}: it clashes with $with in $files."
        }

        $message = "Bring in pull request $($member.number)"
        $joined = git commit-tree $tree[0] -p $joined -p $member.commit -m $message
        if ($LASTEXITCODE) { throw "${name}: Git couldn't make its merge commit." }
    }

    $told = foreach ($member in $members) {
        $kind = if ($member.draft) { ', a draft' }
        $where = if ($member.inside) { " It was already in $($member.inside)." }
        $tested = Get-Tested $member $main $moved
        $last = "Last commit $($member.commit.Substring(0, 10))$kind."
        "- #$($member.number), $($member.title). $last$where $tested"
    }

    $title = "Several: Bring in $($members.Count) finished jobs with one run"
    $size = (git diff --shortstat $main $joined).Trim()
    $body = @"
| | |
| --- | --- |
| **Part** | Several |
| **Department** | Several, named on each pull request below |
| **Checked** | Each one's own lint and rules passed. Not built or tested together before this |
| **Size** | $size |

$($issues -join "`n")

These are finished jobs, joined so that GitHub tests them together once. Each came in by a merge commit, with no clash, and nothing else was added.

$($told -join "`n")

If ``gate`` is red, close this and join them again without the one at fault.
"@

    git push --quiet origin "${joined}:refs/heads/$branch"
    if ($LASTEXITCODE) { throw "Git couldn't push $branch, so nothing was opened." }

    $create = 'pr', 'create', '--base', 'main', '--head', $branch, '--title', $title, '--body-file', '-'
    $address = $body | gh @create
    if ($LASTEXITCODE) {
        throw "The branch $branch is pushed, but GitHub didn't open its pull request. " +
            'Delete the branch before you try again.'
    }
    $address = @($address)[-1]
    $opened = ($address -split '/')[-1]

    "Opened $address"
    ''
    $told
    ''
    'Once it has merged, each of these says True. A member GitHub still shows as open got a commit'
    'after it was joined.'
    '    git fetch origin'
    foreach ($member in $members) {
        "    git merge-base --is-ancestor $($member.commit) origin/main; `$?"
    }
    ''
    'Lines to paste then. An issue with a Closes line closes itself.'
    foreach ($member in $members) {
        foreach ($issue in $member.issues | Where-Object { $_ -match '^part of' }) {
            "    issue $($issue -replace '\D'): - [x] $($member.title) (#$($member.number), in #$opened)"
        }
    }
    exit 0
} catch {
    "$_"
    'Nothing was merged.'
    exit 1
} finally {
    [Console]::OutputEncoding = $encoding
    Pop-Location
}
