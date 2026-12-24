# Builds, tests and benches Orrery from a plain PowerShell.
#   tools/dev.ps1 build
#   tools/dev.ps1 test [name]
#   tools/dev.ps1 bench [name]
param(
    [Parameter(Mandatory)][ValidateSet('build', 'test', 'bench')][string]$command,
    [string]$name
)

# A command that can't be found leaves $LASTEXITCODE alone, so without this the script carries on and can exit 0.
$ErrorActionPreference = 'Stop'

Push-Location "$PSScriptRoot\.."
try {
    # doctest passes when no file matches, so a mistyped name has to be caught here.
    if ($command -eq 'test' -and $name -and -not (Test-Path "tests\$name.ps1") -and -not (Get-ChildItem tests -Recurse -Filter "$name.cpp")) {
        throw "No test is called '$name'. Check the spelling, or add tests\$name.ps1 or a $name.cpp under tests\."
    }

    # An x86 developer shell, the Start menu's default, has to be entered again as x64.
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
        # On the path because the developer shell calls vswhere by name and complains when it can't.
        $env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
        $vs = vswhere -latest -property installationPath
        if (-not $vs) { throw 'No Visual Studio found. Install it with the "Desktop development with C++" workload.' }
        & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
    }

    # Ninja reruns CMake by itself when the CMake files change, but it doesn't track the presets.
    $ninja = 'build\dev\build.ninja'
    if (-not (Test-Path $ninja) -or (Get-Item CMakePresets.json).LastWriteTime -gt (Get-Item $ninja).LastWriteTime) {
        cmake --preset dev
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    }
    cmake --build --preset dev
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    if ($command -eq 'test') {
        if (-not $name) {
            Copy-Item "$env:SystemRoot\System32\ping.exe" build\orrery-run.exe
            Start-Process build\orrery-run.exe -ArgumentList '-n', '600', '127.0.0.1'
            ctest --preset dev --output-on-failure --no-tests=error
        } elseif (Test-Path "tests\$name.ps1") {
            & "tests\$name.ps1"
        } else {
            & .\build\dev\tests.exe "--source-file=*$name.cpp"
        }
    } elseif ($command -eq 'bench') {
        if (-not $name) { $name = 'all' }
        & .\build\dev\orrery.exe bench $name
    }
    exit $LASTEXITCODE
} catch {
    # An error alone only stops this script. A caller would carry on and read an exit code of 0 or an old one.
    Write-Host $_ -ForegroundColor Red
    exit 1
} finally {
    Pop-Location
}
