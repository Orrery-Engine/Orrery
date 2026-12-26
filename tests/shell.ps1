# The developer shell that tools/shell.ps1 remembers is the one that entering it gives, and the file
# it's kept in holds nothing else of the session. tools/dev.ps1 test shell runs it, after a build.

$ErrorActionPreference = 'Stop'

$shell = "$PSScriptRoot\..\tools\shell.ps1"
$scratch = Join-Path ([IO.Path]::GetTempPath()) "orrery shell $PID"
$saved = "$scratch\saved"
$powershell = (Get-Process -Id $PID).Path
$failures = [Collections.Generic.List[string]]::new()

# What a session started from the Start menu has, near enough. Everything else is taken away, so
# that no case starts inside a developer shell and no value of the caller's reaches a file here.
$ordinary = 'ALLUSERSPROFILE', 'APPDATA', 'CommonProgramFiles', 'CommonProgramFiles(x86)',
    'CommonProgramW6432', 'COMPUTERNAME', 'ComSpec', 'HOMEDRIVE', 'HOMEPATH', 'LOCALAPPDATA',
    'NUMBER_OF_PROCESSORS', 'OS', 'PATHEXT', 'PROCESSOR_ARCHITECTURE', 'ProgramData',
    'ProgramFiles', 'ProgramFiles(x86)', 'ProgramW6432', 'PSModulePath', 'PUBLIC', 'SystemDrive',
    'SystemRoot', 'TEMP', 'TMP', 'USERDOMAIN', 'USERNAME', 'USERPROFILE', 'windir'


function Confirm-That($passed, $failure) {
    if (-not $passed) {
        $failures.Add($failure)
    }
}


# Runs shell.ps1 in a process of its own. Gives back the variables it ended with and where cl is.
function Get-Start($folder) {
    $said = "$scratch\said.json"
    Remove-Item -LiteralPath $said -ErrorAction SilentlyContinue

    $null = & $powershell -NoProfile -File "$scratch\start.ps1" $shell $folder $said
    if ($LASTEXITCODE) {
        throw "a start ended with code $LASTEXITCODE"
    }

    Get-Content -LiteralPath $said -Raw -Encoding UTF8 | ConvertFrom-Json
}


function Get-Saved($folder) {
    @(Get-ChildItem -LiteralPath $folder -File -ErrorAction SilentlyContinue)
}


