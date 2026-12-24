# Builds the Dear ImGui check from a plain PowerShell, into prototypes/imgui-check/build.
#   prototypes/imgui-check/build.ps1

# A command that can't be found leaves $LASTEXITCODE alone, so without this the script carries on and can exit 0.
$ErrorActionPreference = 'Stop'

Push-Location $PSScriptRoot
try {
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
        # On the path because the developer shell calls vswhere by name and complains when it can't.
        $env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
        $vs = vswhere -latest -property installationPath
        if (-not $vs) { throw 'No Visual Studio found. Install it with the "Desktop development with C++" workload.' }
        & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
    }
    if (-not (Test-Path build\build.ninja)) {
        cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    }
    cmake --build build
    exit $LASTEXITCODE
} catch {
    Write-Host $_ -ForegroundColor Red
    exit 1
} finally {
    Pop-Location
}
