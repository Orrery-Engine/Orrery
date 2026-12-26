# Writes what the build job should show without opening its log: the compiler, how many test cases ran, and which were
# skipped. A skip nobody sees is how a test stops running for good. It exits 1 when it can't show that a case ran,
# since a test program exits 0 when it runs none, and when gpuTests.exe doesn't say it could draw. It opens with what
# run.ps1 left in reach.json, and fails when a test that was meant to run isn't in the log. With no reach.json,
# everything is taken to have been meant to run.
param([string]$build = 'build/dev')

$ErrorActionPreference = 'Stop'

$reach = $null
if (Test-Path "$build/reach.json") { $reach = Get-Content "$build/reach.json" -Raw -Encoding utf8 | ConvertFrom-Json }
if ($reach) {
    $reach.why
    ''
}
# A run that left something out on purpose, which is the only kind that's let off anything below.
$narrowed = $reach -and -not $reach.full

$found = Get-ChildItem "$build/CMakeFiles/*/CMakeCXXCompiler.cmake" -ErrorAction SilentlyContinue |
    Select-String 'CMAKE_CXX_COMPILER_VERSION "([^"]+)"' | Select-Object -First 1
$compiler = if ($found) { "MSVC $($found.Matches[0].Groups[1].Value)" } else { 'unknown, as CMake never configured' }
"Compiler: $compiler"
# How many tests run at once follows from it, and the timed figures below lean on it.
"Processors: $([Environment]::ProcessorCount)"

# ctest keeps the whole output here, for tests that passed too.
$log = "$build/Testing/Temporary/LastTest.log"
if (-not (Test-Path $log)) {
    ''
    'There is no test log, so no test ran. The log of the step above says why.'
    exit 1
}

# doctest names a case above the first thing it prints for it. A case that prints "skipped:" and returns is counted by
# doctest as passed, so it's moved from one count to the other here. ctest writes a "Testing:" line ahead of each test's
# output, which says whose count follows. A test program's name ends in Tests, such as hubTests, apart from gpu, which
# is gpuTests.exe run by a script. The other tests are scripts and have no cases. The "gpu() says yes" line comes from
# tests/gpu/renderer.cpp, in the case that lists every GPU, so change the two together.
$counts = @{}
$skipped = [ordered]@{}
$started = @()
$program = ''
$name = ''
$drew = $false
# A case that prints "timed:" has a figure somebody will compare with a later run's. ctest shows nothing a passing test
# printed, so it's shown here.
$timed = [Collections.Generic.List[string]]::new()
foreach ($line in Get-Content $log -Encoding utf8) {
    if ($line -match '^\d+/\d+ Testing: (\S+)$') {
        $program = $Matches[1]
        $started += $program
        $name = ''
        if ($program -ceq 'gpu') { $program = 'gpuTests' }
        if ($program -cmatch 'Tests$') { $skipped[$program] = [Collections.Generic.List[string]]::new() }
    }
    elseif ($line -match '^TEST CASE:\s+(.+)$') { $name = $Matches[1] }
    elseif ($line -match 'MESSAGE: skipped:\s*(.*)$') {
        $entry = "$name ($($Matches[1]))"
        if (-not $skipped[$program].Contains($entry)) { $skipped[$program].Add($entry) }
    } elseif ($line -match 'MESSAGE: gpu\(\) says yes$') { $drew = $true }
    elseif ($line -match 'MESSAGE: timed:\s*(.*)$') { $timed.Add($Matches[1]) }
    elseif ($line -match '^\[doctest\] test cases:\s*(\d+) \|.*?(\d+) skipped') { $counts[$program] = $Matches }
}

# Every program that was started has to have run something. gpuTests.exe also has to have been started, and to have said
# that it could draw: a machine with no card skips the tests that draw and still passes, so a run like that has checked
# no picture. A missing line counts as a no.
$failed = $false
foreach ($each in @($reach.run)) {
    if ($each -and $each -cnotin $started) {
        ''
        "$each was meant to run and isn't in the log, so it never started."
        $failed = $true
    }
}
if (-not $narrowed -and -not @($skipped.Keys | Where-Object { $_ -cne 'gpuTests' })) {
    ''
    'No test program is in the log but the graphics one, if that. The step above says why.'
    $failed = $true
}
if (-not $narrowed -and -not $skipped.Contains('gpuTests')) {
    $skipped['gpuTests'] = [Collections.Generic.List[string]]::new()
}

foreach ($each in $skipped.Keys) {
    $file = "$each.exe"
    $count = $counts[$each]
    ''
    if (-not $count) {
        "${file}: there is no count from doctest, so no test was registered or the run stopped early. The step above has"
        'its log.'
        $failed = $true
        continue
    }
    $ran = [int]$count[1] - $skipped[$each].Count

    # doctest doesn't name the cases marked skip(), so those are only counted.
    $marked = [int]$count[2]
    "${file}: test cases run: $ran. Skipped: $($skipped[$each].Count + $marked)."
    foreach ($entry in $skipped[$each]) { "- $entry" }
    if ($marked) { "- $marked marked skip() in the code" }
    if ($each -ceq 'gpuTests') {
        if (-not $drew) {
            ''
            'No picture was checked, as gpuTests.exe never said "gpu() says yes". See that ORRERY_SOFTWARE=1 is still on'
            "the test step in ci-build.yml. If it is, the runner's image may have changed."
            $failed = $true
        }
    } elseif (-not $ran) {
        ''
        "No test case ran in $file, so nothing in it was tested."
        $failed = $true
    }
}
if ($timed) {
    ''
    'Timed on this machine:'
    foreach ($entry in $timed) { "- $entry" }
}
exit [int]$failed
