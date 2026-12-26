# The developer shell that tools/shell.ps1 remembers is the one that entering it gives, the file
# it's kept in holds nothing else of the session, and a changed Visual Studio is entered again.
# tools/dev.ps1 test shell runs it, after a build.
#
# Entering the real shell takes seconds, so two starts use it. The rest use a made-up Visual Studio
# in a scratch folder, found through the same variable as the real one.

$ErrorActionPreference = 'Stop'

$shell = "$PSScriptRoot\..\tools\shell.ps1"
$scratch = Join-Path ([IO.Path]::GetTempPath()) "orrery shell $PID"
$saved = "$scratch\saved"
$programs = "$scratch\programs"
$studio = "$scratch\studio"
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


# The names of the variables that two starts don't agree on.
function Get-Differing($one, $other) {
    $names = @($one.variables.PSObject.Properties.Name) +
        @($other.variables.PSObject.Properties.Name) | Sort-Object -Unique

    @($names | Where-Object { $one.variables.$_ -cne $other.variables.$_ })
}


# How often the made-up shell has been entered.
function Get-Entry {
    @(Get-Content -LiteralPath "$studio\Common7\Tools\entered" -ErrorAction SilentlyContinue).Count
}


# Whether a start entered the made-up shell, which one that remembers it doesn't.
function Test-Entering($folder) {
    $before = Get-Entry
    $null = Get-Start $folder

    (Get-Entry) -gt $before
}


function Set-Made($path, $value) {
    $null = New-Item -ItemType Directory -Force -Path (Split-Path $path)
    Set-Content -LiteralPath $path -Value $value
}


