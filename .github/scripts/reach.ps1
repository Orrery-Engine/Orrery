# Says what a change reaches: what to build, which tests run and which are skipped. It only reads what it's given, so
# tests/rules.ps1 can try it on made-up text. Whatever it can't tell runs everything, as a test skipped by mistake
# looks the same as one that passed.
# $tests is what ctest --show-only=json-v1 prints, and $targets what ninja -t targets all prints.
param([string[]]$paths, [string]$tests, [string]$targets)

$ErrorActionPreference = 'Stop'
$all = @()


# The answer that leaves nothing out, with the reason.
function Get-Everything($reason) {
    [pscustomobject]@{ full = $true; why = "Covers everything, as $reason."; build = @(); run = $all; skipped = @() }
}


# Names as a person lists them: a, b and c.
function Join-Name([string[]]$names) {
    if ($names.Count -lt 2) { return "$names" }
    "$($names[0..($names.Count - 2)] -join ', ') and $($names[-1])"
}


try {
    $list = @((ConvertFrom-Json $tests).tests)
    $all = @($list.name)

    # The libraries behind each test, from the labels tests/CMakeLists.txt gives it.
    $reached = @{}
    foreach ($test in $list) {
        $reached[$test.name] = @(($test.properties | Where-Object name -CEQ 'LABELS').value)
    }

    $build = @()
    $run = @()
    $changed = @()

    foreach ($path in $paths) {
        if (-not $path -or (& "$PSScriptRoot/builds.ps1" $path) -ceq 'false') { continue }

        # A CMake file can change any program, whichever folder it's in.
        $cmake = $path -cmatch '(^|/)CMakeLists\.txt$|\.cmake$'
        $library = $null
        if (-not $cmake -and $path -cmatch '^(engine/(?<library>[^/]+)|(?<library>editor))/.') {
            $library = $Matches.library
        }
        $labelled = @($all | Where-Object { $library -and $reached[$_] -ccontains $library })

        if ($labelled) {
            $build += "${library}Reach"
            $run += $labelled
            $changed += if ($library -ceq 'editor') { 'editor' } else { "engine/$library" }
        } elseif ($path -cmatch '^tests/(?<file>.+\.cpp)$') {
            # Ninja knows which program each file is compiled into, as tools/dev.ps1 asks it.
            $object = "(?m)^tests[\\/]CMakeFiles[\\/](?<program>\w+Tests)\.dir[\\/]$([regex]::Escape($Matches.file))\.obj:"
            $programs = @([regex]::Matches($targets, $object) | ForEach-Object { $_.Groups['program'].Value })
            if (-not $programs) { return Get-Everything "this changes $path, and no test program is built from it" }

            foreach ($program in $programs) {
                # gpuTests is run by a script, under the name gpu.
                $test = if ($program -ceq 'gpuTests') { 'gpu' } else { $program }
                if ($all -cnotcontains $test) { return Get-Everything "this changes $path, and ctest has no test called $test" }
                $build += $program
                $run += $test
            }
            $changed += $path
        } else {
            return Get-Everything "this changes $path"
        }
    }

    if (-not $run) { return Get-Everything 'no changed file says what it reaches' }

    $skipped = @($all | Where-Object { $_ -cnotin $run })
    $run = @($all | Where-Object { $_ -cin $run })
    $why = "Covers $(Join-Name $run), as this changes $(Join-Name @($changed | Select-Object -Unique))."
    if ($skipped) { $why += " Skips $(Join-Name $skipped), which nothing changed here can reach." }

    [pscustomobject]@{ full = $false; why = $why; build = @($build | Select-Object -Unique); run = $run; skipped = $skipped }
} catch {
    Get-Everything "what this change reaches couldn't be worked out ($("$_" -replace '\s+', ' '))"
}
