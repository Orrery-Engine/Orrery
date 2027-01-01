# Joins made-up pull requests with tools/join.ps1, in a repository of its own and with a stand-in
# for GitHub. The rules job runs it, and it can be run by itself: pwsh tests/join.ps1

$ErrorActionPreference = 'Stop'

$scratch = Join-Path ([IO.Path]::GetTempPath()) "orrery join $PID"
$hub = Join-Path $scratch 'hub.git'
$work = Join-Path $scratch 'work'
$finished = 'Finished, waiting to be joined'

# When main last moved. A run made before it tested against an older main.
$moved = '2026-12-26T10:00:00Z'
$before = '2026-12-26T09:00:00Z'
$after = '2026-12-26T11:00:00Z'

$failures = [Collections.Generic.List[string]]::new()
$cases = 0

# What the stand-in answers from, and what it was asked to do. It's all in one table, as a function
# called from join.ps1 would find a variable of join.ps1's by the same name first.
$github = @{
    pulls    = @{}
    runs     = @{}
    asked    = [Collections.Generic.List[string]]::new()
    opened   = $null  # the pull request it was asked to open
    refusing = $false # whether it won't open one
}


function Confirm-That($passed, $name, $said) {
    $script:cases++
    if (-not $passed) { $failures.Add("$name`n    it said: $($said -join "`n    ")") }
}


function Invoke-Git([string[]]$words) {
    $said = git -C $work @words
    if ($LASTEXITCODE) { throw "git $words ended with code $LASTEXITCODE" }
    $said
}


# Stands in for GitHub's own command. join.ps1 finds this before the real one, as it's called from
# here, so nothing in this file can reach the real repository.
function gh {
    $github.asked.Add("$($args[0]) $($args[1])")
    $global:LASTEXITCODE = 0

    switch ("$($args[0]) $($args[1])") {
        'pr view' {
            $pull = $github.pulls[[int]$args[2]]
            if ($pull) { return $pull | ConvertTo-Json }
        }
        'run list' {
            $commit = $args[$args.IndexOf('--commit') + 1]
            $listed = @($github.runs.Values | Where-Object commit -EQ $commit)
            return ConvertTo-Json @($listed | Select-Object databaseId, createdAt)
        }
        'run view' { return $github.runs[[int]$args[2]] | ConvertTo-Json -Depth 4 }
        'pr create' {
            if (-not $github.refusing) {
                $github.opened = @{ words = $args; body = $input -join "`n" }
                return 'https://github.com/nobody/made-up/pull/900'
            }
        }
    }
    $global:LASTEXITCODE = 1
}


# Adds a run of the checks on a commit, with each job's ending.
function Add-Run($commit, $at, $ended) {
    $number = $github.runs.Count + 1
    $jobs = foreach ($name in $ended.Keys) {
        @{ name = $name; status = 'completed'; conclusion = $ended[$name] }
    }
    $github.runs[$number] = @{
        databaseId = $number; commit = $commit; createdAt = $at; jobs = @($jobs)
    }
}


# Makes a branch from another with one file written, and an open pull request for it. Its checks
# passed, on main as it is now.
function Add-Pull($number, $file, $text, $from = 'main', $issue = 'Part of #9') {
    Invoke-Git 'checkout', '-q', '-b', "branch-$number", $from
    Set-Content (Join-Path $work $file) $text
    Invoke-Git 'add', '-A'
    Invoke-Git 'commit', '-qm', "Write $file for $number"
    Invoke-Git 'push', '-q', 'origin', "branch-$number", "HEAD:refs/pull/$number/head"
    $commit = Invoke-Git 'rev-parse', 'HEAD'
    Invoke-Git 'checkout', '-q', 'main'

    $github.pulls[$number] = @{
        number = $number; title = "World: Write $file"; state = 'OPEN'; isDraft = $false
        baseRefName = 'main'; headRefOid = $commit
        body = "| | |`n| --- | --- |`n| **Checked** | Its tests pass |`n`n$issue"
    }
    Add-Run $commit $after ([ordered]@{
            'rules / rules' = 'success'; 'lint / lint' = 'success'
            'build / build' = 'success'; 'gate' = 'success'
        })
}


# Makes a pull request a draft, with this in the Checked row of its box.
function Set-Draft($number, $checked) {
    $github.pulls[$number].isDraft = $true
    $github.pulls[$number].body = "| **Checked** | $checked |`n`nPart of #9"
}


# Takes away the runs a pull request has, and gives it one that ended this way.
function Set-Run($number, $at, $rules, $lint, $build, $gate) {
    $commit = $github.pulls[$number].headRefOid
    foreach ($key in @($github.runs.Keys)) {
        if ($github.runs[$key].commit -ceq $commit) { $github.runs[$key].commit = 'nobody' }
    }
    Add-Run $commit $at ([ordered]@{
            'rules / rules' = $rules; 'lint / lint' = $lint; 'build / build' = $build
            'gate' = $gate
        })
}


