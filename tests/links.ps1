# Reads what the programs in build/dev load: no graphics in orrery-hub or orrery, and no DLL missing
# from any of them.
# tools/dev.ps1 test links runs it, after a build. dumpbin comes with the developer
# shell that dev.ps1 enters.

$ErrorActionPreference = 'Stop'

$build = "$PSScriptRoot\..\build\dev"
# These have to start on a machine with no graphics card, as CI is one.
$plain = 'orrery-hub', 'orrery'
# These link render or window.
$drawing = 'orrery-run', 'orrery-editor', 'runtimeTests', 'graphicsTests', 'gpuTests'
# slang.dll only passes calls on to slang-compiler.dll, so a program could name either.
$graphics = 'slang.dll', 'slang-compiler.dll', 'dxcompiler.dll', 'd3d12.dll', 'dxgi.dll', 'SDL3.dll'
# SDL is built static, so a program that uses it loads no SDL3.dll. What it was linked from
# still says so.
$libraries = 'render.lib', 'nvrhi.lib', 'SDL3-static.lib'
# What has to be beside the programs that link render. No program's imports lead to the last two:
# slang.dll and slang-compiler.dll load them by name.
$compilers = 'slang.dll', 'slang-compiler.dll', 'dxcompiler.dll'
$check = 'setting up'

function Confirm-That($condition, $failure) {
    if (-not $condition) { throw $failure }
}

# The DLLs a file loads, at its start or when first used. dumpbin lists the two under a
# heading each.
function Get-Import($file) {
    $said = dumpbin /nologo /dependents $file
    Confirm-That ($LASTEXITCODE -eq 0) "dumpbin couldn't read $file`: $said"
    $imports = @($said | ForEach-Object { if ($_ -match '^\s+(\S+\.dll)\s*$') { $Matches[1] } })
    # Each of ours loads at least Windows' own, so none at all means the answer wasn't read.
    Confirm-That $imports "dumpbin named no DLL for $file"
    $imports
}

try {
    $check = 'orrery-hub and orrery load no graphics'
    foreach ($each in $plain) {
        $found = @(Get-Import "$build\$each.exe" | Where-Object { $_ -in $graphics })
        Confirm-That (-not $found) "$each.exe loads $($found -join ', ')"

        $linked = "$(ninja -C $build -t query "$each.exe")"
        # core.lib is in both, so an answer without it wasn't read.
        Confirm-That ($linked.Contains('core.lib')) `
            "ninja didn't say what $each.exe is linked from: $linked"
        $found = @($libraries | Where-Object { $linked.Contains($_) })
        Confirm-That (-not $found) "$each.exe is linked with $($found -join ', ')"
    }

    $check = 'every DLL a program needs is beside it'
    foreach ($each in $compilers) {
        Confirm-That (Test-Path "$build\$each") "$each isn't in build\dev"
    }

    # Follows the imports of each program through every DLL beside it. Windows finds the others.
    $files = [Collections.Generic.List[string]]::new()
    foreach ($each in $plain + $drawing) {
        $files.Add("$each.exe")
    }
    $files.AddRange([string[]]$compilers)

    for ($index = 0; $index -lt $files.Count; $index++) {
        foreach ($name in Get-Import "$build\$($files[$index])") {
            if (Test-Path "$build\$name") {
                if ($name -notin $files) { $files.Add($name) }
                continue
            }

            # Windows answers to the api-ms- and ext-ms- names itself, and has no file by most of
            # them.
            $windows = $name -match '^(api|ext)-ms-' -or (Test-Path "$env:windir\System32\$name")
            Confirm-That $windows `
                "$($files[$index]) needs $name, which isn't in build\dev or System32"
        }
    }

    Write-Host 'links: every check passed'
    exit 0
} catch {
    Write-Host "links failed at check '$check'. $_" -ForegroundColor Red
    exit 1
}
