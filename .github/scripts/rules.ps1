# The engine's rules that can be broken without a test failing, read from the files a line at a time. CI's rules job
# runs it, and so can you, from the repository root: .github/scripts/rules.ps1 .
param([Parameter(Mandatory)][string]$folder)

$ErrorActionPreference = 'Stop'

# The order includes point in. A folder may include itself and the ones before it, except that sim stops at command:
# it doesn't use hub, and nothing uses sim. A new engine folder needs a place here.
$order = 'core', 'describe', 'world', 'project', 'command', 'hub', 'sim'
$allowed = @{}
foreach ($layer in $order) { $allowed[$layer] = $order[0..$order.IndexOf($layer)] }
$allowed.sim = 'core', 'describe', 'world', 'project', 'command', 'sim'

$root = (Resolve-Path -LiteralPath $folder).ProviderPath
$failed = $false
$strangers = @()

# On GitHub the fault shows beside its line in the pull request.
function Add-Fault($file, $line, $message) {
    $script:failed = $true
    if ($env:GITHUB_ACTIONS -eq 'true') { "::error file=$file,line=$line::$message" } else { "${file}:${line}: $message" }
}

$sources = Get-ChildItem -LiteralPath "$root/engine", "$root/apps", "$root/tests" -Recurse -File -ErrorAction Ignore |
    Where-Object Extension -In '.h', '.hpp', '.inl', '.c', '.cc', '.cpp' |
    Sort-Object FullName

foreach ($source in $sources) {
    $path = $source.FullName.Substring($root.Length + 1).Replace('\', '/')
    $parts = $path.Split('/')
    # Empty for a file outside the engine and for one straight in it, like pch.h.
    $layer = if ($parts[0] -eq 'engine' -and $parts.Count -gt 2) { $parts[1] } else { '' }
    if ($layer -and $layer -notin $order -and $layer -notin $strangers) {
        $strangers += $layer
        Add-Fault $path 1 "engine/$layer has no place in the include order. Give it one in .github/scripts/rules.ps1."
    }

    $number = 0
    foreach ($line in [IO.File]::ReadAllLines($source.FullName)) {
        $number++
        if ($line -notmatch '^\s*#\s*include\s*["<](?<included>[^">]+)') { continue }
        $included = $Matches.included.Replace('\', '/')

        if ($included -eq 'windows.h' -and $path -ne 'engine/core/windows.cpp') {
            Add-Fault $path $number 'Only engine/core/windows.cpp includes <windows.h>. Put the call there, behind engine/core/platform.h.'
        }

        # The folder an include goes to is the first name in its path. Capitals don't matter, as Windows ignores them.
        $used = ($included -replace '^(\.\.?/)+').Split('/')[0].ToLower()
        if ($parts[0] -ne 'engine' -or $used -notin $order -or ($layer -and $layer -notin $order)) { continue }
        if (-not $layer) {
            Add-Fault $path $number "$path belongs to no folder, so it includes none of them. Take $included out, or move this file into a folder."
        } elseif ($used -notin $allowed[$layer]) {
            Add-Fault $path $number "$layer can't include from $used. Includes point one way, $($order[0..5] -join ', '), and sim uses all of those but hub. Move the code, or what it needs, so the include isn't needed."
        }
    }
}

# CMake reads a command's name in any capitals. A commented out line starts with # and so never matches.
$pins = [IO.File]::ReadAllText("$root/cmake/deps.cmake")
foreach ($declared in [regex]::Matches($pins, '(?im)^[ \t]*FetchContent_Declare\s*\(\s*(?<library>[^\s)]+)[^)]*\)')) {
    if ($declared.Value -match '(?im)^[^#\n]*\bGIT_TAG\s+[0-9a-f]{40}[ \t]+#[ \t]*\S') { continue }

    $at = $declared.Index
    $tag = [regex]::Match($declared.Value, '(?im)^[^#\n]*\bGIT_TAG\b')
    if ($tag.Success) { $at += $tag.Index + $tag.Length }
    $line = $pins.Substring(0, $at).Split("`n").Count
    Add-Fault 'cmake/deps.cmake' $line "Pin $($declared.Groups['library'].Value) to a release's commit, written as GIT_TAG <40 hex characters> # <tag> on one line."
}

exit [int]$failed
