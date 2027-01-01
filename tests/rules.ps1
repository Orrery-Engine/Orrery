# Proves what CI's rules job reads with: the engine's rules, the commit hook, the issue line, what needs a build and
# the build's summary. Each rule is broken in a small tree of its own to see it turned away, and the near misses are
# there to see them let through. What a pull request's changes reach is tried here too. tools/dev.ps1 test rules runs
# it, and so does the rules job.

$ErrorActionPreference = 'Stop'

$rules = "$PSScriptRoot/../.github/scripts/rules.ps1"
$issue = "$PSScriptRoot/../.github/scripts/issue.ps1"
$builds = "$PSScriptRoot/../.github/scripts/builds.ps1"
$summary = "$PSScriptRoot/../.github/scripts/summary.ps1"
$reach = "$PSScriptRoot/../.github/scripts/reach.ps1"
$owed = "$PSScriptRoot/../.github/scripts/owed.ps1"
$red = "$PSScriptRoot/../.github/scripts/red.ps1"
$hooks = (Resolve-Path "$PSScriptRoot/../.githooks").ProviderPath
$root = (Resolve-Path "$PSScriptRoot/..").ProviderPath
$scratch = Join-Path ([IO.Path]::GetTempPath()) "orrery rules $PID"
$failures = [Collections.Generic.List[string]]::new()
$cases = 0

