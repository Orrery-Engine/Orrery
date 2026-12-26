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
    # A mistyped name is answered here, before anybody waits for a build. A name that's a folder, such
    # as engine/hub or editor/ui, means everything a change in it reaches, and the library named after it
    # says what that is.
    $library = $null
    if ($command -eq 'test' -and $name -and -not (Test-Path "tests\$name.ps1")) {
        if (Test-Path $name -PathType Container) {
            $folder = $name.Replace('\', '/').TrimEnd('/').ToLower()
            if ($folder -notmatch '^(engine/\w+|editor|editor/ui|bench)$') {
                throw "'$name' has no library. Run tools/dev.ps1 test with no name."
            }
            $library = ($folder -split '/')[-1]
        } elseif (-not (Get-ChildItem tests -Recurse -Filter "$name.cpp")) {
            throw "No test is called '$name'. Check the spelling, or add tests\$name.ps1 or a $name.cpp under tests\."
        }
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

    # Let go before the tests, which are mostly waiting and would queue everybody behind them. A
    # bench keeps the turn to its end, as another build beside it would spoil what it times.
    try {
        # Ninja reruns CMake by itself when the CMake files change, but it doesn't track the presets.
        $ninja = 'build\dev\build.ninja'
        if (-not (Test-Path $ninja) -or (Get-Item CMakePresets.json).LastWriteTime -gt (Get-Item $ninja).LastWriteTime) {
            cmake --preset dev
            if ($LASTEXITCODE) { exit $LASTEXITCODE }
        }
        # What to build: everything, unless a name says which part.
        $targets = @()
        $holding = @()
        if ($library) {
            $targets = "$($library)Reach"
        } elseif ($command -eq 'test' -and $name -and -not (Test-Path "tests\$name.ps1")) {
            # Brings build.ninja up to date, so that a file added since the last configure is in it.
            ninja -C build\dev build.ninja
            if ($LASTEXITCODE) { exit $LASTEXITCODE }

            # Ninja knows which program each file is compiled into, such as
            # tests/CMakeFiles/foundationTests.dir/unit/id.cpp.obj.
            $object = "^tests[\\/]CMakeFiles[\\/](\w+Tests)\.dir[\\/](.*[\\/])?$([regex]::Escape($name))\.cpp\.obj:"
            $holding = @(ninja -C build\dev -t targets all |
                    ForEach-Object { if ($_ -match $object) { $Matches[1] } } |
                    Sort-Object -Unique)
            if (-not $holding) { throw "'$name' ran no test case. No test program is built from it." }
            $targets = $holding
        }

        if ($targets) {
            cmake --build --preset dev --target $targets
        } else {
            cmake --build --preset dev
        }
        if ($LASTEXITCODE) { exit $LASTEXITCODE }

        if ($command -eq 'bench') {
            if (-not $name) { $name = 'all' }
            & .\build\dev\orrery.exe bench $name
            exit $LASTEXITCODE
        }
    } finally {
        $turn.ReleaseMutex()
    }

    if ($command -eq 'test') {
        if (-not $name) {
            ctest --preset dev --parallel --output-on-failure --no-tests=error
        } elseif (Test-Path "tests\$name.ps1") {
            & "tests\$name.ps1"
        } elseif ($library) {
            ctest --preset dev --parallel -L "^$library$" --output-on-failure --no-tests=error
        } else {
            $filter = "--source-file=*$name.cpp"

            # doctest passes a run that matched no case, so the cases are counted first. Reading the
            # total off the run itself would mean piping it, and a piped run loses its colours.
            $counted = foreach ($each in $holding) {
                $printed = (& ".\build\dev\$each.exe" --count $filter) -join "`n"
                if ($printed -notmatch 'passing the current filters: (\d+)') {
                    throw "'$name' ran no test case: $each could not count them (exit $LASTEXITCODE)."
                }
                if ([int]$Matches[1]) { $each }
            }
            if (-not $counted) { throw "'$name' ran no test case." }

            # A name can be a file in two programs, so one failing doesn't stop the next.
            $failed = 0
            foreach ($each in $counted) {
                # Its script fails when the machine's card won't open, where the program alone would skip and pass.
                if ($each -eq 'gpuTests') { & tests\gpu.ps1 $filter } else { & ".\build\dev\$each.exe" $filter }
                if ($LASTEXITCODE) { $failed = $LASTEXITCODE }
            }
            exit $failed
        }
    }
    exit $LASTEXITCODE
} catch {
    # An error alone only stops this script. A caller would carry on and read an exit code of 0 or an old one.
    Write-Host $_ -ForegroundColor Red
    exit 1
} finally {
    Pop-Location
}
