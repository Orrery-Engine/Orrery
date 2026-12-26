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

# Every header from outside that any other file may include, and a folder for all that's in it. The
# Windows SDK has over two thousand, and a list of those would always be short, so one that isn't
# here is taken for Windows'. C++'s own have no extension and need no line.
$outsideHeaders = @(
    # Libraries.
    'doctest/'
    'fastgltf/'
    'flecs.h'
    'httplib.h'
    'imgui.h'
    'imgui_internal.h'
    'simdjson.h'
    'slang.h'
    'slang-com-helper.h'
    'slang-com-ptr.h'
    'slang-tag-version.h'
    'TaskScheduler.h'
    'yyjson.h'

    # The C runtime, which comes with the SDK and has none of Windows' own calls in it.
    'corecrt_startup.h'
    'fcntl.h'
    'io.h'
    'process.h'
    'share.h'
    'sys/stat.h'
)

# The folders that may include NVRHI.
$nvrhiFolders = 'engine/render', 'editor/ui'

# The one file that may include SDL.
$sdlFile = 'engine/window/window.cpp'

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
$includeLine = '^\s*#\s*include\s*(?<mark>["<])(?<included>[^">]+)'

# A header of NVRHI's.
$nvrhiHeader = '^nvrhi/'

# The path of a source that may include NVRHI.
$nvrhiSource = "^($($nvrhiFolders -join '|'))/"

# A header of SDL's: anything under SDL2/ or SDL3/, or SDL.h or an SDL_ header by its name alone.
$sdlHeader = '^SDL[23]/|^SDL(_[^/]*)?\.h$'

# A path that goes into engine, or with dots into editor. A library's header is written from the
# library, as hub/hub.h, which only a file that links the library can find. Spelled by its path it's
# found without the link, and then no test label says that a change to it matters here.
$intoEngine = '^(\./)*engine/|(^|/)\.\./engine/'
$intoEditor = '(^|/)\.\./editor/'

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