# What vswhere says about the made-up Visual Studio.
function Set-Version($version) {
    $said = @{
        installationPath    = $studio
        installationVersion = $version
        updateDate          = '2026-01-01T00:00:00Z'
    }
    $json = ConvertTo-Json -InputObject @($said)

    Set-Made "$programs\Microsoft Visual Studio\Installer\vs.json" $json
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
    $env:Path = $path

    Set-Made "$scratch\start.ps1" @'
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

    # The real Visual Studio: one start enters it and one remembers it.
    $entered = Get-Start "$scratch\real"
    Confirm-That $entered.compiler 'cl is not found after entering the shell'
    $written = (Get-Saved "$scratch\real").LastWriteTimeUtc
    Confirm-That $written 'entering the shell saved nothing'

    $remembered = Get-Start "$scratch\real"
    Confirm-That $remembered.compiler 'cl is not found after a remembered shell'
    $differing = Get-Differing $entered $remembered
    Confirm-That (-not $differing) "a remembered shell differs in: $($differing -join ', ')"
    $kept = (Get-Saved "$scratch\real").LastWriteTimeUtc
    Confirm-That ($kept -eq $written) 'a second start entered the real shell again'

    # From here on the made-up one. Its shell leaves a copy of PATH behind, as the real one does,
    # and drops an empty variable, as the real one does under Windows PowerShell.
    Set-Made "$programs\Microsoft Visual Studio\Installer\vswhere.cmd" '@type "%~dp0vs.json"'
    Set-Version '18.0.1'
    Set-Made "$studio\VC\Auxiliary\Build\Microsoft.VCToolsVersion.v145.default.txt" '14.1'
    $kits = "$programs\Windows Kits\10\Include"
    Set-Made "$kits\10.0.1.0\um\winsdkver.h" ''
    Set-Made "$studio\Common7\Tools\Launch-VsDevShell.ps1" @'
param($Arch, $HostArch, [switch]$SkipAutomaticLocation)
Add-Content -LiteralPath "$PSScriptRoot\entered" -Value 'entered'

$env:__VSCMD_PREINIT_PATH = $env:Path
$env:VSCMD_ARG_TGT_ARCH = 'x64'
$env:INCLUDE = "$PSScriptRoot\include;$env:INCLUDE"
$env:Path = "$PSScriptRoot\front;$env:Path;$PSScriptRoot\back"

if (-not $env:ORRERY_EMPTY) {
    Remove-Item Env:ORRERY_EMPTY -ErrorAction SilentlyContinue
}
'@
    [Environment]::SetEnvironmentVariable('ProgramFiles(x86)', $programs)

    # A token, and a folder on PATH, that only the first two sessions have.
    $token = [guid]::NewGuid().ToString('n')
    $secret = "ORRERY_TOKEN_$token"
    $private = [guid]::NewGuid().ToString('n')
    [Environment]::SetEnvironmentVariable($secret, "value$token")
    $env:Path = "$path;$scratch\$private"

    $first = Get-Start $saved
    Confirm-That ((Get-Entry) -eq 1) 'the made-up shell was not entered'
    $count = (Get-Saved $saved).Count
    Confirm-That ($count -eq 1) 'entering the shell saved no file, or more than one'

    $text = (Get-Saved $saved | Get-Content -Raw) -join ''
    Confirm-That (-not $text.Contains($secret)) "a secret variable's name is in the saved file"
    Confirm-That (-not $text.Contains("value$token")) (
        "a secret variable's value is in the saved file"
    )
    Confirm-That (-not $text.Contains($private)) "the session's own PATH is in the saved file"

    $second = Get-Start $saved
    Confirm-That ((Get-Entry) -eq 1) 'a second start entered the shell again'
    $differing = Get-Differing $first $second
    Confirm-That (-not $differing) "a remembered made-up shell differs in: $($differing -join ', ')"

    [Environment]::SetEnvironmentVariable($secret, $null)
    $env:Path = "$path;$scratch\another"
    $later = Get-Start $saved
    $entries = $later.variables.Path -split ';'
    Confirm-That ($entries -contains "$studio\Common7\Tools\front") 'the front of PATH is lost'
    Confirm-That ($entries -contains "$studio\Common7\Tools\back") 'the back of PATH is lost'
    Confirm-That ($entries -contains "$scratch\another") (
        "a remembered shell lost the session's PATH"
    )
    Confirm-That ($entries -notcontains "$scratch\$private") (
        "a remembered shell brought another's PATH"
    )

    $env:VSCMD_ARG_TGT_ARCH = 'x86'
    Confirm-That (Test-Entering $saved) 'an x86 shell was given a saved one'
    Confirm-That (Test-Entering "$scratch\from x86") 'an x86 shell is not entered as x64'
    Confirm-That (-not (Get-Saved "$scratch\from x86")) 'something was saved from an x86 shell'

    $env:VSCMD_ARG_TGT_ARCH = 'x64'
    Confirm-That (-not (Test-Entering "$scratch\from x64")) 'an x64 shell was entered again'
    Confirm-That (-not (Get-Saved "$scratch\from x64")) 'something was saved from an x64 shell'
    $env:VSCMD_ARG_TGT_ARCH = $null

    $env:INCLUDE = "$scratch\include"
    Confirm-That (Test-Entering $saved) 'a changed INCLUDE used the saved shell'
    $env:INCLUDE = $null

    # Another worktree can hold another shell.ps1, and neither may read what the other saved.
    Copy-Item -LiteralPath $shell -Destination "$scratch\edited.ps1"
    Add-Content -LiteralPath "$scratch\edited.ps1" -Value '# Edited.'
    $original = $shell
    $shell = "$scratch\edited.ps1"
    Confirm-That (Test-Entering $saved) 'an edited shell.ps1 used the saved shell'
    $shell = $original

    Set-Version '18.0.2'
    Confirm-That (Test-Entering $saved) 'a new Visual Studio used the saved shell'

    Set-Made "$studio\VC\Auxiliary\Build\Microsoft.VCToolsVersion.v145.default.txt" '14.2'
    Confirm-That (Test-Entering $saved) 'a new default toolset used the saved shell'

    Set-Made "$kits\10.0.2.0\um\winsdkver.h" ''
    Confirm-That (Test-Entering $saved) 'a new Windows SDK used the saved shell'

    $null = Get-Start "$scratch\damaged"
    $file = (Get-Saved "$scratch\damaged")[0].FullName
    Set-Content -LiteralPath $file -Value 'not json {'
    Confirm-That (Test-Entering "$scratch\damaged") 'a damaged file was taken for a saved shell'
    Confirm-That (-not (Test-Entering "$scratch\damaged")) 'a damaged file was not written again'

    # Only a newer PowerShell can make an empty variable, so under Windows PowerShell this passes.
    [Environment]::SetEnvironmentVariable('ORRERY_EMPTY', '')
    $null = Get-Start "$scratch\from empty"
    Confirm-That (Get-Saved "$scratch\from empty") 'an empty variable stopped the shell being saved'

    # A file where the folder should be can't be written into.
    Confirm-That (Test-Entering "$scratch\start.ps1") 'a shell that cannot be saved is not entered'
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
