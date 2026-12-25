# Writes what the build job should show without opening its log: the compiler, how many test cases ran, and which were
# skipped. A skip nobody sees is how a test stops running for good. It exits 1 when it can't show that a case ran,
# since tests.exe exits 0 when it runs none, and when gpuTests.exe doesn't say it could draw.
param([string]$build = 'build/dev')

$ErrorActionPreference = 'Stop'

$found = Get-ChildItem "$build/CMakeFiles/*/CMakeCXXCompiler.cmake" -ErrorAction SilentlyContinue |
    Select-String 'CMAKE_CXX_COMPILER_VERSION "([^"]+)"' | Select-Object -First 1
$compiler = if ($found) { "MSVC $($found.Matches[0].Groups[1].Value)" } else { 'unknown, as CMake never configured' }
"Compiler: $compiler"

# ctest keeps the whole output here, for tests that passed too.
$log = "$build/Testing/Temporary/LastTest.log"
if (-not (Test-Path $log)) {
    ''
    'There is no test log, so no test ran. The log of the step above says why.'
    exit 1
}

# doctest names a case above the first thing it prints for it. A case that prints "skipped:" and returns is counted by
# doctest as passed, so it's moved from one count to the other here. ctest writes a "Testing:" line ahead of each test's
# output, which says whose count follows. unit is tests.exe and gpu is gpuTests.exe. The "gpu() says yes" line comes
# from tests/gpu/renderer.cpp, in the case that lists every GPU, so change the two together.
$counts = @{}
$skipped = @{ unit = [Collections.Generic.List[string]]::new(); gpu = [Collections.Generic.List[string]]::new() }
$program = ''
$name = ''
$drew = $false
# A case that prints "timed:" has a figure somebody will compare with a later run's. ctest shows nothing a passing test
# printed, so it's shown here.
$timed = [Collections.Generic.List[string]]::new()
foreach ($line in Get-Content $log -Encoding utf8) {
    if ($line -match '^\d+/\d+ Testing: (\S+)$') { $program = $Matches[1]; $name = '' }
    elseif ($line -match '^TEST CASE:\s+(.+)$') { $name = $Matches[1] }
    elseif ($line -match 'MESSAGE: skipped:\s*(.*)$') {
        # An if that handed the list back would unroll it, and an empty one would arrive as null.
        $list = $skipped.unit
        if ($program -eq 'gpu') { $list = $skipped.gpu }
        $entry = "$name ($($Matches[1]))"
        if (-not $list.Contains($entry)) { $list.Add($entry) }
    } elseif ($line -match 'MESSAGE: gpu\(\) says yes$') { $drew = $true }
    elseif ($line -match 'MESSAGE: timed:\s*(.*)$') { $timed.Add($Matches[1]) }
    elseif ($line -match '^\[doctest\] test cases:\s*(\d+) \|.*?(\d+) skipped') { $counts[$program] = $Matches }
}

# tests.exe has to have run something. gpuTests.exe has to have said that it could draw: a machine with no card skips
# the tests that draw and still passes, so a run like that has checked no picture. A missing line counts as a no.
$failed = $false
foreach ($each in 'unit', 'gpu') {
    $file = if ($each -eq 'unit') { 'tests.exe' } else { 'gpuTests.exe' }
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
    if ($each -eq 'unit' -and -not $ran) {
        ''
        'No test case ran in tests.exe, so nothing was tested.'
        $failed = $true
    }
    if ($each -eq 'gpu' -and -not $drew) {
        ''
        'No picture was checked, as gpuTests.exe never said "gpu() says yes". See that ORRERY_SOFTWARE=1 is still on'
        "the test step in ci-build.yml. If it is, the runner's image may have changed."
        $failed = $true
    }
}
if ($timed) {
    ''
    'Timed on this machine:'
    foreach ($entry in $timed) { "- $entry" }
}
exit [int]$failed
