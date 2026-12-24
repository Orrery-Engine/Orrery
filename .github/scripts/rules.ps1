# The engine's rules that can be broken without a test failing, read from the sources and the CMake files. CI's rules
# job runs it, and so can you, from the repository root: .github/scripts/rules.ps1 .
param([Parameter(Mandatory)][string]$folder)

$ErrorActionPreference = 'Stop'

# What each engine folder may include besides itself. A new folder is one line here.
$allowed = @{
    core     = @()
    describe = 'core'
    world    = 'core', 'describe'
    project  = 'core', 'describe', 'world'
    command  = 'core', 'describe', 'world', 'project'
    hub      = 'core', 'describe', 'world', 'project', 'command'
    link     = 'core', 'command'
    sim      = 'core', 'describe', 'world', 'command'
    asset    = 'core', 'project'
    window   = 'core'
    render   = 'core', 'describe', 'world', 'asset', 'window'
}

# The files that may include Windows' headers, and the headers. DirectX-Headers ships some of them under directx/.
$windowsFiles = 'engine/core/windows.cpp', 'engine/render/direct3d.cpp', 'editor/ui/directwrite.cpp'
$windowsHeaders = '^(directx/)?(windows|winsock2|bcrypt|d3d12|dxgi[^/]*|dwrite[^/]*|d2d1[^/]*|wincodec)\.h$'

$root = (Resolve-Path -LiteralPath $folder).ProviderPath
$failed = $false
$strangers = @()

# On GitHub the fault shows beside its line in the pull request.
function Add-Fault($file, $line, $message) {
    $script:failed = $true
    if ($env:GITHUB_ACTIONS -eq 'true') { "::error file=$file,line=$line::$message" } else { "${file}:${line}: $message" }
}

$folders = "$root/engine", "$root/editor", "$root/apps", "$root/tests", "$root/bench"
$sources = Get-ChildItem -LiteralPath $folders -Recurse -File -ErrorAction Ignore |
    Where-Object Extension -In '.h', '.hpp', '.inl', '.c', '.cc', '.cpp' |
    Sort-Object FullName

