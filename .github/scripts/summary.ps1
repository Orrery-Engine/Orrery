# Writes what the build job should show without opening its log: the compiler, how many test cases ran, and which were
# skipped. A skip nobody sees is how a test stops running for good. It exits 1 when it can't show that a case ran,
# since tests.exe exits 0 when it runs none.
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
# doctest as passed, so it's moved from one count to the other here.
$count = $null
$name = ''
$skipped = [Collections.Generic.List[string]]::new()
foreach ($line in Get-Content $log -Encoding utf8) {
    if ($line -match '^TEST CASE:\s+(.+)$') { $name = $Matches[1] }
    elseif ($line -match 'MESSAGE: skipped:\s*(.*)$') {
        $entry = "$name ($($Matches[1]))"
        if (-not $skipped.Contains($entry)) { $skipped.Add($entry) }
    } elseif ($line -match '^\[doctest\] test cases:\s*(\d+) \|.*?(\d+) skipped') { $count = $Matches }
}
if (-not $count) {
    ''
    'There is no count from doctest, so no test was registered or the run stopped early. The step above has its log.'
    exit 1
}
$ran = [int]$count[1] - $skipped.Count

# doctest doesn't name the cases marked skip(), so those are only counted.
$marked = [int]$count[2]
''
"Test cases run: $ran. Skipped: $($skipped.Count + $marked)."
foreach ($each in $skipped) { "- $each" }
if ($marked) { "- $marked marked skip() in the code" }
if (-not $ran) { 'No test case ran, so nothing was tested.' }
exit [int](-not $ran)