# Whether an include names something from outside that isn't on the list. A header of ours has a path
# that starts with dots or a folder of ours, or it's straight in a folder the compiler searches.
# Only one in quotes is looked for beside the file.
function Test-Stranger($source, $mark, $included) {
    if ($included -notmatch '\.') {
        return $false
    }

    foreach ($known in $outsideHeaders) {
        if ($included -eq $known -or ($known.EndsWith('/') -and $included -like "$known*")) {
            return $false
        }
    }

    $first = $included.Split('/')[0]
    if ($first -in '.', '..' -or $allowed.ContainsKey($first)) {
        return $false
    }

    $places = @($root, "$root/engine", "$root/editor")
    if ($mark -eq '"') {
        $places += $source.DirectoryName
    }

    -not ($places | Where-Object { Test-Path -LiteralPath "$_/$first" })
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
        $mark = $Matches.mark
        $included = $Matches.included.Replace('\', '/')

        if ($included -match $nvrhiHeader) {
            if ($path -notmatch $nvrhiSource) {
                Add-Fault $path $number ("Only $($nvrhiFolders -join ' and ') include NVRHI, " +
                    "and this is <$included>. Move the code that needs it into one of them.")
            }
        } elseif ($included -match $sdlHeader) {
            if ($path -ne $sdlFile) {
                Add-Fault $path $number ("Only $sdlFile includes SDL, and this is <$included>. " +
                    'Put the call there, behind a header of our own.')
            }
        } elseif ($path -notin $windowsFiles -and (Test-Stranger $source $mark $included)) {
            Add-Fault $path $number ("Only $($windowsFiles -join ', ') include Windows' headers, " +
                "and <$included> isn't one of ours or of a library's we know. If it's Windows', put the call " +
                'in one of those, behind a header of our own. If it comes with a library, add it to ' +
                '$outsideHeaders in .github/scripts/rules.ps1.')
        }

        # Where the include goes. Capitals don't matter, as Windows ignores them.
        $target = ($included -replace $prefix).ToLower()

        if ($editorRule -and $target -match $drawing) {
            Add-Fault $path $number ('The files straight in editor include nothing from render, ' +
                "window or editor/ui, and this is $included. " +
                'Move this code into editor/ui or editor/panels, or pass in what it needs.')
        } elseif ($parts[0] -ne 'engine' -and $included -match $intoEngine) {
            Add-Fault $path $number ("Nothing outside engine spells a path into engine, and this is $included. " +
                'Write it from the library, as hub/hub.h, and link that library.')
        } elseif ($parts[0] -in 'tests', 'apps', 'bench' -and $included -match $intoEditor) {
            Add-Fault $path $number ("This reaches editor by dots, as $included. " +
                'Write it from the library, as editor/session.h, and link editor.')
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


# The test files: two types of one name.

# A type's definition at the left margin, which is where clang-format puts one that no class or
# function holds. A declaration such as struct Name; doesn't match.
$definition = '^(template\s*<.*>\s*)?(enum class|enum struct|enum|struct|class|union)\s+' +
    '(?<type>\w+)\s*(final\b\s*)?(\{|:(?!.*;\s*$)|$)'

# The first file to define each name outside an unnamed namespace. Capitals matter, as they do to
# the linker.
$owners = [Collections.Generic.Dictionary[string, string]]::new()

foreach ($source in $sources) {
    $path = $source.FullName.Substring($root.Length + 1).Replace('\', '/')
    if (-not $path.StartsWith('tests/') -or $source.Extension -ne '.cpp') {
        continue
    }

    $number = 0
    # The line that opened the unnamed namespace being read, or 0 outside one.
    $opened = 0

    foreach ($line in [IO.File]::ReadAllLines($source.FullName)) {
        $number++

        if ($line -match '^namespace\s*\{') {
            $opened = $number
        } elseif ($opened) {
            # clang-format names the end of a namespace, unless it holds one line.
            if ($line -match '^\}\s*//\s*namespace\s*$' -or ($line -match '^\}' -and $number -le $opened + 2)) {
                $opened = 0
            }
        } elseif ($line -match $definition) {
            $type = $Matches.type
            if (-not $owners.ContainsKey($type)) {
                $owners[$type] = $path
            } elseif ($owners[$type] -cne $path) {
                Add-Fault $path $number ("$($owners[$type]) has a type called $type too, and the linker keeps " +
                    'only one of them. Put this one in an unnamed namespace.')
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

# CMake's other ways of fetching something, where no pin is checked.
$fetching = '(?im)^[ \t]*(?<command>ExternalProject_Add|FetchContent_Populate|CPM\w*Package' +
    '|file(?=\s*\(\s*DOWNLOAD\b))\s*\('

# A command that has CMake run a program, whole, as a declaration is.
$running = '(?im)^[ \t]*(?<command>execute_process|add_custom_command|add_custom_target)\s*\(' +
    "(?>$comment|$quoted|$escaped|$plain)*\)"

# What makes a program that CMake runs a fetch: Git asked for sources, or one of the usual downloaders.
$fetcher = '\bgit(_EXECUTABLE)?\b[\s\S]*\s(clone|fetch|pull|submodule)\b' +
    '|\b(curl|wget|vcpkg|Invoke-WebRequest|Invoke-RestMethod)\b'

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

    $fetches = @([regex]::Matches($text, $fetching)) +
        @([regex]::Matches($text, $running) | Where-Object { $_.Value -replace $comment -match $fetcher })
    foreach ($fetch in $fetches) {
        $command = $fetch.Groups['command']
        $number = $text.Substring(0, $command.Index).Split("`n").Count
        Add-Fault $path $number ("Libraries come through FetchContent_Declare, where their pins are checked, " +
            "and this $($command.Value) fetches something. Declare it in cmake/deps.cmake.")
    }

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

# Git's own way of bringing in another repository, which CMake never sees.
if (Test-Path -LiteralPath "$root/.gitmodules") {
    Add-Fault '.gitmodules' 1 ('Libraries come through FetchContent_Declare, where their pins are checked, ' +
        'and this is a submodule. Declare it in cmake/deps.cmake.')
}

exit [int]$failed
