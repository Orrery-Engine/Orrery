# Builds, tests and benches Orrery from a plain PowerShell.
#   tools/dev.ps1 build
#   tools/dev.ps1 test [name]
#   tools/dev.ps1 bench [name]
param(
    [Parameter(Mandatory)][ValidateSet('build', 'test', 'bench')][string]$command,
    [string]$name
)

# On the path because the developer shell calls vswhere by name and complains when it can't.
$env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
$vs = vswhere -latest -property installationPath
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation

Push-Location "$PSScriptRoot\.."
try {
    cmake --preset dev
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    cmake --build --preset dev
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    if ($command -eq 'test') {
        if (-not $name) {
            ctest --preset dev --output-on-failure
        } elseif (Test-Path "tests\$name.ps1") {
            & "tests\$name.ps1"
        } else {
            & .\build\dev\tests.exe "--source-file=*$name.cpp"
        }
    } elseif ($command -eq 'bench') {
        if (-not $name) { $name = 'all' }
        # Without this a missing orrery.exe would be reported and the script would still exit 0.
        $ErrorActionPreference = 'Stop'
        & .\build\dev\orrery.exe bench $name
    }
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