$whole = [Environment]::GetEnvironmentVariables()
try {
    foreach ($name in @($whole.Keys)) {
        if ($ordinary -notcontains $name) {
            [Environment]::SetEnvironmentVariable($name, $null)
        }
    }

    $path = @(
        [Environment]::GetEnvironmentVariable('Path', 'Machine')
        [Environment]::GetEnvironmentVariable('Path', 'User')
    ) -join ';'

    $null = New-Item -ItemType Directory -Path $scratch
    Set-Content -LiteralPath "$scratch\start.ps1" -Value @'
param($shell, $folder, $said)
$ErrorActionPreference = 'Stop'

& $shell -folder $folder

$held = @{}
foreach ($each in Get-ChildItem Env:) {
    $held[$each.Name] = $each.Value
}
$compiler = (Get-Command cl.exe -ErrorAction SilentlyContinue).Source

@{ variables = $held; compiler = $compiler } |
    ConvertTo-Json |
    Set-Content -LiteralPath $said -Encoding UTF8
'@

    # A token, and a folder on PATH, that only the sessions before the third one have.
    $token = [guid]::NewGuid().ToString('n')
    $secret = "ORRERY_TOKEN_$token"
    $private = [guid]::NewGuid().ToString('n')
    [Environment]::SetEnvironmentVariable($secret, "value$token")
    $env:Path = "$path;$scratch\$private"

    $entered = Get-Start $saved
    Confirm-That $entered.compiler 'cl is not found after entering the shell'
    $count = (Get-Saved $saved).Count
    Confirm-That ($count -eq 1) 'entering the shell saved no file, or more than one'

    $text = (Get-Saved $saved | Get-Content -Raw) -join ''
    Confirm-That (-not $text.Contains($secret)) "a secret variable's name is in the saved file"
    Confirm-That (-not $text.Contains("value$token")) (
        "a secret variable's value is in the saved file"
    )
    Confirm-That (-not $text.Contains($private)) "the session's own PATH is in the saved file"

    $remembered = Get-Start $saved
    $names = @($entered.variables.PSObject.Properties.Name) +
        @($remembered.variables.PSObject.Properties.Name) | Sort-Object -Unique
    $differing = @($names | Where-Object { $entered.variables.$_ -cne $remembered.variables.$_ })
    Confirm-That (-not $differing) "a remembered shell differs in: $($differing -join ', ')"

    [Environment]::SetEnvironmentVariable($secret, $null)
    $env:Path = "$path;$scratch\another"
    $later = Get-Start $saved
    $entries = $later.variables.Path -split ';'
    Confirm-That $later.compiler 'cl is not found after a remembered shell'
    Confirm-That ($entries -contains "$scratch\another") (
        "a remembered shell lost the session's PATH"
    )
    Confirm-That ($entries -notcontains "$scratch\$private") (
        "a remembered shell brought another's PATH"
    )

    # Marked in the file, so that a start which reads it shows the mark and one that enters doesn't.
    $file = (Get-Saved $saved)[0].FullName
    $marked = Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    $marked.variables | Add-Member -NotePropertyName 'ORRERY_REMEMBERED' -NotePropertyValue 'yes'
    $marked | ConvertTo-Json | Set-Content -LiteralPath $file
    $second = Get-Start $saved
    Confirm-That ($second.variables.ORRERY_REMEMBERED -eq 'yes') (
        'a second start entered the shell again'
    )

    $env:VSCMD_ARG_TGT_ARCH = 'x86'
    $again = Get-Start $saved
    Confirm-That ($again.variables.VSCMD_ARG_TGT_ARCH -eq 'x64') (
        'an x86 shell is not entered as x64'
    )
    Confirm-That (-not $again.variables.ORRERY_REMEMBERED) 'an x86 shell was given a saved one'
    $null = Get-Start "$scratch\from x86"
    Confirm-That (-not (Get-Saved "$scratch\from x86")) 'something was saved from an x86 shell'

    $env:VSCMD_ARG_TGT_ARCH = 'x64'
    $left = Get-Start "$scratch\from x64"
    Confirm-That (-not $left.compiler) 'an x64 shell was entered a second time'
    Confirm-That (-not (Get-Saved "$scratch\from x64")) 'something was saved from an x64 shell'
    $env:VSCMD_ARG_TGT_ARCH = $null

    $env:INCLUDE = "$scratch\include"
    $included = Get-Start $saved
    Confirm-That ((Get-Saved $saved).Count -eq 2) 'a changed INCLUDE got no file of its own'
    Confirm-That (($included.variables.INCLUDE -split ';') -contains "$scratch\include") (
        "the session's INCLUDE is lost"
    )
    $env:INCLUDE = $null

    # Another worktree can hold another shell.ps1, and neither may read what the other saved.
    Copy-Item -LiteralPath $shell -Destination "$scratch\edited.ps1"
    Add-Content -LiteralPath "$scratch\edited.ps1" -Value '# Edited.'
    $original = $shell
    $shell = "$scratch\edited.ps1"
    $null = Get-Start $saved
    Confirm-That ((Get-Saved $saved).Count -eq 3) 'an edited shell.ps1 got no file of its own'
    $shell = $original

    Set-Content -LiteralPath $file -Value 'not json {'
    $mended = Get-Start $saved
    Confirm-That $mended.compiler 'cl is not found after a damaged file'
    $written = try {
        Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    } catch {
        $null
    }
    Confirm-That $written.variables 'a damaged file was not written again'

    # Windows PowerShell drops an empty variable on entering, and agents' sessions have some. Only
    # a newer PowerShell can make one, so run from Windows PowerShell this case can't fail.
    [Environment]::SetEnvironmentVariable('ORRERY_EMPTY', '')
    $current = $powershell
    $powershell = 'powershell.exe'
    $null = Get-Start "$scratch\from empty"
    Confirm-That (Get-Saved "$scratch\from empty") 'an empty variable stopped the shell being saved'
    $powershell = $current

    # A file where the folder should be can't be written into.
    $unwritable = Get-Start "$scratch\start.ps1"
    Confirm-That $unwritable.compiler 'cl is not found when nothing can be saved'
} catch {
    $failures.Add("$_")
} finally {
    foreach ($name in @([Environment]::GetEnvironmentVariables().Keys)) {
        [Environment]::SetEnvironmentVariable($name, $null)
    }
    foreach ($name in $whole.Keys) {
        [Environment]::SetEnvironmentVariable($name, $whole[$name])
    }
    Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
}

foreach ($failure in $failures) {
    Write-Host "shell failed: $failure" -ForegroundColor Red
}
if (-not $failures.Count) {
    Write-Host 'shell: every check passed'
}
exit [int]($failures.Count -gt 0)
