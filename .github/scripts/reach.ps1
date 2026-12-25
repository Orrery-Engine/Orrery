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

    # The libraries compiled from each folder, as ninja has them. A folder inside a library can be one of its own, and a
    # folder's name alone doesn't say. Capitals count, as they do in the labels. A folder with code only further down is
    # here with no library, as nothing says whose its headers are.
    $compiled = [System.Collections.Generic.Dictionary[string, string[]]]::new([StringComparer]::Ordinal)
    $source = '(?m)^CMakeFiles[\\/](?<library>\w+)\.dir[\\/](?<folder>(engine|editor)([\\/][^\\/:\r\n]+)*)[\\/][^\\/:\r\n]+\.cpp\.obj:'
    foreach ($match in [regex]::Matches($targets, $source)) {
        $folder = $match.Groups['folder'].Value.Replace('\', '/')
        $library = $match.Groups['library'].Value
        for ($each = $folder; $each; $each = $each -creplace '/?[^/]*$') {
            if (-not $compiled.ContainsKey($each)) { $compiled[$each] = @() }
        }
        if ($compiled[$folder] -cnotcontains $library) { $compiled[$folder] += $library }
    }

    $build = @()
    $run = @()
    $changed = @()

    foreach ($path in $paths) {
        if (-not $path -or (& "$PSScriptRoot/builds.ps1" $path) -ceq 'false') { continue }

        # A CMake file can change any program, whichever folder it's in.
        $cmake = $path -cmatch '(^|/)CMakeLists\.txt$|\.cmake$'
        # The nearest folder ninja knows, as one can hold only headers.
        $folder = if ($cmake) { '' } else { $path -creplace '/?[^/]*$' }
        while ($folder -and -not $compiled.ContainsKey($folder)) { $folder = $folder -creplace '/?[^/]*$' }
        $libraries = @(if ($folder) { $compiled[$folder] })

        if ($libraries) {
            foreach ($library in $libraries) {
                $labelled = @($all | Where-Object { $reached[$_] -ccontains $library })
                if (-not $labelled) { return Get-Everything "this changes $path, and no test is labelled $library" }
                $build += "${library}Reach"
                $run += $labelled
            }
            $changed += $folder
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
