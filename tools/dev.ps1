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

# Seconds between the lines a build prints while it waits its turn, so it can be told from a hang.
$reminder = 30

Push-Location "$PSScriptRoot\.."
try {
    # A mistyped name is answered here, before anybody waits for a build.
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

    # A build asks for every thread, so one on the machine compiles at a time. Global\ counts builds
    # in other Windows sessions too. Windows gives a mutex up when its holder dies.
    $turn = [System.Threading.Mutex]::new($false, 'Global\OrreryBuild')
    $waiting = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        $taken = $turn.WaitOne(0)
        while (-not $taken) {
            $seconds = [int]$waiting.Elapsed.TotalSeconds
            Write-Host "A build elsewhere holds the turn. This one has waited $seconds s."
            $taken = $turn.WaitOne($reminder * 1000)
        }
    } catch [System.Threading.AbandonedMutexException] {
        # The holder was killed, and the turn has passed to this build all the same.
        $taken = $true
    }

    # Let go before the tests, which are mostly waiting and would queue everybody behind them.
    try {
        # Ninja reruns CMake by itself when the CMake files change, but it doesn't track the presets.
        $ninja = 'build\dev\build.ninja'
        if (-not (Test-Path $ninja) -or (Get-Item CMakePresets.json).LastWriteTime -gt (Get-Item $ninja).LastWriteTime) {
            cmake --preset dev
            if ($LASTEXITCODE) { exit $LASTEXITCODE }
        }
        cmake --build --preset dev
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    } finally {
        $turn.ReleaseMutex()
    }

    if ($command -eq 'test') {
        if (-not $name) {
            ctest --preset dev --output-on-failure --no-tests=error
        } elseif (Test-Path "tests\$name.ps1") {
            & "tests\$name.ps1"
        } else {
            $filter = "--source-file=*$name.cpp"

            # Each department has a test program of its own. gpuTests isn't asked, as it wants a card
            # before it can count. -cmatch leaves out the tests.exe of an older build folder.
            $programs = Get-ChildItem build\dev\*.exe |
                Where-Object { $_.Name -cmatch 'Tests\.exe$' -and $_.Name -cne 'gpuTests.exe' }

            # doctest passes a run that matched no case, so the cases are counted first. Reading the
            # total off the run itself would mean piping it, and a piped run loses its colours.
            $holding = foreach ($each in $programs) {
                $printed = (& $each.FullName --count $filter) -join "`n"
                if ($printed -notmatch 'passing the current filters: (\d+)') {
                    throw "'$name' ran no test case: $($each.Name) could not count them (exit $LASTEXITCODE)."
                }
                if ([int]$Matches[1]) { $each }
            }

            if (-not $holding) {
                # A script with a folder of its own name runs the program built from that folder.
                $program = Get-ChildItem tests -Directory |
                    Where-Object {
                        (Test-Path "tests\$($_.Name).ps1") -and
                        (Get-ChildItem $_.FullName -Recurse -Filter "$name.cpp")
                    } |
                    Select-Object -First 1
                $advice = if ($program) { " Run tools/dev.ps1 test $($program.Name) instead." }
                throw "'$name' ran no test case.$advice"
            }

            # A name can end the names of files in two programs, so one failing doesn't stop the next.
            $failed = 0
            foreach ($each in $holding) {
                & $each.FullName $filter
                if ($LASTEXITCODE) { $failed = $LASTEXITCODE }
            }
            exit $failed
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
