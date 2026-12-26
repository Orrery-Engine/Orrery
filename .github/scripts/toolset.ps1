# Gives the compiler's, the Windows SDK's and CMake's versions as one string, for the cache's key in
# ci-build.yml and libraries.yml. All three are in what the compiled libraries' folder is named from,
# so a change to any has to change the key, or the libraries compiled for it are never saved.
$ErrorActionPreference = 'Stop'

# The developer shell, entered as run.ps1 does, so that these are the versions the build gets.
$env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
$studio = vswhere -latest -property installationPath
& "$studio\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null

$cmake = (cmake --version)[0] -replace '^cmake version '
$versions = @($env:VCToolsVersion, $env:WindowsSDKVersion, $cmake)

# A missing one would leave a key that stays the same when that version changes.
if (@($versions | Where-Object { $_ }).Count -ne $versions.Count) {
    throw "The developer shell didn't give all of the compiler, SDK and CMake versions: $($versions -join ' | ')"
}

# A cache key can't hold a comma, and the SDK's version ends in a backslash.
($versions -replace '[^\w.-]') -join '_'