function Confirm-That($passed, $name, $said) {
    $script:cases++
    if (-not $passed) { $failures.Add("$name`n    it said: $($said -join "`n    ")") }
}

$pin = 'GIT_TAG 0123456789012345678901234567890123456789 # v1.0'

# The text of a source that includes each of the headers. Gives back one line for each.
function Join-Include([string[]]$headers) {
    $lines = $headers | ForEach-Object { "#include `"$_`"" }
    $lines -join "`n"
}

# Each engine folder has a file that includes everything its list allows.
$clean = @{
    'engine/pch.h'              = '#include <string>'
    'engine/core/platform.h'    = '#include <string>'
    'engine/core/windows.cpp'   = "#include `"core/platform.h`"`n" +
        "#include <windows.h>`n#include <bcrypt.h>"
    'engine/describe/shape.h'   = Join-Include 'core/platform.h'
    'engine/world/world.h'      = Join-Include 'core/platform.h', 'describe/shape.h'
    'engine/project/files.h'    = Join-Include 'core/platform.h', 'describe/shape.h',
        'world/world.h'
    'engine/command/command.h'  = Join-Include 'core/platform.h', 'describe/shape.h',
        'world/world.h', 'project/files.h'
    'engine/hub/hub.h'          = Join-Include 'core/platform.h', 'describe/shape.h',
        'world/world.h', 'project/files.h', 'command/command.h'
    'engine/link/ask.h'         = Join-Include 'core/platform.h', 'command/command.h'
    'engine/sim/step.h'         = Join-Include 'core/platform.h', 'describe/shape.h',
        'world/world.h', 'command/command.h'
    'engine/asset/models.h'     = Join-Include 'core/platform.h', 'project/files.h'
    'engine/window/window.h'    = Join-Include 'core/platform.h'
    'engine/window/window.cpp'  = "#include <SDL3/SDL.h>"
    'engine/render/renderer.h'  = (Join-Include 'core/platform.h', 'describe/shape.h',
        'world/world.h', 'asset/models.h', 'window/window.h') + "`n#include <nvrhi/d3d12.h>"
    'engine/render/direct3d.cpp' = "#include <windows.h>`n#include <directx/d3d12.h>`n" +
        "#include <dxgi1_6.h>"
    'editor/session.h'          = Join-Include 'core/platform.h', 'hub/hub.h', 'link/ask.h',
        'asset/models.h'
    'editor/ui/draw.h'          = (Join-Include 'render/renderer.h', 'window/window.h',
        'session.h') + "`n#include <nvrhi/nvrhi.h>"
    'editor/ui/directwrite.cpp' = "#include <windows.h>`n#include <dwrite_3.h>`n" +
        "#include <d2d1_3.h>`n#include <wincodec.h>"
    'editor/panels/tree.cpp'    = Join-Include 'ui/draw.h', 'render/renderer.h'
    'apps/hub/main.cpp'         = Join-Include 'hub/hub.h', 'editor/ui/draw.h', 'render/renderer.h'
    'tests/unit/hub.cpp'        = "#include `"hub/hub.h`"`n#include <doctest/doctest.h>"
    'cmake/deps.cmake'          = "FetchContent_Declare(flecs`n    GIT_REPOSITORY https://example.com/flecs`n    $pin`n    SYSTEM)"
}

# Runs the rules on the clean tree with some files added or replaced.
function Get-Fault($files) {
    $tree = Join-Path $scratch 'tree'
    if (Test-Path -LiteralPath $tree) { Remove-Item -LiteralPath $tree -Recurse -Force }
    $all = $clean.Clone()
    foreach ($path in $files.Keys) { $all[$path] = $files[$path] }
    foreach ($path in $all.Keys) {
        $null = New-Item -ItemType File -Force -Path "$tree/$path"
        [IO.File]::WriteAllText("$tree/$path", $all[$path])
    }
    & $rules $tree
}

function Confirm-Refused($name, $files, $place, $words) {
    $said = @(Get-Fault $files)
    $passed = $LASTEXITCODE -eq 1 -and $said.Count -eq 1 -and $said[0].StartsWith("${place}: ") -and $said[0].Contains($words)
    Confirm-That $passed $name $said
}

function Confirm-Allowed($name, $files) {
    $said = @(Get-Fault $files)
    Confirm-That ($LASTEXITCODE -eq 0 -and -not $said.Count) $name $said
}

# git runs the hook as it would for a commit, with its own sh, on both systems.
function Confirm-Message($name, $message, $words) {
    $file = Join-Path $scratch 'message'
    [IO.File]::WriteAllText($file, $message)
    $ErrorActionPreference = 'Continue'
    $said = @(git -C "$scratch/repository" -c "core.hooksPath=$hooks" hook run commit-msg -- $file 2>&1 | ForEach-Object { "$_" })
    $passed = if ($words) { $LASTEXITCODE -eq 1 -and "$said".Contains($words) } else { $LASTEXITCODE -eq 0 }
    Confirm-That $passed $name $said
}

function Confirm-Description($name, $description, $named) {
    $said = @(& $issue $description)
    Confirm-That ($LASTEXITCODE -eq $(if ($named) { 0 } else { 1 })) $name $said
}

function Confirm-Build($name, [string[]]$paths, $expected) {
    $said = & $builds $paths
    Confirm-That ($said -eq $expected) $name $said
}

# The paths named in a CMake file that builds.ps1 says can't change the build. A build reads whatever is named there, so
# there should be none. A path held in a variable of the file's own can't be followed.
function Get-Unseen($file, $text) {
    $folder = Split-Path "$root/$file"
    $words = ($text -replace '(?m)#.*$') -split '[\s()";]+' | Where-Object { $_ } | Select-Object -Unique
    foreach ($word in $words) {
        $path = $word -replace '\$\{CMAKE_CURRENT_(SOURCE|LIST)_DIR\}', $folder -replace '\$\{(CMAKE|PROJECT)_SOURCE_DIR\}', $root
        $path = [IO.Path]::GetRelativePath($root, [IO.Path]::GetFullPath($path, $folder)).Replace('\', '/')
        # A folder is asked about by something inside it, as builds.ps1 is only ever given files.
        if ((& $builds $path) -eq 'false' -or (& $builds "$path/x") -eq 'false') { $path }
    }
}

function Confirm-Unseen($name, $file, $text, $expected) {
    $said = @(Get-Unseen $file $text)
    Confirm-That ("$said" -ceq $expected) $name $said
}

$onGitHub = $env:GITHUB_ACTIONS
$env:GITHUB_ACTIONS = $null
try {
    $null = New-Item -ItemType Directory -Force -Path "$scratch/repository"
    git init --quiet "$scratch/repository"

    Confirm-Allowed 'a clean tree passes' @{}

    $only = 'include Windows'' headers'
    Confirm-Refused 'windows.h in another engine file is turned away' `
        @{ 'engine/core/jobs.cpp' = "`n#include <windows.h>" } 'engine/core/jobs.cpp:2' $only
    Confirm-Refused 'windows.h in capitals and quotes, with spaces round the hash, is turned away' `
        @{ 'apps/hub/main.cpp' = '  #  include "Windows.H"' } 'apps/hub/main.cpp:1' $only
    Confirm-Refused 'windows.h in a test is turned away' `
        @{ 'tests/unit/hub.cpp' = "#include <windows.h>`r`n" } 'tests/unit/hub.cpp:1' $only
    Confirm-Allowed 'a commented out windows.h is let through' @{ 'engine/core/jobs.cpp' = '// #include <windows.h>' }
    Confirm-Allowed 'windows.h in a prototype is let through' @{ 'prototypes/editor/main.cpp' = '#include <windows.h>' }
    Confirm-Allowed 'a header of our own that ends in windows.h is let through' `
        @{ 'engine/sim/windows.h' = ''; 'engine/sim/step.cpp' = '#include "sim/windows.h"' }
    Confirm-Allowed 'our own window.h is let through by its name alone' `
        @{ 'engine/window/window.cpp' = '#include "window.h"' }
    Confirm-Refused 'windows.h in angle brackets is turned away beside a windows.h of our own' `
        @{ 'engine/sim/windows.h' = ''; 'engine/sim/step.cpp' = '#include <windows.h>' } 'engine/sim/step.cpp:1' $only
    foreach ($header in 'winsock2.h', 'BCrypt.h', 'directx/d3d12.h', 'dxgi1_6.h', 'd2d1_3.h', 'wincodec.h',
            'shellapi.h', 'psapi.h', 'ws2tcpip.h', 'processthreadsapi.h', 'wrl/client.h', 'winrt/base.h', 'somethingnew.h') {
        Confirm-Refused "$header in another file is turned away" `
            @{ 'engine/render/scene.cpp' = "#include <$header>" } 'engine/render/scene.cpp:1' $only
        Confirm-Refused "$header in quotes is turned away" `
            @{ 'engine/render/scene.cpp' = "#include `"$header`"" } 'engine/render/scene.cpp:1' $only
    }
    Confirm-Refused 'a file named windows.cpp in another folder is turned away' `
        @{ 'engine/sim/windows.cpp' = '#include <windows.h>' } 'engine/sim/windows.cpp:1' $only
    Confirm-Allowed 'C++, the C runtime and the libraries we use are let through' `
        @{ 'engine/core/jobs.cpp' = "#include <string>`n#include <sys/stat.h>`n#include <TaskScheduler.h>`n#include <fastgltf/core.hpp>" }
    foreach ($extension in 'hpp', 'inl', 'c', 'cc') {
        Confirm-Refused "windows.h in a .$extension file is turned away" `
            @{ "engine/core/jobs.$extension" = '#include <windows.h>' } `
            "engine/core/jobs.${extension}:1" $only
    }
    Confirm-Refused 'windows.h in bench is turned away' `
        @{ 'bench/time.cpp' = '#include <windows.h>' } 'bench/time.cpp:1' $only
    Confirm-Refused 'windows.h in the editor is turned away' `
        @{ 'editor/ui/text.cpp' = '#include <windows.h>' } 'editor/ui/text.cpp:1' $only

    $nvrhi = 'include NVRHI'
    Confirm-Refused 'NVRHI in the runner is turned away' `
        @{ 'apps/runner/main.cpp' = '#include <nvrhi/nvrhi.h>' } 'apps/runner/main.cpp:1' $nvrhi
    Confirm-Refused 'NVRHI in an editor panel is turned away' `
        @{ 'editor/panels/bar.cpp' = '#include <nvrhi/d3d12.h>' } 'editor/panels/bar.cpp:1' $nvrhi
    Confirm-Refused 'NVRHI in another engine folder is turned away' `
        @{ 'engine/sim/step.cpp' = '#include <nvrhi/nvrhi.h>' } 'engine/sim/step.cpp:1' $nvrhi
    Confirm-Refused 'NVRHI in an editor/ui folder under tests is turned away' `
        @{ 'tests/editor/ui/draw.cpp' = '#include <nvrhi/nvrhi.h>' } `
        'tests/editor/ui/draw.cpp:1' $nvrhi
    Confirm-Refused 'NVRHI in an editor folder whose name only starts with ui is turned away' `
        @{ 'editor/uikit/draw.cpp' = '#include <nvrhi/nvrhi.h>' } 'editor/uikit/draw.cpp:1' $nvrhi
    Confirm-Allowed 'a header with nvrhi further down its path is let through' `
        @{ 'engine/sim/step.cpp' = '#include <fastgltf/nvrhi/nvrhi.h>' }

    $sdl = 'includes SDL'
    foreach ($header in 'SDL3/SDL.h', 'sdl3/sdl_video.h', 'SDL2/SDL.h', 'SDL.h', 'Sdl_Keycode.h') {
        Confirm-Refused "$header outside window.cpp is turned away" `
            @{ 'engine/window/keys.cpp' = "#include <$header>" } 'engine/window/keys.cpp:1' $sdl
    }
    Confirm-Refused 'SDL in a test is turned away' `
        @{ 'tests/unit/hub.cpp' = '#include "SDL.h"' } 'tests/unit/hub.cpp:1' $sdl
    Confirm-Refused 'SDL in a window.cpp of another folder is turned away' `
        @{ 'engine/sim/window.cpp' = '#include <SDL3/SDL.h>' } 'engine/sim/window.cpp:1' $sdl
    Confirm-Allowed 'headers of our own whose names start with sdl are let through' `
        @{ 'engine/sim/sdlnames.h' = ''; 'engine/sim/step.cpp' = "#include `"sim/sdl_keys.h`"`n#include `"sdlnames.h`"" }

    $spelled = 'spells a path into engine'
    foreach ($header in 'engine/hub/hub.h', '../engine/hub/hub.h', '../../engine/hub/hub.h', './../Engine/hub/hub.h',
            '..\..\engine\hub\hub.h') {
        Confirm-Refused "a test including $header is turned away" `
            @{ 'tests/unit/hub.cpp' = "#include `"$header`"" } 'tests/unit/hub.cpp:1' $spelled
    }
    foreach ($path in 'editor/ui/draw.cpp', 'editor/pick.cpp', 'apps/hub/more.cpp', 'bench/time.cpp') {
        Confirm-Refused "$path reaching into engine is turned away" `
            @{ $path = '#include "../../engine/hub/hub.h"' } "${path}:1" $spelled
    }
    Confirm-Allowed 'a folder whose name only ends in engine is let through' `
        @{ 'tests/unit/hub.cpp' = "#include `"../myengine/hub.h`"`n#include <fastgltf/engine/hub.h>" }

    foreach ($path in 'tests/unit/hub.cpp', 'apps/hub/more.cpp', 'bench/time.cpp') {
        Confirm-Refused "$path reaching editor with dots is turned away" `
            @{ $path = '#include "../../editor/session.h"' } "${path}:1" 'reaches editor by dots'
    }
    Confirm-Allowed 'editor spelled from the library, and dots inside editor, are let through' `
        @{ 'tests/unit/hub.cpp' = '#include "editor/session.h"'; 'editor/ui/more.cpp' = '#include "../session.h"' }

    # Two test files with a type of one name.
    function Confirm-Clash($name, $first, $second, $place) {
        $files = @{ 'tests/unit/a.cpp' = $first; 'tests/unit/b.cpp' = $second }
        if ($place) {
            Confirm-Refused $name $files $place 'tests/unit/a.cpp'
        } else {
            Confirm-Allowed $name $files
        }
    }

    $folders = "struct Folders {`n    int count;`n};"
    $hidden = "namespace {`n`n$folders`n`n} // namespace"
    Confirm-Clash 'one type name in two test files is turned away' $folders $folders 'tests/unit/b.cpp:1'
    foreach ($start in 'class Folders {', 'union Folders {', 'enum Folders { one };', 'enum class Folders : int {',
            'template <int number> struct Folders {', 'struct Folders final : Base {') {
        Confirm-Clash "a second $start is turned away" $folders $start 'tests/unit/b.cpp:1'
    }
    Confirm-Clash 'a type after a closed unnamed namespace is turned away' $folders "$hidden`n$folders" 'tests/unit/b.cpp:8'
    Confirm-Clash 'a type after a one-line unnamed namespace is turned away' $folders "namespace {`nint count;`n}`n$folders" 'tests/unit/b.cpp:4'
    Confirm-Clash 'a type in an unnamed namespace is let through' $folders $hidden
    Confirm-Clash 'a function closing inside an unnamed namespace doesn''t end it' $folders "namespace {`n`nvoid run() {`n}`n$folders`n} // namespace"
    foreach ($near in 'struct Folders;', 'enum class Folders : int;', 'struct Folders folders;', 'struct Folders made{};',
            '    struct Folders {', '// struct Folders {', 'struct folders {', 'struct FoldersToo {') {
        Confirm-Clash "$near beside the type is let through" $folders $near
    }
    Confirm-Allowed 'one type name in a test and in the engine is let through' `
        @{ 'tests/unit/a.cpp' = $folders; 'engine/hub/more.cpp' = $folders }

    Confirm-Refused 'core including from describe is turned away' `
        @{ 'engine/core/json.h' = '#include "describe/shape.h"' } 'engine/core/json.h:1' "core can't include from describe"
    Confirm-Refused 'world including from hub by a path with dots is turned away' `
        @{ 'engine/world/world.cpp' = "`n`n#include `"../hub/hub.h`"" } 'engine/world/world.cpp:3' "world can't include from hub"
    Confirm-Refused 'world including from hub by a path that starts with a dot is turned away' `
        @{ 'engine/world/world.cpp' = '#include "./../hub/hub.h"' } 'engine/world/world.cpp:1' "world can't include from hub"
    Confirm-Refused 'world including from hub in angle brackets is turned away' `
        @{ 'engine/world/world.cpp' = '#include <hub/hub.h>' } 'engine/world/world.cpp:1' "world can't include from hub"
    Confirm-Refused 'an include in other capitals is turned away, as Windows would compile it' `
        @{ 'engine/world/world.cpp' = '#include "Hub\Hub.h"' } 'engine/world/world.cpp:1' "world can't include from hub"
    Confirm-Refused 'sim including from hub is turned away' `
        @{ 'engine/sim/step.cpp' = '#include "hub/hub.h"' } 'engine/sim/step.cpp:1' "sim can't include from hub"
    Confirm-Refused 'sim including from project is turned away' `
        @{ 'engine/sim/step.cpp' = '#include "project/files.h"' } 'engine/sim/step.cpp:1' "sim can't include from project"
    Confirm-Refused 'sim including from link is turned away' `
        @{ 'engine/sim/step.cpp' = '#include "link/ask.h"' } 'engine/sim/step.cpp:1' "sim can't include from link"
    Confirm-Refused 'link including from hub is turned away' `
        @{ 'engine/link/ask.cpp' = '#include "hub/hub.h"' } 'engine/link/ask.cpp:1' "link can't include from hub"
    Confirm-Refused 'link including from world is turned away' `
        @{ 'engine/link/ask.cpp' = '#include "world/world.h"' } 'engine/link/ask.cpp:1' "link can't include from world"
    Confirm-Refused 'hub including from sim is turned away' `
        @{ 'engine/hub/hub.cpp' = '#include "sim/step.h"' } 'engine/hub/hub.cpp:1' "hub can't include from sim"

    # Each folder includes from every other, and the ones refused have to be exactly those off
    # its list.
    $may = @{
        core     = ''
        describe = 'core'
        world    = 'core describe'
        project  = 'core describe world'
        command  = 'core describe world project'
        hub      = 'core describe world project command'
        link     = 'core command'
        sim      = 'core describe world command'
        asset    = 'core project'
        window   = 'core'
        render   = 'core describe world asset window'
    }

    foreach ($from in $may.Keys) {
        $others = @($may.Keys | Where-Object { $_ -ne $from } | Sort-Object)
        $off = @($others | Where-Object { $_ -notin $may[$from].Split() })

        $headers = $others | ForEach-Object { "$_/more.h" }
        $said = @(Get-Fault @{ "engine/$from/more.cpp" = Join-Include $headers })

        # The folders the faults name, to hold against the ones off the list.
        $named = @($said | ForEach-Object {
            if ($_ -match "$from can't include from (\w+)\.") {
                $Matches[1]
            }
        } | Sort-Object)

        $refused = $LASTEXITCODE -eq 1 -and $said.Count -eq $off.Count
        $passed = $refused -and "$named" -eq "$off"
        Confirm-That $passed "$from is refused every folder off its list" $said
    }

    Confirm-Refused 'a refused include says which folders are allowed' `
        @{ 'engine/asset/cache.cpp' = '#include "world/world.h"' } `
        'engine/asset/cache.cpp:1' 'may include core, project.'
    Confirm-Refused 'a refused include in core says it may include none' `
        @{ 'engine/core/json.h' = '#include "hub/hub.h"' } `
        'engine/core/json.h:1' 'no folder but its own'
    Confirm-Refused 'render including from engine/hub spelled from the root is turned away' `
        @{ 'engine/render/scene.cpp' = '#include "engine/hub/hub.h"' } `
        'engine/render/scene.cpp:1' "render can't include from hub."

    $editor = 'Nothing in engine includes from editor'
    Confirm-Refused 'render including from editor is turned away' `
        @{ 'engine/render/scene.cpp' = '#include "editor/session.h"' } `
        'engine/render/scene.cpp:1' $editor
    Confirm-Refused 'world reaching editor with dots is turned away' `
        @{ 'engine/world/world.cpp' = '#include "../../editor/session.h"' } `
        'engine/world/world.cpp:1' $editor
    Confirm-Refused 'a file straight in engine including from editor is turned away' `
        @{ 'engine/pch.h' = '#include <editor/session.h>' } 'engine/pch.h:1' $editor

    foreach ($header in 'render/renderer.h', 'window/window.h', 'ui/draw.h', 'editor/ui/draw.h',
            '../engine/render/renderer.h', 'engine/window/window.h', './ui/draw.h',
            '../editor/UI/draw.h') {
        Confirm-Refused "an editor rule including $header is turned away" `
            @{ 'editor/pick.cpp' = "#include `"$header`"" } `
            'editor/pick.cpp:1' 'files straight in editor'
    }
    Confirm-Allowed 'an editor rule includes another beside it' `
        @{ 'editor/pick.cpp' = '#include "session.h"' }
    Confirm-Allowed 'an editor rule includes a file whose name starts with ui' `
        @{ 'editor/uistate.h' = ''; 'editor/pick.cpp' = '#include "uistate.h"' }
    Confirm-Allowed 'an editor rule includes a library with ui further down its path' `
        @{ 'editor/pick.cpp' = '#include <fastgltf/ui/imgui.h>' }
    Confirm-Allowed 'a file straight in bench includes from render' `
        @{ 'bench/draw.cpp' = '#include "render/renderer.h"' }

    Confirm-Refused 'a file straight in engine including from a folder is turned away' `
        @{ 'engine/pch.h' = '#include "core/platform.h"' } 'engine/pch.h:1' 'belongs to no folder'
    Confirm-Refused 'an engine folder with no list is turned away once' `
        @{ 'engine/physics/body.h' = '#include "hub/hub.h"'; 'engine/physics/shape.h' = '' } `
        'engine/physics/body.h:1' 'Give it one'
    Confirm-Allowed 'a file beside another is included by its name alone' `
        @{ 'engine/hub/notices.h' = ''; 'engine/hub/notices.cpp' = "#include `"notices.h`"`n#include `"../core/platform.h`"`n#include `"pch.h`"" }
    Confirm-Allowed 'a library''s header is let through' `
        @{ 'engine/core/json.cpp' = '#include <yyjson.h>' }
    Confirm-Allowed 'a commented out include from a later folder is let through' `
        @{ 'engine/core/json.h' = '// #include "hub/hub.h"' }

    $unpinned = 'Pin flecs to'
    Confirm-Refused 'a library pinned to a tag is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`n    GIT_TAG v4.2.0 # v4.2.0`n)" } 'cmake/deps.cmake:2' $unpinned
    Confirm-Refused 'a library pinned to a short hash is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`r`n    GIT_TAG 6566d4b # v4.2.0`r`n)" } 'cmake/deps.cmake:2' $unpinned
    Confirm-Refused 'a hash with no tag beside it is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`n    GIT_TAG $('a' * 40)`n    SYSTEM) # v1" } 'cmake/deps.cmake:2' $unpinned
    Confirm-Refused 'a library with no GIT_TAG is turned away' `
        @{ 'cmake/deps.cmake' = "`nFetchContent_Declare(flecs`n    GIT_REPOSITORY https://example.com/flecs`n    # $pin`n)" } 'cmake/deps.cmake:2' $unpinned
    Confirm-Refused 'a library declared in other capitals is still read' `
        @{ 'cmake/deps.cmake' = 'fetchcontent_declare(flecs GIT_TAG main)' } 'cmake/deps.cmake:1' $unpinned
    Confirm-Allowed 'a commented out library is let through' `
        @{ 'cmake/deps.cmake' = "# FetchContent_Declare(old GIT_TAG main)`nFetchContent_Declare(flecs $pin`n)" }

    $commit = 'b' * 40
    Confirm-Refused 'a hash with an empty comment is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`n    GIT_TAG $commit #`n)" } `
        'cmake/deps.cmake:2' $unpinned
    Confirm-Refused 'a tag named on the line under its hash is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`n    GIT_TAG $commit`n    # v1.0`n)" } `
        'cmake/deps.cmake:2' $unpinned

    $hash = 'c' * 64
    $download = 'Pin slang to a release''s download, written as URL_HASH SHA256='
    $fetch = 'FetchContent_Declare(slang URL https://example.com/slang.zip'
    Confirm-Allowed 'a download with its hash and release is let through' `
        @{ 'cmake/deps.cmake' = "$fetch`n    URL_HASH SHA256=$hash # v2`n)" }
    Confirm-Refused 'a download with no hash is turned away' `
        @{ 'cmake/deps.cmake' = "`n$fetch)" } 'cmake/deps.cmake:2' $download
    Confirm-Refused 'a hash with no release beside it is turned away' `
        @{ 'cmake/deps.cmake' = "$fetch`n    URL_HASH SHA256=$hash)" } `
        'cmake/deps.cmake:2' $download
    Confirm-Refused 'a short SHA256 is turned away' `
        @{ 'cmake/deps.cmake' = "$fetch`n    URL_HASH SHA256=abc # v2`n)" } `
        'cmake/deps.cmake:2' $download
    Confirm-Refused 'a download pinned only by GIT_TAG is turned away, as CMake would ignore it' `
        @{ 'cmake/deps.cmake' = "$fetch`n    $pin`n)" } 'cmake/deps.cmake:1' $download
    Confirm-Refused 'a download''s hash with an empty comment is turned away' `
        @{ 'cmake/deps.cmake' = "$fetch`n    URL_HASH SHA256=$hash #`n)" } `
        'cmake/deps.cmake:2' $download
    Confirm-Refused 'a release named on the line under its SHA256 is turned away' `
        @{ 'cmake/deps.cmake' = "$fetch`n    URL_HASH SHA256=$hash`n    # v2`n)" } `
        'cmake/deps.cmake:2' $download
    Confirm-Allowed 'a repository with url in its address needs no hash' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(ada " +
            "GIT_REPOSITORY https://example.com/ada/url`n    $pin`n)" }
    foreach ($word in 'url', 'GIT_URL', 'URLS') {
        Confirm-Allowed "the word $word in a declaration doesn't make it a download" `
            @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`n" +
                "    PATCH_COMMAND echo $word`n    $pin`n)" }
    }
    Confirm-Allowed 'URL in a comment doesn''t make a library a download' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs # no URL here`n    $pin`n)" }

    Confirm-Refused 'a second library with a commit and no tag is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(nvrhi GIT_TAG $commit)`n" +
            "FetchContent_Declare(other GIT_TAG $commit)" } `
        'cmake/deps.cmake:2' 'Pin other to'
    Confirm-Allowed 'NVRHI in any capitals needs no tag' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(NVRHI`n    GIT_TAG $commit`n)" }
    foreach ($tag in 'main', 'bbbbbbb', ('b' * 41)) {
        Confirm-Refused "NVRHI pinned to $tag is turned away" `
            @{ 'cmake/deps.cmake' = "FetchContent_Declare(nvrhi`n    GIT_TAG $tag`n)" } `
            'cmake/deps.cmake:2' 'Pin nvrhi to a commit, written as GIT_TAG <40 hex characters>.'
    }

    Confirm-Allowed 'brackets in comments and quotes don''t end a declaration' @{
        'cmake/deps.cmake' =
        "FetchContent_Declare(flecs # the ECS)`n    PATCH_COMMAND `"echo )`"`n" +
        "    # a `"quote`" and a bracket :)`n    $pin`n)" }
    Confirm-Refused 'a commented out pin after a bracket in a comment does not count' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs # (old)`n" +
            "    # $pin`n    GIT_TAG main)" } `
        'cmake/deps.cmake:3' $unpinned

    Confirm-Refused 'a bad pin after a quoted bracket and an escaped quote is turned away' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs`n" +
            "    PATCH_COMMAND `"echo \`")`"`n    GIT_TAG main)" } `
        'cmake/deps.cmake:3' $unpinned

    # CMake takes a backslash and the character after it as one plain character, so none of these
    # opens a quoted string or ends the declaration.
    $escapes = [ordered]@{
        'an escaped quote'                            = '\"'
        'two escaped quotes round an escaped bracket' = '\"\)\"'
        'an escaped bracket'                          = '\)'
        'an escaped semicolon'                        = 'a\;b'
    }

    foreach ($escape in $escapes.Keys) {
        $start = "FetchContent_Declare(flecs`n    PATCH_COMMAND echo $($escapes[$escape])`n"

        Confirm-Refused "a bad pin after $escape is turned away" `
            @{ 'cmake/deps.cmake' = "$start    GIT_TAG main)" } 'cmake/deps.cmake:3' $unpinned
        Confirm-Allowed "a good pin after $escape is let through" `
            @{ 'cmake/deps.cmake' = "$start    $pin`n)" }
    }

    # The script doesn't know bracket arguments, so it can't find the end of this one and skips it.
    # Without the atomic group it would back into the comment, stop at that bracket and see no pin.
    Confirm-Allowed 'a good pin is let through beside a quote in a bracket argument' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs # (the ECS)`n    $pin`n" +
            "    PATCH_COMMAND echo [[5`" wide]])" }

    $bad = 'FetchContent_Declare(flecs GIT_TAG main)'
    Confirm-Refused 'an indented declaration is still read' `
        @{ 'cmake/deps.cmake' = "if(WIN32)`n    $bad`nendif()" } 'cmake/deps.cmake:2' $unpinned
    Confirm-Refused 'a declaration with nothing but a name doesn''t borrow the next pin' `
        @{ 'cmake/deps.cmake' = "FetchContent_Declare(flecs)`nFetchContent_Declare(other $pin`n)" } `
        'cmake/deps.cmake:1' $unpinned
    Confirm-Refused 'a bad pin in CMakeLists.txt is turned away' `
        @{ 'CMakeLists.txt' = $bad } 'CMakeLists.txt:1' $unpinned
    Confirm-Refused 'a bad pin in a folder''s .cmake file is named by its path' `
        @{ 'engine/render/slang.cmake' = $bad } 'engine/render/slang.cmake:1' $unpinned
    Confirm-Refused 'a folder called build further down is still read' `
        @{ 'samples/build/CMakeLists.txt' = $bad } 'samples/build/CMakeLists.txt:1' $unpinned
    Confirm-Allowed 'a good pin in CMakeLists.txt is let through' `
        @{ 'CMakeLists.txt' = "FetchContent_Declare(flecs`n    $pin`n)" }
    $around = 'Libraries come through FetchContent_Declare'
    $fetches = [ordered]@{
        'ExternalProject_Add'         = "ExternalProject_Add(flecs`n    $pin`n)"
        'a command in small letters'  = "externalproject_add(flecs`n    $pin`n)"
        'FetchContent_Populate'       = "FetchContent_Populate(flecs GIT_REPOSITORY https://example.com/flecs $pin`n)"
        'CPMAddPackage'               = 'CPMAddPackage("gh:example/flecs#main")'
        'file(DOWNLOAD)'              = "file(`n    DOWNLOAD https://example.com/a.zip a.zip)"
        'git clone'                   = 'execute_process(COMMAND git clone https://example.com/flecs)'
        'git submodule'               = 'execute_process(COMMAND ${GIT_EXECUTABLE} submodule update --init)'
        'curl in a custom command'    = 'add_custom_command(OUTPUT a.zip COMMAND curl -o a.zip https://example.com/a.zip)'
        'PowerShell in a target'      = 'add_custom_target(get COMMAND pwsh -c "Invoke-WebRequest https://example.com/a.zip")'
    }
    foreach ($way in $fetches.Keys) {
        Confirm-Refused "a library fetched by $way is turned away" `
            @{ 'CMakeLists.txt' = "`n$($fetches[$way])" } 'CMakeLists.txt:2' $around
    }
    Confirm-Refused 'a submodule is turned away' @{ '.gitmodules' = '[submodule "flecs"]' } '.gitmodules:1' $around
    Confirm-Allowed 'a program that fetches nothing, and a fetch in a comment, are let through' @{
        'CMakeLists.txt' = "execute_process(COMMAND git rev-parse HEAD # not clone`n)`n" +
            "# ExternalProject_Add(flecs)`nfile(READ a.txt text)`nadd_custom_command(OUTPUT clones.txt COMMAND cmake -E copy a b)"
    }
    Confirm-Allowed 'pins under build, prototypes and dot folders are not read' @{
        'build/dev/_deps/x-src/CMakeLists.txt' = $bad
        'prototypes/check/CMakeLists.txt'      = $bad
        '.worktrees/one/cmake/deps.cmake'      = $bad
        'samples/.cache/x.cmake'               = $bad
    }

    $env:GITHUB_ACTIONS = 'true'
    $said = @(Get-Fault @{ 'engine/core/jobs.cpp' = '#include <windows.h>' })
    $env:GITHUB_ACTIONS = $null
    Confirm-That ("$said".StartsWith('::error file=engine/core/jobs.cpp,line=1::Only ')) 'on GitHub a fault is an annotation on its line' $said

    Confirm-Message 'a plain subject is let through' "Refuse to put an object under its own child`n" ''
    Confirm-Message 'a subject of 72 characters is let through' ('a' * 72) ''
    Confirm-Message 'a subject of 73 characters is turned away' ('a' * 73) '73 characters'
    # 72 characters and 144 bytes.
    Confirm-Message 'an accented letter counts as one character' ([string][char]0xE9 * 72) ''
    Confirm-Message 'a full stop at the end is turned away' "Say what broke.`n" 'full stop'
    Confirm-Message 'a full stop before a carriage return is turned away' "Say what broke.`r`n" 'full stop'
    Confirm-Message 'a prefix is turned away' 'fix: the lamp' 'prefix'
    Confirm-Message 'a scoped prefix is turned away' 'fix(hub): the lamp' 'prefix'
    Confirm-Message 'a subject that only starts with a prefix''s letters is let through' 'Fixtures: keep one per test' ''
    Confirm-Message 'a merge commit keeps its long subject' "Merge branch 'main' into $('a' * 80)" ''
    Confirm-Message 'a revert keeps its long subject' "Revert `"$('a' * 80)`"" ''
    foreach ($start in 'Merge remote-tracking branch', 'Merge pull request', 'Merge commit') {
        Confirm-Message "a subject starting $start keeps its length" "$start $('a' * 80)" ''
    }
    Confirm-Message 'a long subject about merging two things is turned away' "Merge two undo entries $('a' * 60)" 'characters'
    Confirm-Message 'a long subject about reverting something is turned away' "Revert the $('a' * 70)" 'characters'

    $refused = 'no AI tool'
    # The first eight are known by the address or the bot's name alone, and the rest by the name alone.
    foreach ($line in 'Claude Opus 4.5 (1M context) <noreply@anthropic.com>', 'GPT <noreply@openai.com>',
            'Cursor Agent <cursoragent@cursor.com>', 'aider (gpt-4o) <noreply@aider.chat>',
            'Copilot Autofix <175728472+Copilot@users.noreply.github.com>', 'devin-ai-integration[bot] <x@example.com>',
            'copilot-swe-agent[bot] <x@example.com>', 'gemini-code-assist[bot] <x@example.com>',
            'Claude <x@example.com>', 'Claude Code', 'claude opus 4.5 <x@example.com>', 'Claude Sonnet 5.6 <x@example.com>',
            'Cursor <x@example.com>', 'Copilot <x@example.com>', 'Codex <x@example.com>', 'ChatGPT <x@example.com>',
            'Gemini <x@example.com>') {
        Confirm-Message "a co-author line naming $line is turned away" "Add a lamp`n`nCo-Authored-By: $line`n" $refused
    }
    Confirm-Message 'a name before a carriage return is turned away' "Add a lamp`r`n`r`nCo-authored-by: Claude`r`n" $refused
    Confirm-Message 'a merge commit with an AI co-author is turned away' "Merge branch 'main'`n`nCo-authored-by: Claude <x@example.com>" $refused
    foreach ($line in 'Claude Martin <claude.martin@example.com>', 'Jean-Claude <jc@example.com>', 'Devin Lee <devin@example.com>',
            'Gemini Okafor <g@example.com>') {
        Confirm-Message "a person called $line can be a co-author" "Add a lamp`n`nCo-authored-by: $line`n" ''
    }
    Confirm-Message 'a message that talks about the rule is let through' "Refuse Co-authored-by: Claude lines`n`nThe line Co-authored-by: Claude <x> stays out." ''

    Confirm-Description 'Closes and a number names the issue' "## Problem`n`nCloses #12" $true
    Confirm-Description 'Part of in other capitals names the issue' "PART OF #3`r`n" $true
    Confirm-Description 'No issue with a reason is enough' 'No issue: a typo' $true
    Confirm-Description 'Fixes and a number names the issue' 'Fixes #12' $true
    Confirm-Description 'Closes as a list item names the issue' "## Problem`n`n- Closes #12" $true
    Confirm-Description 'Part of as a list item names the issue' '* Part of #3' $true
    Confirm-Description 'Fixes as an indented list item names the issue' '  + Fixes #12' $true
    Confirm-Description 'No issue as a list item is enough' '- No issue: a typo' $true
    Confirm-Description 'an empty description is turned away' '' $false
    Confirm-Description 'Closes with no number is turned away' 'Closes #' $false
    Confirm-Description 'No issue with no reason is turned away' "No issue:`n`n## Change" $false
    Confirm-Description 'a line inside an HTML comment does not count' "<!-- Write it like`nCloses #12`nor No issue: and why. -->`nCloses #" $false
    Confirm-Description 'a number in the middle of a sentence does not count' 'This closes #12 one day' $false

    Confirm-Build 'documents alone build nothing' 'README.md', 'docs/design/a.png', 'reports/x.html', '.claude/agents/a.json' 'false'
    Confirm-Build 'prototypes, hooks and forms build nothing' 'prototypes/imgui-check/main.cpp', '.githooks/commit-msg',
        '.github/labeler.yml', '.github/ISSUE_TEMPLATE/bug.yml', '.github/scripts/rules.ps1' 'false'
    Confirm-Build 'linter settings build nothing' '.clang-format', '.codespellrc', '.editorconfig', '.markdown-lint.yml', '.prettierrc',
        '.powershell-psscriptanalyzer.psd1' 'false'
    Confirm-Build 'the workflows that only read files build nothing' '.github/workflows/ci-rules.yml',
        '.github/workflows/ci-lint.yml' 'false'
    Confirm-Build 'no change builds nothing' @() 'false'
    foreach ($path in 'engine/core/id.cpp', 'CMakeLists.txt', 'tools/dev.ps1', 'samples/minimal/project.json',
            '.github/workflows/ci.yml', '.github/workflows/ci-build.yml', '.github/scripts/summary.ps1', '.github/scripts/reach.ps1',
            '.github/scripts/run.ps1', '.github/scripts/builds.ps1', '.github/scripts/toolset.ps1', 'a-new-folder/x.txt',
            'engine/docs/x.cpp') {
        Confirm-Build "$path builds" 'README.md', $path 'true'
    }

    $picture = 'prototypes/editor/room.png'
    Confirm-Unseen 'a prototype named from the top of the repo is found' 'CMakeLists.txt' "copy(`${CMAKE_SOURCE_DIR}/$picture)" $picture
    Confirm-Unseen 'a prototype named from the file''s own folder is found' 'tests/CMakeLists.txt' `
        "copy(`"`${CMAKE_CURRENT_SOURCE_DIR}/../$picture`")" $picture
    Confirm-Unseen 'a prototype named with no variable is found' 'tests/CMakeLists.txt' "copy(../$picture)" $picture
    Confirm-Unseen 'a whole folder of documents is found' 'CMakeLists.txt' 'install(DIRECTORY docs)' 'docs'
    Confirm-Unseen 'a prototype in a comment is let through' 'CMakeLists.txt' "# $picture" ''
    Confirm-Unseen 'the engine''s own files are let through' 'CMakeLists.txt' 'copy(${CMAKE_SOURCE_DIR}/editor/ui/sample/room.png)' ''

    $written = git -C $root ls-files -- CMakeLists.txt '*/CMakeLists.txt' '*.cmake' ':!prototypes'
    Confirm-That ($written -contains 'CMakeLists.txt') 'the build''s own CMake files are found' $written
    foreach ($file in $written) {
        Confirm-Unseen "everything $file names can change the build" $file (Get-Content "$root/$file" -Raw) ''
    }

    # A build finds what libraries.yml saved only when the machine, the toolset's step, the paths and
    # the key are the same in both.
    $caches = foreach ($file in 'ci-build.yml', 'libraries.yml') {
        $text = (Get-Content "$PSScriptRoot/../.github/workflows/$file" -Raw) -replace "`r"
        $machine = [regex]::Match($text, 'runs-on: .+').Value
        $toolset = [regex]::Match($text, '(?s) +- id: toolset\n.+?\n\n').Value
        $cache = [regex]::Match($text, '\n +path: [^\n]+\n +key: [^\n]+').Value
        "$machine`n$toolset$cache"
    }
    $same = $caches[0] -ceq $caches[1] -and
        $caches[0] -match '(?s)runs-on: .+- id: toolset.+path: build/shared\n +key: deps-'
    Confirm-That $same 'libraries.yml saves the cache that ci-build.yml looks for' $caches

    # The cache's key and the compiled folder's name read cmake/deps.cmake for the pins. A library
    # declared anywhere else could change its pin and leave both as they were.
    $declaring = @($written | Where-Object {
        (Get-Content "$root/$_" -Raw) -replace '(?m)#.*$' -match 'FetchContent_Declare'
    })
    Confirm-That ("$declaring" -ceq 'cmake/deps.cmake') 'only cmake/deps.cmake declares a library' $declaring

    $build = "$scratch/build"
    $unchecked = 'No picture was checked'
    $null = New-Item -ItemType Directory -Force -Path "$build/CMakeFiles/4.0", "$build/Testing/Temporary"
    Set-Content "$build/CMakeFiles/4.0/CMakeCXXCompiler.cmake" 'set(CMAKE_CXX_COMPILER_VERSION "19.99.1")'
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said" -match '19\.99\.1.*no test log') 'a build with no test log fails and says so' $said
    Set-Content "$build/Testing/Temporary/LastTest.log" 'Start testing'
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('No test program is in the log') -and "$said".Contains('gpuTests.exe: there is no count') -and -not "$said".Contains($unchecked)) 'a test log with no count fails' $said

    # What ctest keeps: a line naming each test ahead of what its program printed.
    $drawn = "2/2 Testing: gpu`nrenderer.cpp(84): MESSAGE: gpu() says yes`n[doctest] test cases:  11 |  11 passed | 0 failed | 2 skipped"
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/2 Testing: hubTests`n[doctest] test cases:   0 |   0 passed | 0 failed | 12 skipped`n$drawn"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and $said -contains 'No test case ran in hubTests.exe, so nothing in it was tested.' -and -not "$said".Contains($unchecked)) 'a count of 0 fails' $said
    Set-Content "$build/Testing/Temporary/LastTest.log" $drawn
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('No test program is in the log') -and -not "$said".Contains($unchecked)) "the graphics program's count doesn't stand in for the others" $said
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/2 Testing: hubTests`n[doctest] test cases:  12 |  12 passed | 0 failed | 0 skipped"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('gpuTests.exe: there is no count') -and -not "$said".Contains($unchecked)) 'a graphics program that never ran fails' $said
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/2 Testing: hubTests`nTEST CASE:  a lamp lights`nlamp.cpp(3): MESSAGE: skipped: no lamp`n[doctest] test cases:  1 |  1 passed | 0 failed | 0 skipped`n$drawn"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and $said -contains 'hubTests.exe: test cases run: 0. Skipped: 1.' -and -not "$said".Contains($unchecked)) 'a run whose only case says it skipped fails' $said
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/3 Testing: hubTests`n[doctest] test cases:  12 |  12 passed | 0 failed | 0 skipped`n2/3 Testing: editorTests`n$drawn"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('editorTests.exe: there is no count')) "another program's count doesn't cover for one that gave none" $said
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/3 Testing: hubTests`n[doctest] test cases:  12 |  12 passed | 0 failed | 0 skipped`n2/3 Testing: links`nlinks: every check passed`n$drawn"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 0 -and -not "$said".Contains('links')) "a script's test isn't taken for a program" $said
    Set-Content "$build/Testing/Temporary/LastTest.log" @'
