# The engine's rules that can be broken without a test failing, read from the sources and the CMake
# files. CI's rules job runs it, and so can you, from the repository root:
# .github/scripts/rules.ps1 .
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

# The files that may include Windows' headers.
$windowsFiles = 'engine/core/windows.cpp', 'engine/render/direct3d.cpp', 'editor/ui/directwrite.cpp'

# Windows' headers, each without its .h. One ending in [^/]* takes the numbered ones too, like
# dxgi1_6.
$windowsNames = @(
    'windows'
    'winsock2'
    'bcrypt'
    'd3d12'
    'dxgi[^/]*'
    'dwrite[^/]*'
    'd2d1[^/]*'
    'wincodec'
)

# The folders that may include NVRHI.
$nvrhiFolders = 'engine/render', 'editor/ui'

# The folders whose sources are read, and what makes a file a source.
$sourceFolders = 'engine', 'editor', 'apps', 'tests', 'bench'
$sourceExtensions = '.h', '.hpp', '.inl', '.c', '.cc', '.cpp'

# CMake files aren't read in these folders at the top, nor in any folder whose name starts with a
# dot.
$unreadFolders = 'build', 'prototypes'

$root = (Resolve-Path -LiteralPath $folder).ProviderPath
$failed = $false


# Reports one fault and marks the run as failed. Gives back the line to print, which on GitHub shows
# beside the faulty line in the pull request.
function Add-Fault($file, $line, $message) {
    $script:failed = $true

    if ($env:GITHUB_ACTIONS -eq 'true') {
        "::error file=$file,line=$line::$message"
    } else {
        "${file}:${line}: $message"
    }
}


# The sources: what they include.

# An include in quotes or angle brackets, with what it names in the group called included.
$includeLine = '^\s*#\s*include\s*["<](?<included>[^">]+)'

# One of Windows' headers, by itself or under directx/, where DirectX-Headers ships some of them.
$windowsHeader = "^(directx/)?($($windowsNames -join '|'))\.h$"

# A header of NVRHI's.
$nvrhiHeader = '^nvrhi/'

# The path of a source that may include NVRHI.
$nvrhiSource = "^($($nvrhiFolders -join '|'))/"

# The dots or the engine/ that another spelling of an include puts in front.
$prefix = '^((\.\.?|engine)/)+'

# An include that the files straight in editor can't have.
$drawing = '^(render|window|ui|editor/ui)/'


# What's wrong with an include made by a file in engine, as a message, or nothing when it's allowed.
# The layer is the file's engine folder, and used is the first folder the include names.
function Get-LayerFault($path, $layer, $included, $used) {
    if ($used -eq 'editor') {
        return "Nothing in engine includes from editor, and this is $included. " +
            'Move what it needs into engine.'
    }

    # A library's header, or a file of the folder's own.
    if (-not $allowed.ContainsKey($used) -or $used -eq $layer) {
        return
    }

    if (-not $layer) {
        return "$path belongs to no folder, so it includes none of them. " +
            "Take $included out, or move this file into a folder."
    }

    if ($used -in $allowed[$layer]) {
        return
    }

    $may = 'It may include no folder but its own.'
    if ($allowed[$layer]) {
        $may = "Besides its own files it may include $($allowed[$layer] -join ', ')."
    }

    "$layer can't include from $used. $may Move the code, or what it needs, " +
        "so the include isn't needed."
}


$searched = $sourceFolders | ForEach-Object { "$root/$_" }
$sources = Get-ChildItem -LiteralPath $searched -Recurse -File -ErrorAction Ignore |
    Where-Object Extension -In $sourceExtensions |
    Sort-Object FullName

# The engine folders with no list that have had their fault.
$strangers = @()

