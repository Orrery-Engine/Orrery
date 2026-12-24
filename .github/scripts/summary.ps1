# Writes what the build job should show without opening its log: the compiler, how many test cases ran, and which were
# skipped. A skip nobody sees is how a test stops running for good.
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
    'There is no test log, so the build failed before the tests ran.'
    exit 0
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
    'The tests stopped before doctest printed its count. The log of the step above says where.'
    exit 0
}
$ran = [int]$count[1] - $skipped.Count

# doctest only counts the cases it was told to skip. Their names are what listing with them adds.
if ([int]$count[2]) {
    $program = (Resolve-Path "$build/tests.exe").ProviderPath
    $listed = & $program --list-test-cases
    foreach ($each in & $program --list-test-cases --no-skip) {
        if ($each -notin $listed -and $each -notmatch '^\[doctest\]|^=+$') { $skipped.Add("$each (marked to be skipped)") }
    }
}

''
"Test cases run: $ran. Skipped: $($skipped.Count)."
foreach ($each in $skipped) { "- $each" }