1/2 Testing: hubTests
TEST CASE:  a lamp lights

lamp.cpp(3): MESSAGE: nothing to see

lamp.cpp(9): MESSAGE: timed: a lamp lit in 3 ms

TEST CASE:  the server answers only on the loopback address

server.cpp(181): MESSAGE: skipped: this machine has no address but the loopback one

[doctest] test cases:  12 |  12 passed | 0 failed | 0 skipped
2/2 Testing: gpu
renderer.cpp(84): MESSAGE: gpu() says yes

[doctest] test cases:  11 |  11 passed | 0 failed | 2 skipped
'@
    $said = @(& $summary $build)
    $expected = '- the server answers only on the loopback address (this machine has no address but the loopback one)'
    Confirm-That ($LASTEXITCODE -eq 0 -and $said -contains 'hubTests.exe: test cases run: 11. Skipped: 1.' -and $said -contains $expected) 'a case that says it skipped is counted and named' $said
    Confirm-That ($said -contains 'gpuTests.exe: test cases run: 11. Skipped: 2.' -and $said -contains '- 2 marked skip() in the code') 'cases doctest skipped are counted' $said
    Confirm-That ($said -contains '- a lamp lit in 3 ms' -and -not "$said".Contains('nothing to see')) 'a figure a case timed is shown' $said
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/2 Testing: hubTests`n[doctest] test cases:  12 |  12 passed | 0 failed | 0 skipped`n2/2 Testing: gpu`nrenderer.cpp(84): MESSAGE: gpu() says no`n[doctest] test cases:   0 |   0 passed | 0 failed | 13 skipped"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('Skipped: 13.') -and "$said".Contains($unchecked) -and "$said".Contains('ORRERY_SOFTWARE=1') -and "$said".Contains("runner's image")) 'a machine with no card fails and says no picture was checked' $said
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/2 Testing: hubTests`n[doctest] test cases:  12 |  12 passed | 0 failed | 0 skipped`n2/2 Testing: gpu`n[doctest] test cases:  11 |  11 passed | 0 failed | 2 skipped"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains($unchecked)) 'a graphics run that never says it can draw fails' $said

    # What a change reaches, asked of made-up ctest and ninja text. Each test has the libraries it's labelled with.
    $labelled = [ordered]@{
        hubTests    = 'core', 'hub'
        editorTests = 'core', 'editor'
        cli         = 'core', 'hub'
        gpu         = 'core', 'render', 'ui'
        links       = 'core', 'hub', 'editor', 'render', 'ui'
    }
    $listed = @($labelled.Keys | ForEach-Object {
            @{ name = $_; properties = @(@{ name = 'LABELS'; value = @($labelled[$_]) }) }
        })
    $ctest = @{ tests = $listed } | ConvertTo-Json -Depth 5
    # editor/ui is a library inside editor's folder, and editor doesn't link it.
    $ninja = @(
        'CMakeFiles/hub.dir/engine/hub/hub.cpp.obj: CXX'
        'CMakeFiles/render.dir/engine/render/scene.cpp.obj: CXX'
        'CMakeFiles/editor.dir/editor/tree.cpp.obj: CXX'
        'CMakeFiles\ui.dir\editor\ui\draw.cpp.obj: CXX'
        'CMakeFiles\ui.dir\editor\ui\sample\room.cpp.obj: CXX'
        'CMakeFiles/deep.dir/editor/deep/inside/x.cpp.obj: CXX'
        'CMakeFiles/unlabelled.dir/editor/unlabelled/x.cpp.obj: CXX'
        'CMakeFiles/orrery.dir/apps/cli/main.cpp.obj: CXX'
        'tests/CMakeFiles/hubTests.dir/unit/hub.cpp.obj: CXX'
        'tests/CMakeFiles/editorTests.dir/unit/tree.cpp.obj: CXX'
        'tests/CMakeFiles/gpuTests.dir/gpu/renderer.cpp.obj: CXX'
        'tests/CMakeFiles/testMain.dir/unit/main.cpp.obj: CXX'
    ) -join "`r`n"

    function Confirm-Reach($name, [string[]]$paths, $build, $run) {
        $said = & $reach $paths $ctest $ninja
        $passed = -not $said.full -and "$($said.build)" -ceq $build -and "$($said.run)" -ceq $run
        Confirm-That $passed $name ($said | ConvertTo-Json -Compress)
    }

    function Confirm-Everything($name, [string[]]$paths, $words, $asked = $ctest) {
        $said = & $reach $paths $asked $ninja
        $passed = $said.full -and -not $said.build -and $said.why.StartsWith('Covers everything') -and $said.why.Contains($words)
        Confirm-That $passed $name ($said | ConvertTo-Json -Compress)
    }

    Confirm-Reach 'one library runs its tests' 'engine/hub/hub.cpp' 'hubReach' 'hubTests cli links'
    foreach ($path in 'editor/ui/draw.cpp', 'editor/ui/draw.h', 'editor/ui/sample/room.cpp', 'editor/ui/icons/lamp.h') {
        Confirm-Reach "$path runs its own library's tests" $path 'uiReach' 'gpu links'
    }
    Confirm-Reach 'a folder in a library that is not one itself' 'editor/panels/tree.h' 'editorReach' 'editorTests links'
    Confirm-Reach 'a library and the one inside its folder' 'editor/tree.cpp', 'editor/ui/draw.cpp' 'editorReach uiReach' 'editorTests gpu links'
    Confirm-Reach 'two libraries run both lots' 'engine/hub/hub.cpp', 'editor/tree.h' 'hubReach editorReach' 'hubTests editorTests cli links'
    Confirm-Reach 'a library and a test file' 'engine/render/scene.cpp', 'tests/unit/tree.cpp' 'renderReach editorTests' 'editorTests gpu links'
    Confirm-Reach 'a test file alone runs its program' 'tests/unit/hub.cpp' 'hubTests' 'hubTests'
    Confirm-Reach 'a graphics test file runs gpu' 'tests/gpu/renderer.cpp' 'gpuTests' 'gpu'
    Confirm-Reach 'a document beside a change is passed over' 'docs/ci.md', 'engine/hub/notes.md', 'tests/unit/hub.cpp' 'hubTests' 'hubTests'

    $said = & $reach 'engine/hub/hub.cpp' $ctest $ninja
    $sentence = 'Covers hubTests, cli and links, as this changes engine/hub. Skips editorTests and gpu, which nothing changed here can reach.'
    Confirm-That ($said.why -ceq $sentence) 'a narrowed run says what it covers and skips' $said.why

    foreach ($path in 'engine/pch.h', 'apps/hub/main.cpp', 'samples/minimal/project.json', 'shaders/mesh.slang',
            'tests/pch.h', 'tests/unit/models/box.gltf', 'CMakeLists.txt', 'tests/CMakeLists.txt', 'cmake/deps.cmake',
            'engine/hub/CMakeLists.txt', 'engine/render/slang.cmake', 'tools/dev.ps1', '.github/workflows/ci.yml',
            '.github/scripts/reach.ps1', '.github/scripts/builds.ps1', 'a-new-folder/x.cpp', 'Engine/hub/hub.cpp', 'engine/Hub/hub.cpp',
            'engine/physics/body.cpp', 'tests/unit/main.cpp', 'tests/unit/gone.cpp') {
        Confirm-Everything "$path runs everything" $path "this changes $path"
    }
    Confirm-Everything 'headers above the code they go with run everything' 'editor/deep/x.h' 'this changes editor/deep/x.h'
    Confirm-Everything 'a library with no test runs everything' 'editor/unlabelled/x.cpp' 'no test is labelled unlabelled'
    Confirm-Everything 'one unknown path beside a known one runs everything' 'engine/hub/hub.cpp', 'tools/dev.ps1' 'tools/dev.ps1'
    Confirm-Everything 'no path left runs everything' 'README.md' 'no changed file'
    Confirm-Everything 'text from ctest that can''t be read runs everything' 'engine/hub/hub.cpp' "couldn't be worked out" 'not json'
    Confirm-Everything 'a ctest that names no test runs everything' 'engine/hub/hub.cpp' 'Covers everything' '{"tests":[]}'

    # Whether main owes a full run after a merge.
    function Confirm-Owed($name, $same, [string[]]$paths, [string[]]$titles, $run, $words) {
        $said = & $owed $same $paths $titles
        Confirm-That ($said.run -is [bool] -and $said.run -eq $run -and $said.why.Contains($words)) $name ($said | ConvertTo-Json -Compress)
    }

    $source = 'engine/hub/hub.cpp'
    Confirm-Owed 'a merge whose own run skipped tests owes a full run' $true $source 'Skipped some tests' $true 'skipped some'
    Confirm-Owed 'a merge whose own run covered every test owes nothing' $true $source 'Ran every test' $false 'covered every test'
    Confirm-Owed 'a full run among several gates is enough' $true $source @('', 'Skipped some tests', 'Ran every test') $false 'covered every test'
    Confirm-Owed 'a merge that changes no build owes nothing' $true @('docs/ci.md', 'README.md') @() $false 'nothing in it'
    Confirm-Owed 'a merge whose gate says nothing owes a full run' $true $source @() $true "doesn't say"
    Confirm-Owed 'a title gate never writes owes a full run' $true $source 'ran every test' $true "doesn't say"
    Confirm-Owed 'a branch that was behind owes a full run, whatever its gate said' $false $source 'Ran every test' $true 'up to date'
    Confirm-Owed 'a push that is no merge owes a full run, documents or not' $false 'docs/ci.md' @() $true 'up to date'

    $gate = Get-Content "$PSScriptRoot/../.github/workflows/ci.yml" -Raw
    foreach ($title in 'true = ''Skipped some tests''', 'false = ''Ran every test''') {
        Confirm-That ($gate.Contains($title)) "gate writes the title that owed.ps1 reads: $title" 'ci.yml has another'
    }

    # What the issue about a red main says.
    $page = 'https://example.com/runs/7'
    $said = & $red 'Merge pull request #61 from someone/`$(whoami) @everyone' 'abc1234' $page 'failure'
    $passed = $said.title -ceq 'main is red' -and $said.body.StartsWith('The merge of #61 (abc1234) got a full run on `main`, and it failed.')
    Confirm-That ($passed -and $said.body.Contains("($page)")) 'a red main names the merge and links the run' $said.body
    Confirm-That (-not ($said.body -match 'whoami|everyone')) "a branch's name stays out of the issue" $said.body
    $said = & $red "Set the lamp`n`nMerge pull request #61 from x" 'abc1234' $page 'cancelled'
    $passed = $said.body.StartsWith('Commit abc1234 got') -and $said.body.Contains('ran out of time')
    Confirm-That $passed 'a run that was cut off, for a commit that is no merge, says both' $said.body

    # The summary, with what run.ps1 leaves behind. Each log is a run of the named tests.
    function Get-Summary($full, $planned, $logged) {
        @{ full = $full; why = 'Ran some.'; run = @($planned) } | ConvertTo-Json | Set-Content "$build/reach.json"
        $log = foreach ($each in $logged) {
            "1/1 Testing: $each"
            if ($each -cmatch 'Tests$') { '[doctest] test cases:  2 |  2 passed | 0 failed | 0 skipped' }
        }
        Set-Content "$build/Testing/Temporary/LastTest.log" $log
        & $summary $build
    }

    $said = @(Get-Summary $false 'hubTests', 'cli' 'hubTests')
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('cli was meant to run')) 'a planned test missing from the log fails' $said
    $said = @(Get-Summary $false 'hubTests', 'cli' 'hubTests', 'cli')
    Confirm-That ($LASTEXITCODE -eq 0 -and $said[0] -ceq 'Ran some.' -and -not "$said".Contains('gpuTests')) 'a gpu test that was skipped on purpose passes' $said
    $said = @(Get-Summary $false 'links' 'links')
    Confirm-That ($LASTEXITCODE -eq 0) 'a narrowed run with no test program passes' $said
    $said = @(Get-Summary $false 'gpu' 'gpu')
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('gpuTests.exe: there is no count')) 'a planned gpu test still has to count its cases' $said
    $said = @(Get-Summary $true 'hubTests' 'hubTests')
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('gpuTests.exe: there is no count')) 'a full run still asks for gpuTests' $said

    Remove-Item "$build/reach.json"
    Set-Content "$build/Testing/Temporary/LastTest.log" "1/2 Testing: hubTests`n[doctest] test cases:  2 |  2 passed | 0 failed | 0 skipped"
    $said = @(& $summary $build)
    Confirm-That ($LASTEXITCODE -eq 1 -and "$said".Contains('gpuTests.exe: there is no count')) 'with no reach.json the summary is as strict as before' $said
} finally {
    $env:GITHUB_ACTIONS = $onGitHub
    if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Recurse -Force }
}

foreach ($failure in $failures) { "failed: $failure" }
"$($cases - $failures.Count) of $cases rule cases passed."
# A native command's code would otherwise be what tools/dev.ps1 reads.
exit [int]($failures.Count -gt 0)