# Every branch and pull request on the made-up GitHub, a line each.
function Get-Remote { @(git -C $hub for-each-ref '--format=%(refname) %(objectname)') }


function Invoke-Join([int[]]$numbers) {
    $github.opened = $null
    $github.asked.Clear()
    & "$work/tools/join.ps1" @numbers *>&1 | ForEach-Object { "$_" }
}


# A join that has to be turned away, for a reason with these words in it, with nothing left behind.
function Confirm-Refused($name, [int[]]$numbers, [string[]]$words) {
    $was = Get-Remote
    $said = @(Invoke-Join $numbers)
    $code = $LASTEXITCODE
    $missing = @($words | Where-Object { -not "$said".Contains($_) })
    $same = "$was" -ceq "$(Get-Remote)"
    Confirm-That ($code -eq 1 -and -not $missing -and $same -and -not $github.opened) $name $said
}


try {
    $null = New-Item -ItemType Directory $scratch
    git init -q --bare -b main $hub
    git init -q -b main $work
    Invoke-Git 'config', 'user.name', 'Nobody'
    Invoke-Git 'config', 'user.email', 'nobody@example.invalid'
    Invoke-Git 'config', 'commit.gpgsign', 'false'
    Invoke-Git 'config', 'core.autocrlf', 'false'
    Invoke-Git 'remote', 'add', 'origin', $hub

    $null = New-Item -ItemType Directory "$work/tools"
    Copy-Item "$PSScriptRoot/../tools/join.ps1" "$work/tools"
    Set-Content "$work/lamp.txt" 'off'
    Invoke-Git 'add', '-A'
    $env:GIT_COMMITTER_DATE = $moved
    Invoke-Git 'commit', '-qm', 'Begin'
    $env:GIT_COMMITTER_DATE = $null
    Invoke-Git 'push', '-q', 'origin', 'main'

    Add-Pull 1 'door.txt' 'open'
    Add-Pull 2 'window.txt' 'shut' 'main' 'Closes #12'
    Add-Pull 3 'lamp.txt' 'red'
    Add-Pull 4 'lamp.txt' 'blue'
    # Carries 1, as a branch cut from another job's does.
    Add-Pull 5 'step.txt' 'worn' 'branch-1'

    # Two that join.
    $was = Get-Remote
    $said = @(Invoke-Join 1, 2)
    Confirm-That ($LASTEXITCODE -eq 0 -and $github.opened) 'two finished pull requests join' $said

    $new = @(Get-Remote | Where-Object { $_ -cnotin $was })
    $gone = @($was | Where-Object { $_ -cnotin (Get-Remote) })
    $right = $new.Count -eq 1 -and $new[0].StartsWith('refs/heads/9-join-1-2 ')
    Confirm-That ($right -and -not $gone) 'one new branch is pushed and nothing else moves' $new

    $subjects = @(git -C $hub log --first-parent --merges --format=%s 9-join-1-2)
    $wanted = 'Bring in pull request 2', 'Bring in pull request 1'
    Confirm-That ("$subjects" -ceq "$wanted") 'each comes in by a merge commit in order' $subjects

    $files = @(git -C $hub ls-tree --name-only 9-join-1-2)
    $both = $files -ccontains 'door.txt' -and $files -ccontains 'window.txt'
    Confirm-That $both 'the joined branch holds the work of both' $files

    $body = $github.opened.body
    $issues = $body -cmatch '(?m)^Part of #9$' -and $body -cmatch '(?m)^Closes #12$'
    Confirm-That $issues 'every issue line of a member is carried over' $body
    Confirm-That ($body.Contains('#1, World: Write door.txt')) 'the members are named' $body
    $words = $github.opened.words
    Confirm-That ($words -cnotcontains '--draft') 'it opens ready' "$words"

    $short = $github.pulls[1].headRefOid.Substring(0, 10)
    Confirm-That ("$said".Contains($short)) 'each last commit is shown' $said
    $check = "git merge-base --is-ancestor $($github.pulls[2].headRefOid) origin/main"
    Confirm-That ("$said".Contains($check)) 'the check for afterwards is shown' $said
    $line = '- [x] World: Write door.txt (#1, in #900)'
    Confirm-That ("$said".Contains($line)) 'the line to paste is shown' $said

    $allowed = 'pr view', 'run list', 'run view', 'pr create'
    $others = @($github.asked | Where-Object { $_ -cnotin $allowed })
    $once = @($github.asked | Where-Object { $_ -ceq 'pr create' }).Count -eq 1
    Confirm-That ($once -and -not $others) 'GitHub is asked for nothing but to open one' $github.asked

    Confirm-Refused 'a branch name that is taken is refused' (1, 2) '9-join-1-2 is taken'

    # Members that are turned away.
    Confirm-Refused 'one by itself is refused' (, 1) 'two or more'
    Confirm-Refused 'the same one twice is refused' (1, 1) 'twice'
    Confirm-Refused 'one GitHub has not got is refused' (1, 77) '77'
    Confirm-Refused 'a clash names the member and the file' (3, 4) 'Pull request 4', 'lamp.txt'

    $github.pulls[2].state = 'CLOSED'
    Confirm-Refused 'a closed one is refused' (1, 2) 'Pull request 2', 'closed'
    $github.pulls[2].state = 'OPEN'

    $github.pulls[2].baseRefName = 'branch-1'
    Confirm-Refused 'one aimed at another branch is refused' (1, 2) 'Pull request 2', 'branch-1'
    $github.pulls[2].baseRefName = 'main'

    Set-Run 2 $after 'success' 'failure' 'success' 'failure'
    Confirm-Refused 'red lint is refused' (3, 2) 'Pull request 2', 'lint'
    Set-Run 2 $after 'failure' 'success' 'skipped' 'failure'
    Confirm-Refused 'red rules are refused' (3, 2) 'Pull request 2', 'rules'
    Set-Run 2 $after 'success' 'success' 'failure' 'failure'
    Confirm-Refused 'one whose own tests failed is refused' (3, 2) 'Pull request 2', 'tests failed'

    # An older green run of the same commit doesn't count for a newer red one.
    Set-Run 2 $before 'success' 'success' 'success' 'success'
    $ended = @{ 'rules / rules' = 'success'; 'lint / lint' = 'failure' }
    Add-Run $github.pulls[2].headRefOid $after $ended
    Confirm-Refused 'the newest run is the one that counts' (3, 2) 'Pull request 2', 'lint'

    foreach ($run in $github.runs.Values) {
        if ($run.commit -ceq $github.pulls[2].headRefOid) { $run.commit = 'nobody' }
    }
    Confirm-Refused 'one with no checks is refused' (3, 2) 'Pull request 2', 'no checks'
    Set-Run 2 $before 'success' 'success' 'success' 'success'

    # Drafts.
    Set-Draft 4 'Its tests pass'
    Confirm-Refused 'a draft that does not say so is refused' (1, 4) 'Pull request 4', $finished
    Set-Draft 4 "Not $finished"
    Confirm-Refused 'a draft with more in front of the words is refused' (1, 4) 'Pull request 4'
    Set-Draft 4 'Its tests pass'
    $comment = "<!--`n| **Checked** | $finished |`n-->`n"
    $github.pulls[4].body = $comment + $github.pulls[4].body
    Confirm-Refused 'the words in a comment do not count' (1, 4) 'Pull request 4'

    Set-Draft 4 "$finished. Its tests pass on the laptop"
    Set-Run 4 $after 'success' 'success' 'skipped' 'failure'
    $said = @(Invoke-Join 4, 2)
    Confirm-That ($LASTEXITCODE -eq 0) 'a draft that says it is finished joins' $said
    Confirm-That ("$said".Contains('GitHub has not tested')) 'an untested one is pointed out' $said
    Confirm-That ("$said".Contains('before main moved')) 'one tested on an older main is pointed out' $said

    # Main moves on, so nobody's branch has the newest of it any more.
    Add-Pull 6 'roof.txt' 'red'
    Set-Content "$work/floor.txt" 'oak'
    Invoke-Git 'add', '-A'
    Invoke-Git 'commit', '-qm', 'Lay a floor'
    Invoke-Git 'push', '-q', 'origin', 'main'
    # The folder it's run from hasn't heard, as on a laptop nobody has fetched on.
    Invoke-Git 'reset', '-q', '--hard', 'HEAD~1'
    $said = @(Invoke-Join 4, 6)
    $behind = $LASTEXITCODE -eq 0 -and "$said".Contains('does not have the newest main')
    Confirm-That $behind 'an untested one behind main is pointed out' $said
    $files = @(git -C $hub ls-tree --name-only 9-join-4-6)
    Confirm-That ($files -ccontains 'floor.txt') 'the join starts from the newest main' $files
    Invoke-Git 'reset', '-q', '--hard', 'origin/main'

    # One that carries another.
    $said = @(Invoke-Join 5, 1)
    $told = "$said".Contains('already in 5') -and $github.opened.body.Contains('#1, World')
    Confirm-That ($LASTEXITCODE -eq 0 -and $told) 'one that another carries is still listed' $said

    Invoke-Git 'merge', '-q', '--no-edit', 'branch-1'
    Invoke-Git 'push', '-q', 'origin', 'main'
    Confirm-Refused 'one that main already has is refused' (1, 6) 'Pull request 1', 'main already'

    # GitHub not opening the pull request leaves a branch, and it has to say so.
    $github.refusing = $true
    $said = @(Invoke-Join 2, 6)
    $told = "$said".Contains('12-join-2-6 is pushed')
    Confirm-That ($LASTEXITCODE -eq 1 -and $told) 'a branch left behind is owned up to' $said
} finally {
    $env:GIT_COMMITTER_DATE = $null
    if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Recurse -Force }
}

foreach ($failure in $failures) { "failed: $failure" }
"$($cases - $failures.Count) of $cases join cases passed."
exit [int]($failures.Count -gt 0)