foreach ($source in $sources) {
    $path = $source.FullName.Substring($root.Length + 1).Replace('\', '/')
    $parts = $path.Split('/')

    # Empty for a file outside the engine and for one straight in it, like pch.h.
    $layer = ''
    if ($parts[0] -eq 'engine' -and $parts.Count -gt 2) {
        $layer = $parts[1]
    }

    $unlisted = $layer -and -not $allowed.ContainsKey($layer)
    if ($unlisted -and $layer -notin $strangers) {
        $strangers += $layer
        Add-Fault $path 1 ("engine/$layer has no list of folders it may include. " +
            'Give it one in .github/scripts/rules.ps1.')
    }

    # The files straight in editor are its rules, which run without a window or a GPU.
    $editorRule = $parts[0] -eq 'editor' -and $parts.Count -eq 2

    $number = 0
    foreach ($line in [IO.File]::ReadAllLines($source.FullName)) {
        $number++

        if ($line -notmatch $includeLine) {
            continue
        }
        $included = $Matches.included.Replace('\', '/')

        if ($included -match $windowsHeader -and $path -notin $windowsFiles) {
            Add-Fault $path $number ("Only $($windowsFiles -join ', ') include Windows' headers, " +
                "and this is <$included>. Put the call in one of them, behind a header of our own.")
        }

        if ($included -match $nvrhiHeader -and $path -notmatch $nvrhiSource) {
            Add-Fault $path $number ("Only $($nvrhiFolders -join ' and ') include NVRHI, " +
                "and this is <$included>. Move the code that needs it into one of them.")
        }

        # Where the include goes. Capitals don't matter, as Windows ignores them.
        $target = ($included -replace $prefix).ToLower()

        if ($editorRule -and $target -match $drawing) {
            Add-Fault $path $number ('The files straight in editor include nothing from render, ' +
                "window or editor/ui, and this is $included. " +
                'Move this code into editor/ui or editor/panels, or pass in what it needs.')
        }

        # A folder with no list has had its fault already.
        if ($parts[0] -eq 'engine' -and -not $unlisted) {
            $used = $target.Split('/')[0]
            $fault = Get-LayerFault $path $layer $included $used
            if ($fault) {
                Add-Fault $path $number $fault
            }
        }
    }
}


# The CMake files: how each library is pinned.

# A comment, to the end of its line.
$comment = '#[^\n]*'

# A quoted string, with any quotes escaped inside it.
$quoted = '"(?:[^"\\]|\\[\s\S])*"'

# A backslash and the character after it, which CMake reads as one plain character. So \" opens no
# string and \) ends nothing.
$escaped = '\\[\s\S]'

# Any other character but the bracket that closes a declaration.
$plain = '[^)#"\\]'

# The start of a declaration, with the library's name in the group called library. A commented out
# line starts with # and so never matches.
$opening = '^[ \t]*FetchContent_Declare\s*\(\s*(?<library>[^\s)]+)'

# A whole declaration, to the first ) that isn't in a comment, a quoted string or an escape. The
# group is atomic, so the pattern can't back into a comment and stop at its bracket. CMake reads a
# command's name in any capitals.
$declaration = "(?im)$opening(?>$comment|$quoted|$escaped|$plain)*\)"

# The keyword URL on a line, ahead of any comment. It's matched in capitals only, or an address
# ending in /url would count.
$urlKeyword = '(?m)^[^#\n]*(?<![^\s(])URL(?![^\s)])'

# What stands before a keyword that isn't in a comment.
$uncommented = '(?im)^[^#\n]*\b'

# A git commit and a download's SHA256, both in full.
$commit = '[0-9a-f]{40}'
$sha256 = '[0-9a-f]{64}'

# A comment on the same line that says something, which is where the release is named.
$release = '[ \t]+#[ \t]*\S'

# A release's commit, with the release named beside it.
$releasePin = "GIT_TAG\s+$commit$release"

# A commit by itself, for a library with no releases.
$commitPin = "GIT_TAG\s+$commit(?![^\s)])"

# A release's download, by its SHA256, with the release named beside it.
$downloadPin = "URL_HASH\s+SHA256=$sha256$release"


# Every CMake file under a directory, leaving out the unread folders. They're never walked into, as
# build and .worktrees hold thousands of files.
function Find-CMakeFile($directory) {
    foreach ($item in Get-ChildItem -LiteralPath $directory) {
        if ($item.PSIsContainer) {
            $atTop = $directory -eq $root
            if ($item.Name.StartsWith('.') -or ($atTop -and $item.Name -in $unreadFolders)) {
                continue
            }
            Find-CMakeFile $item.FullName
        } elseif ($item.Name -eq 'CMakeLists.txt' -or $item.Extension -eq '.cmake') {
            $item
        }
    }
}


foreach ($file in Find-CMakeFile $root) {
    $path = $file.FullName.Substring($root.Length + 1).Replace('\', '/')
    $text = [IO.File]::ReadAllText($file.FullName)

    foreach ($declared in [regex]::Matches($text, $declaration)) {
        $library = $declared.Groups['library'].Value

        # CMake ignores GIT_TAG on a download, so a URL needs its own pin. NVRHI has no release
        # tags, so its commit stands alone.
        if ($declared.Value -cmatch $urlKeyword) {
            $keyword = 'URL_HASH'
            $pinned = $downloadPin
            $wanted = "a release's download, written as " +
                'URL_HASH SHA256=<64 hex characters> # <release> on one line.'
        } elseif ($library -eq 'nvrhi') {
            $keyword = 'GIT_TAG'
            $pinned = $commitPin
            $wanted = 'a commit, written as GIT_TAG <40 hex characters>.'
        } else {
            $keyword = 'GIT_TAG'
            $pinned = $releasePin
            $wanted = "a release's commit, written as " +
                'GIT_TAG <40 hex characters> # <tag> on one line.'
        }

        if ($declared.Value -match "$uncommented$pinned") {
            continue
        }

        # The fault goes on the keyword's line, or on the declaration's when it has no keyword.
        $at = $declared.Index
        $faulty = [regex]::Match($declared.Value, "$uncommented$keyword\b")
        if ($faulty.Success) {
            $at += $faulty.Index + $faulty.Length
        }

        $number = $text.Substring(0, $at).Split("`n").Count
        Add-Fault $path $number "Pin $library to $wanted"
    }
}

exit [int]$failed
