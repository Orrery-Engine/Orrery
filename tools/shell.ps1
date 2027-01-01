# Enters the x64 Visual Studio developer shell in this process, from memory when it can. What the
# shell changed is saved in a file named after everything that could make it wrong, and nothing else
# of the session goes in it, as an agent's session can hold tokens.
#   & tools\shell.ps1
param([string]$folder = "$env:LOCALAPPDATA\Orrery\shell")

$ErrorActionPreference = 'Stop'

# The variables the shell's answer depends on. It adds to the first four, and obeys the rest when
# somebody has set them.
$inputs = 'INCLUDE', 'LIB', 'LIBPATH', 'EXTERNAL_INCLUDE', 'VCToolsVersion', 'VCVARS_USER_VERSION',
    'VSINSTALLDIR', 'DevEnvDir'


# The process's variables, found by name in any capitals, as Windows finds them.
function Get-Environment {
    $all = @{}
    foreach ($each in [Environment]::GetEnvironmentVariables().GetEnumerator()) {
        $all[$each.Key] = $each.Value
    }

    $all
}


if ($env:VSCMD_ARG_TGT_ARCH -eq 'x64') {
    return
}
# An x86 developer shell, the Start menu's default, is entered again. What that changes is no use to
# an ordinary session, so nothing is saved from it or read into it.
$ordinary = -not $env:VSCMD_ARG_TGT_ARCH

# On the path because the developer shell calls vswhere by name and complains when it can't.
$env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
$found = vswhere -latest -format json | ConvertFrom-Json
$studio = @($found)[0]
if (-not $studio) {
    throw 'No Visual Studio found. Install it with the "Desktop development with C++" workload.'
}

$vs = $studio.installationPath
$kits = "${env:ProgramFiles(x86)}\Windows Kits\10\Include"

$key = @(
    [IO.File]::ReadAllText($PSCommandPath)
    $vs
    $studio.installationVersion
    $studio.updateDate
    Get-Content "$vs\VC\Auxiliary\Build\Microsoft.VCToolsVersion*default.txt"
    (Get-Item "$kits\*\um\winsdkver.h" -ErrorAction SilentlyContinue).FullName
    foreach ($name in $inputs) {
        "$name=$([Environment]::GetEnvironmentVariable($name))"
    }
) -join "`n"

$hash = [Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($key))
$file = Join-Path $folder "$([BitConverter]::ToString($hash) -replace '-').json"

# A file that isn't there, or won't parse, is written again below.
$saved = try {
    [IO.File]::ReadAllText($file) | ConvertFrom-Json
} catch {
    $null
}

if ($ordinary -and $saved.variables) {
    # Visual Studio's own copies of what a session had before, taken from this session.
    foreach ($name in $saved.copies) {
        $original = [Environment]::GetEnvironmentVariable($name -replace '^__VSCMD_PREINIT_')
        [Environment]::SetEnvironmentVariable($name, $original)
    }

    foreach ($each in $saved.variables.PSObject.Properties) {
        [Environment]::SetEnvironmentVariable($each.Name, $each.Value)
    }

    $env:Path = $saved.front + $env:Path + $saved.back
    return
}

$before = Get-Environment
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
if (-not $ordinary) {
    return
}
$after = Get-Environment

# Only additions can be replayed onto another session.
$at = $after['Path'].IndexOf($before['Path'], [StringComparison]::Ordinal)
# Windows PowerShell drops empty variables on entering. Those held nothing, so they don't count.
$removed = @($before.Keys | Where-Object { $before[$_] -and -not $after.ContainsKey($_) })
if ($at -lt 0 -or $removed) {
    Write-Host "The developer shell isn't remembered, as it took something away. $removed"
    return
}

$variables = @{}
$copies = @()
foreach ($name in $after.Keys) {
    if ($name -eq 'Path' -or $after[$name] -ceq $before[$name]) {
        continue
    }

    # These hold the whole of what a session had, its PATH among it, so only their names are kept.
    if ($name -like '__VSCMD_PREINIT_*') {
        $copies += $name
    } else {
        $variables[$name] = $after[$name]
    }
}

$json = @{
    variables = $variables
    copies    = $copies
    front     = $after['Path'].Substring(0, $at)
    back      = $after['Path'].Substring($at + $before['Path'].Length)
} | ConvertTo-Json

# Commands start in the same second, so the file appears under its name whole. Losing that race, or
# a folder that can't be written, costs a later command some seconds and this one nothing.
$temporary = "$file.$PID"
try {
    $null = [IO.Directory]::CreateDirectory($folder)
    [IO.File]::WriteAllText($temporary, $json)

    if ([IO.File]::Exists($file)) {
        [IO.File]::Replace($temporary, $file, [NullString]::Value)
    } else {
        [IO.File]::Move($temporary, $file)
    }
} catch {
    Remove-Item -LiteralPath $temporary -ErrorAction SilentlyContinue
}