foreach ($source in $sources) {
    $path = $source.FullName.Substring($root.Length + 1).Replace('\', '/')
    $parts = $path.Split('/')
    # Empty for a file outside the engine and for one straight in it, like pch.h.
    $layer = if ($parts[0] -eq 'engine' -and $parts.Count -gt 2) { $parts[1] } else { '' }
    if ($layer -and -not $allowed.ContainsKey($layer) -and $layer -notin $strangers) {
        $strangers += $layer
        Add-Fault $path 1 "engine/$layer has no list of folders it may include. Give it one in .github/scripts/rules.ps1."
    }
    # The files straight in editor are its rules, which run without a window or a GPU.
    $editorRule = $parts[0] -eq 'editor' -and $parts.Count -eq 2

    $number = 0
    foreach ($line in [IO.File]::ReadAllLines($source.FullName)) {
        $number++
        if ($line -notmatch '^\s*#\s*include\s*["<](?<included>[^">]+)') { continue }
        $included = $Matches.included.Replace('\', '/')

        if ($included -match $windowsHeaders -and $path -notin $windowsFiles) {
            Add-Fault $path $number "Only $($windowsFiles -join ', ') include Windows' headers, and this is <$included>. Put the call in one of them, behind a header of our own."
        }
        if ($included -like 'nvrhi/*' -and $path -notmatch '^(engine/render|editor/ui)/') {
            Add-Fault $path $number "Only engine/render and editor/ui include NVRHI, and this is <$included>. Move the code that needs it into one of them."
        }

        # Where the include goes, without the dots or the engine/ that another spelling puts in front. Capitals don't
        # matter, as Windows ignores them.
        $target = ($included -replace '^((\.\.?|engine)/)+').ToLower()
        $used = $target.Split('/')[0]

        if ($editorRule -and $target -match '^(render|window|ui|editor/ui)/') {
            Add-Fault $path $number "The files straight in editor include nothing from render, window or editor/ui, and this is $included. Move this code into editor/ui or editor/panels, or pass in what it needs."
        }

        # A folder with no list has had its fault already.
        if ($parts[0] -ne 'engine' -or ($layer -and -not $allowed.ContainsKey($layer))) { continue }
        if ($used -eq 'editor') {
            Add-Fault $path $number "Nothing in engine includes from editor, and this is $included. Move what it needs into engine."
        } elseif (-not $allowed.ContainsKey($used) -or $used -eq $layer) {
            continue
        } elseif (-not $layer) {
            Add-Fault $path $number "$path belongs to no folder, so it includes none of them. Take $included out, or move this file into a folder."
        } elseif ($used -notin $allowed[$layer]) {
            $may = if ($allowed[$layer]) { "Besides its own files it may include $($allowed[$layer] -join ', ')." } else { 'It may include no folder but its own.' }
            Add-Fault $path $number "$layer can't include from $used. $may Move the code, or what it needs, so the include isn't needed."
        }
    }
}

# Every CMake file, leaving out the top build and prototypes and any folder whose name starts with a dot. They're never
# walked into, as build and .worktrees hold thousands of files.
function Find-CMakeFile($directory) {
    foreach ($item in Get-ChildItem -LiteralPath $directory) {
        if ($item.PSIsContainer) {
            if ($item.Name.StartsWith('.') -or ($directory -eq $root -and $item.Name -in 'build', 'prototypes')) { continue }
            Find-CMakeFile $item.FullName
        } elseif ($item.Name -eq 'CMakeLists.txt' -or $item.Extension -eq '.cmake') {
            $item
        }
    }
}

# A declaration ends at the first ) that isn't in a comment or a quoted string. Each of those is taken whole by an atomic
# group, so the pattern can't back into one and stop at its bracket. CMake reads a command's name in any capitals, and a
# commented out line starts with # and so never matches.
$declaration = '(?im)^[ \t]*FetchContent_Declare\s*\(\s*(?<library>[^\s)]+)(?>#[^\n]*|"(?:[^"\\]|\\[\s\S])*"|[^)#"])*\)'
foreach ($file in Find-CMakeFile $root) {
    $path = $file.FullName.Substring($root.Length + 1).Replace('\', '/')
    $text = [IO.File]::ReadAllText($file.FullName)
    foreach ($declared in [regex]::Matches($text, $declaration)) {
        $library = $declared.Groups['library'].Value

        # CMake ignores GIT_TAG on a download, so a URL needs its own pin. Keywords are read in capitals only, or an
        # address ending in /url would count. NVRHI has no release tags, so its commit stands alone.
        if ($declared.Value -cmatch '(?m)^[^#\n]*(?<![^\s(])URL(?![^\s)])') {
            $keyword = 'URL_HASH'
            $pinned = 'URL_HASH\s+SHA256=[0-9a-f]{64}[ \t]+#[ \t]*\S'
            $wanted = "a release's download, written as URL_HASH SHA256=<64 hex characters> # <release> on one line."
        } elseif ($library -eq 'nvrhi') {
            $keyword = 'GIT_TAG'
            $pinned = 'GIT_TAG\s+[0-9a-f]{40}(?![^\s)])'
            $wanted = 'a commit, written as GIT_TAG <40 hex characters>.'
        } else {
            $keyword = 'GIT_TAG'
            $pinned = 'GIT_TAG\s+[0-9a-f]{40}[ \t]+#[ \t]*\S'
            $wanted = "a release's commit, written as GIT_TAG <40 hex characters> # <tag> on one line."
        }
        if ($declared.Value -match "(?im)^[^#\n]*\b$pinned") { continue }

        $at = $declared.Index
        $faulty = [regex]::Match($declared.Value, "(?im)^[^#\n]*\b$keyword\b")
        if ($faulty.Success) { $at += $faulty.Index + $faulty.Length }
        Add-Fault $path $text.Substring(0, $at).Split("`n").Count "Pin $library to $wanted"
    }
}

exit [int]$failed
