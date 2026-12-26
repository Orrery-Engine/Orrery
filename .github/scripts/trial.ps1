# Builds once, then times the tests one after another and ten rounds of them side by side. Only for this branch.
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot/../.."

"Processors: $env:NUMBER_OF_PROCESSORS"
$env:Path = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:Path"
$studio = vswhere -latest -property installationPath
& "$studio\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
cmake --preset dev
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset dev
if ($LASTEXITCODE) { exit $LASTEXITCODE }

$rounds = [Collections.Generic.List[string]]::new()
$failed = 0

# gpu runs alone either way, so only the first round of each kind spends its minutes on it.
function Invoke-Round($name, [string[]]$options) {
    "=== $name"
    $watch = [Diagnostics.Stopwatch]::StartNew()
    ctest --preset dev --output-on-failure --no-tests=error @options
    $code = $LASTEXITCODE
    $script:rounds.Add("$name`: $([int]$watch.Elapsed.TotalSeconds) s, exit $code")
    if ($code) { $script:failed++ }
}

Invoke-Round 'one after another, without gpu' '-E', '^gpu$'
Invoke-Round 'side by side 1, with gpu' '--parallel'
"=== what the summary says of a side by side log"
./.github/scripts/summary.ps1
"summary exit $LASTEXITCODE"
2..10 | ForEach-Object { Invoke-Round "side by side $_, without gpu" '--parallel', '-E', '^gpu$' }

"=== rounds"
$rounds
"left running: $(@(Get-Process orrery* -ErrorAction SilentlyContinue).Count)"
exit [int]($failed -gt 0)
