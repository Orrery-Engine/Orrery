# Builds and tests what CI's run has to: what a pull request's changes reach, and everything on any other event. The
# build job runs it, and reach.ps1 decides. What was decided goes to build/dev/reach.json, which summary.ps1 reads.
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot/../.."

$env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
$studio = vswhere -latest -property installationPath
& "$studio\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation

cmake --preset dev
if ($LASTEXITCODE) { exit $LASTEXITCODE }

# Why the changed files aren't known, if they aren't.
$unread = $null
$paths = @()
if ($env:GITHUB_EVENT_NAME -cne 'pull_request') {
    $unread = "this isn't a pull request"
} else {
    # What's checked out is the pull request already merged into its base, which is HEAD^1. Renames stay off, as in
    # ci-rules.yml.
    $paths = @(git -c core.quotePath=false diff --name-only --no-renames HEAD^1 HEAD)
    if ($LASTEXITCODE) {
        $unread = "git couldn't list the changed files"
        $paths = @()
    }
}

$tests = (ctest --preset dev --show-only=json-v1) -join "`n"
$targets = (ninja -C build/dev -t targets all) -join "`n"
$reach = & "$PSScriptRoot/reach.ps1" $paths $tests $targets
if ($unread) { $reach.why = "Covers everything, as $unread." }

$reach.why
$reach | ConvertTo-Json | Set-Content build/dev/reach.json -Encoding utf8
if ($env:GITHUB_OUTPUT) {
    "covered=$($reach.why)" >> $env:GITHUB_OUTPUT
    "skipped=$([bool]$reach.skipped)".ToLower() >> $env:GITHUB_OUTPUT
}

if ($reach.build) {
    cmake --build --preset dev --target $reach.build
} else {
    cmake --build --preset dev
}
if ($LASTEXITCODE) { exit $LASTEXITCODE }

$only = @()
if (-not $reach.full) { $only = '-R', "^($($reach.run -join '|'))$" }
# As many tests at once as the machine has processors.
ctest --preset dev --parallel --output-on-failure --no-tests=error @only
exit $LASTEXITCODE
