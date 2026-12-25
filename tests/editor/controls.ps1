# Puts the approved page's inspector beside ours in each state a person can bring a control to, with the
# page on the left, in dark and in light. It's a tool and tests nothing: somebody looks at what it saves.
#   tests/editor/controls.ps1 [-to <folder>] [-pages <folder>]
# Build first. The pages are the pictures that prototypes/imgui-check/controls.js takes, which are left
# in the main worktree's prototypes/imgui-check/build.
param(
    [string]$to = "$PSScriptRoot\..\..\build\controls",
    [string]$pages
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

# What the pointer does for each. The thumb is caught 60 ms after Spot is pressed, as the page's is.
$states = [ordered]@{
    rest    = 'point 900 900, wait 500'
    pointed = 'point 1690 187, wait 500'
    dragged = 'point 1690 187, wait 500, press, point 1710 187, wait 500'
    slid    = 'point 1694 412, press, point 1734 412, wait 500'
    sliding = 'point 1774 340, wait 1000, press, release, wait 60'
}

# The inspector, and the part of it that each state is about, as left, top, width and height.
$whole = 1544, 36, 376, 526
$close = @{
    rest    = 1560, 322, 344, 160
    pointed = 1648, 169, 172, 72
    dragged = 1648, 169, 172, 72
    slid    = 1648, 394, 252, 60
    sliding = 1648, 322, 252, 36
}
$enlarged = 4

if (-not $pages) {
    $clone = Split-Path (git -C $PSScriptRoot rev-parse --path-format=absolute --git-common-dir)
    $pages = "$clone\prototypes\imgui-check\build"
}

$null = New-Item -ItemType Directory -Force $to
$to = (Resolve-Path $to).ProviderPath
$editor = "$PSScriptRoot\..\..\build\dev\orrery-editor.exe"

# Saves one part of both pictures side by side, enlarged in whole pixels so that nothing is smoothed.
function Save-Pair($page, $ours, $part, $larger, $path) {
    $gap = 16
    $box = [System.Drawing.Rectangle]::new($part[0], $part[1], $part[2], $part[3])
    $wide = $box.Width * $larger
    $tall = $box.Height * $larger
    $pair = [System.Drawing.Bitmap]::new(2 * $wide + $gap, $tall)
    $drawing = [System.Drawing.Graphics]::FromImage($pair)
    $drawing.Clear([System.Drawing.Color]::White)
    $drawing.InterpolationMode = 'NearestNeighbor'
    $drawing.PixelOffsetMode = 'Half'

    $left = 0
    foreach ($file in $page, $ours) {
        $picture = [System.Drawing.Bitmap]::new($file)
        $place = [System.Drawing.Rectangle]::new($left, 0, $wide, $tall)
        $drawing.DrawImage($picture, $place, $box, 'Pixel')
        $picture.Dispose()
        $left += $wide + $gap
    }

    $drawing.Dispose()
    $pair.Save($path)
    $pair.Dispose()
}

foreach ($look in 'dark', 'light') {
    foreach ($state in $states.Keys) {
        $page = "$pages\page-controls-$state-$look.png"
        if (-not (Test-Path $page)) {
            throw "There's no $page. Take the page's pictures with prototypes/imgui-check/controls.js."
        }

        $script = "$to\$state.script"
        $states[$state] | Set-Content $script
        $shot = "$to\ours-$state-$look.png"
        $flags = @(if ($look -eq 'light') { '--light' })
        & $editor --sheet --script $script --shot $shot @flags
        if ($LASTEXITCODE) { throw "orrery-editor didn't save $shot." }

        Save-Pair $page $shot $whole 1 "$to\controls-$state-$look.png"
        Save-Pair $page $shot $close[$state] $enlarged "$to\controls-$state-$look-close.png"
    }
}
