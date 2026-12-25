# Stage 0's pass mark: two people's work, each in a Git worktree of its own, merges with no
# conflict.
# tools/dev.ps1 test merge runs it, after a build.

$ErrorActionPreference = 'Stop'

$orrery = "$PSScriptRoot\..\build\dev\orrery.exe"
$sample = "$PSScriptRoot\..\samples\minimal"
$scratch = Join-Path ([IO.Path]::GetTempPath()) "orrery merge $PID"
$lamp = 'e_kk91haf11gg0'
$door = 'e_ddykaf3a78p6'
$check = 'setting up'

# Either one would send Git to another repository than the one it's given, and a hook can leave
# them.
Remove-Item Env:GIT_DIR, Env:GIT_WORK_TREE -ErrorAction SilentlyContinue

function Confirm-That($condition, $failure) {
    if (-not $condition) { throw $failure }
}

function Invoke-Git($folder, [string[]]$arguments) {
    git -C $folder @arguments
    Confirm-That ($LASTEXITCODE -eq 0) "git $arguments ended with code $LASTEXITCODE"
}

# orrery finds its project from the folder it's started in. No hub is running in any of these.
function Invoke-Orrery($folder, [string[]]$arguments) {
    Push-Location -LiteralPath $folder
    try { $said = & $orrery @arguments } finally { Pop-Location }
    Confirm-That ($LASTEXITCODE -eq 0) "orrery $arguments ended with code $LASTEXITCODE`: $said"
    $said
}

# Makes one object and changes one value on another, as one person, and commits both.
function Add-Work($folder, $maker, $made, $object, $path, $value) {
    $create = 'object.create', "name=$made", 'scene=Room', '--maker', $maker
    $set = 'object.set', "id=$object", "path=$path", "value=$value", '--maker', $maker
    $null = Invoke-Orrery $folder $create
    $null = Invoke-Orrery $folder $set
    Invoke-Git $folder 'add', '-A'
    Invoke-Git $folder 'commit', '-qm', "Add the $made"
    # A merge of two commits that changed nothing would pass too.
    $changed = @(Invoke-Git $folder 'diff', '--name-only', 'HEAD~1', 'HEAD')
    Confirm-That ($changed.Count -eq 2) "$maker's commit changed $($changed.Count) files and not 2"
}

try {
    $root = [IO.Path]::GetFullPath("$PSScriptRoot\..\")
    $inside = [IO.Path]::GetFullPath($scratch).StartsWith($root, 'OrdinalIgnoreCase')
    Confirm-That (-not $inside) "$scratch is inside this repository, so Git isn't run there"

    $check = '1, the sample is committed in a repository of its own'
    $main = Join-Path $scratch 'main'
    $null = New-Item -ItemType Directory -Path $scratch
    Copy-Item -LiteralPath $sample -Destination $main -Recurse
    Invoke-Git $main 'init', '-q'
    # CI's machine has no identity, and a laptop may sign commits.
    Invoke-Git $main 'config', 'user.name', 'Nobody'
    Invoke-Git $main 'config', 'user.email', 'nobody@example.invalid'
    Invoke-Git $main 'config', 'commit.gpgsign', 'false'
    # Git for Windows usually has this on. Set here, the sample's .gitattributes is put to the test
    # on every machine.
    Invoke-Git $main 'config', 'core.autocrlf', 'true'
    Invoke-Git $main 'add', '-A'
    Invoke-Git $main 'commit', '-qm', 'The sample'
    $tracked = Invoke-Git $main 'ls-files'
    $kept = $tracked -ccontains '.gitattributes'
    Confirm-That $kept "the sample's .gitattributes wasn't committed"

    $check = '2, two worktrees'
    $a = Join-Path $scratch 'a'
    $b = Join-Path $scratch 'b'
    Invoke-Git $main 'worktree', 'add', '-q', $a, '-b', 'a'
    Invoke-Git $main 'worktree', 'add', '-q', $b, '-b', 'b'

    $check = '3, ada adds a table and dims the lamp'
    Add-Work $a 'ada' 'Table' $lamp 'light.lumens' '450'

    $check = '4, bram adds a chair and moves the door'
    Add-Work $b 'bram' 'Chair' $door 'transform.position' '[2,0,0]'

    $check = '5, the two merge without a conflict'
    Invoke-Git $a 'merge', '-q', '--no-edit', 'b'
    $status = Invoke-Git $a 'status', '--porcelain'
    Confirm-That (-not $status) "the merge left: $status"
    foreach ($each in Invoke-Git $a 'ls-files', '*.json') {
        $bytes = [IO.File]::ReadAllBytes((Join-Path $a $each))
        Confirm-That ($bytes -notcontains 13) "$each has a CR in it after the merge"
    }

    $check = '6, the merged project is sound'
    $said = "$(Invoke-Orrery $a 'validate')"
    Confirm-That ($said -ceq 'no problems') "validate said: $said"

    $check = '7, the merged project holds both people''s work'
    $listed = Invoke-Orrery $a 'object.list', '--maker', 'ada' | ConvertFrom-Json
    $names = ($listed.objects.name | Sort-Object) -join ' '
    Confirm-That ($names -ceq 'Chair Door Lamp Room Table') "object.list shows $names"
    $held = Invoke-Orrery $a 'object.get', "id=$lamp", '--maker', 'ada' | ConvertFrom-Json
    Confirm-That ($held.light.lumens -eq 450) "the lamp's lumens are $($held.light.lumens)"
    $held = Invoke-Orrery $a 'object.get', "id=$door", '--maker', 'ada' | ConvertFrom-Json
    $position = @($held.transform.position | ForEach-Object { [double]$_ }) -join ' '
    Confirm-That ($position -ceq '2 0 0') "the door is at $position"

    # Shows that the merge above could have failed.
    $check = '8, two values for one lamp conflict, in its file and no other'
    foreach ($each in @($a, '500'), @($b, '600')) {
        $set = 'object.set', "id=$lamp", 'path=light.lumens', "value=$($each[1])", '--maker', 'ada'
        $null = Invoke-Orrery $each[0] $set
        Invoke-Git $each[0] 'commit', '-qam', 'Change the lamp'
    }
    $null = git -C $a merge -q --no-edit b
    Confirm-That ($LASTEXITCODE -eq 1) "git merge ended with code $LASTEXITCODE and not 1"
    $conflicted = "$(Invoke-Git $a 'diff', '--name-only', '--diff-filter=U')"
    $wanted = "scenes/s_8xshnvnfwaxp/objects/$lamp.json"
    Confirm-That ($conflicted -ceq $wanted) "the conflict was in: $conflicted"

    Write-Host 'merge: every check passed'
    exit 0
} catch {
    Write-Host "merge failed at check $check. $_" -ForegroundColor Red
    exit 1
} finally {
    Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
}
