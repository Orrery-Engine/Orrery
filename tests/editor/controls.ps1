# Puts the approved page's inspector beside ours in each state a person can bring a control to, with
# the page on the left, in dark and in light, and at 150% too for typing and the colour picker. The
# states the page hasn't got are ours alone. It also prints how far the picker's colours are from the
# page's at a few places. It's a tool and tests nothing: somebody looks at what it saves.
#   tests/editor/controls.ps1 [-to <folder>] [-pages <folder>]
# Build first. The pages are the pictures that prototypes/imgui-check/controls.js takes, which are left
# in the main worktree's prototypes/imgui-check/build. Where one is missing ours is saved alone, and the
# missing ones are listed at the end.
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
    focused = 'point 1690 187, press, release, point 900 900, wait 500'
    caret   = 'point 1690 187, press, release, point 900 900, wait 500, type 3.75, key Left, wait 300'
    hex     = 'point 1780 376, press, release, point 900 900, wait 500'
    patch   = 'point 1666 376, wait 500'
    picker  = 'point 1666 376, press, release, point 900 900, wait 500'
    picked  = 'point 1666 376, press, release, wait 500, point 1820 442, press, wait 500'
}

# The inspector, and the part of it that each state is about, as left, top, width and height.
$whole = 1544, 36, 376, 580
$close = @{
    rest    = 1560, 322, 344, 160
    pointed = 1648, 169, 172, 72
    dragged = 1648, 169, 172, 72
    slid    = 1648, 394, 252, 60
    sliding = 1648, 322, 252, 36
    focused = 1648, 169, 172, 72
    caret   = 1648, 169, 172, 72
    hex     = 1640, 354, 264, 44
    patch   = 1640, 354, 264, 44
    picker  = 1636, 350, 268, 256
    picked  = 1636, 350, 268, 256
}
$enlarged = 4

# Places in the picker's square and on its strip that no marker lies on, across and down. The first
# three are on the square's diagonal, where a seam would be.
$shades = (1716, 442), (1768, 476), (1820, 510), (1716, 510), (1690, 420), (1850, 530), (1668, 540),
    (1702, 562), (1733, 562), (1768, 562), (1803, 562), (1868, 562)

# What the page hasn't got: the steps, the part to look at and how much larger, and the window it's in
# where that isn't 1920 by 1080. The bar is only there with movement off.
$alone = [ordered]@{
    switch       = @{ steps = 'point 1670 472, press, release, wait 500'; part = 1560, 448, 344, 48; larger = 3 }
    long         = @{ steps = 'point 1700 80, press, release, type The brass lamp on the shelf by the window, key Enter, ' +
                              'point 1690 187, press, release, type -100000000, key Enter, point 900 900, wait 500'
                      part = 1552, 36, 360, 170; larger = 2 }
    name         = @{ steps = 'point 1650 88, press, release, point 900 900, wait 300'; part = 1552, 36, 360, 100; larger = 2 }
    waiting      = @{ steps = 'point 1690 187, press, release, type 3, key Ctrl+K, point 900 900, wait 500'
                      part = 1552, 36, 360, 170; larger = 2 }
    'top'        = @{ steps = 'point 900 900, wait 500'; part = 0, 0, 1920, 44; larger = 1 }
    'top-box'    = @{ steps = 'key Ctrl+K, point 900 900, wait 500'; part = 0, 0, 1920, 44; larger = 1 }
    'top-narrow' = @{ steps = 'wait 500'; part = 0, 0, 420, 44; larger = 2; size = '420x700' }
    black        = @{ steps = 'point 1666 376, press, release, wait 500, point 1820 442, press, point 1820 700, wait 500'
                      part = 1636, 350, 268, 256; larger = 3 }
    'far-end'    = @{ steps = 'point 1666 376, press, release, wait 500, point 1768 562, press, point 1919 562, wait 500'
                      part = 1636, 350, 268, 256; larger = 3 }
    add          = @{ steps = 'point 1734 524, wait 500'; part = 1552, 490, 360, 60; larger = 2 }
    bar          = @{ steps = 'wait 500'; part = 700, 940, 520, 90; larger = 2; movement = 'off' }
    'bar-narrow' = @{ steps = 'wait 500'; part = 0, 0, 380, 700; larger = 2; size = '380x700'; movement = 'off' }
}

# The states that are looked at 150% as well.
$both = 'focused', 'caret', 'hex', 'picker', 'picked'

# The four that make up controls.png.
$four = 'rest', 'pointed', 'dragged', 'focused'

if (-not $pages) {
    $clone = Split-Path (git -C $PSScriptRoot rev-parse --path-format=absolute --git-common-dir)
    $pages = "$clone\prototypes\imgui-check\build"
}

$null = New-Item -ItemType Directory -Force $to
$to = (Resolve-Path $to).ProviderPath
$editor = "$PSScriptRoot\..\..\build\dev\orrery-editor.exe"

# Saves one part of both pictures side by side, enlarged in whole pixels so that nothing is smoothed.
function Save-Pair($page, $ours, $part, $larger, $path, $scale = 1) {
    $gap = 16
    $sides = $part | ForEach-Object { [int]($_ * $scale) }
    $box = [System.Drawing.Rectangle]::new($sides[0], $sides[1], $sides[2], $sides[3])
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

# Saves one part of a picture, enlarged the same way.
function Save-Part($file, $part, $larger, $path, $scale = 1) {
    $picture = [System.Drawing.Bitmap]::new($file)
    $sides = $part | ForEach-Object { [int]($_ * $scale) }
    $box = [System.Drawing.Rectangle]::new($sides[0], $sides[1], $sides[2], $sides[3])
    $place = [System.Drawing.Rectangle]::new(0, 0, $box.Width * $larger, $box.Height * $larger)
    $saved = [System.Drawing.Bitmap]::new($place.Width, $place.Height)
    $drawing = [System.Drawing.Graphics]::FromImage($saved)
    $drawing.InterpolationMode = 'NearestNeighbor'
    $drawing.PixelOffsetMode = 'Half'

    $drawing.DrawImage($picture, $place, $box, 'Pixel')
    $drawing.Dispose()
    $picture.Dispose()
    $saved.Save($path)
    $saved.Dispose()
}

# Puts pictures that are already saved under each other.
function Save-Column([string[]]$files, $path) {
    $gap = 16
    $pictures = $files | ForEach-Object { [System.Drawing.Bitmap]::new($_) }
    $wide = [int]($pictures | Measure-Object Width -Maximum).Maximum
    $tall = [int]($pictures | Measure-Object Height -Sum).Sum + $gap * ($pictures.Count - 1)
    $column = [System.Drawing.Bitmap]::new($wide, $tall)
    $drawing = [System.Drawing.Graphics]::FromImage($column)
    $drawing.Clear([System.Drawing.Color]::White)

    $top = 0
    foreach ($picture in $pictures) {
        $drawing.DrawImage($picture, 0, $top, $picture.Width, $picture.Height)
        $top += $picture.Height + $gap
        $picture.Dispose()
    }

    $drawing.Dispose()
    $column.Save($path)
    $column.Dispose()
}

# Prints ours beside the page's at each of the places above, as red, green and blue out of 255.
function Show-Shades($page, $ours, $title) {
    $one = [System.Drawing.Bitmap]::new($page)
    $other = [System.Drawing.Bitmap]::new($ours)

    Write-Host $title
    foreach ($place in $shades) {
        $want = $one.GetPixel($place[0], $place[1])
        $have = $other.GetPixel($place[0], $place[1])
        $most = ('R', 'G', 'B' | ForEach-Object { [Math]::Abs($want.$_ - $have.$_) } | Measure-Object -Maximum).Maximum
        Write-Host ('  {0}, {1}: page {2} {3} {4}, ours {5} {6} {7}, {8} apart' -f
            $place[0], $place[1], $want.R, $want.G, $want.B, $have.R, $have.G, $have.B, $most)
    }

    $one.Dispose()
    $other.Dispose()
}

$missing = @()

foreach ($look in 'dark', 'light') {
    foreach ($state in $states.Keys) {
        foreach ($scale in @(1) + @(if ($state -in $both) { 1.5 })) {
            $end = if ($scale -eq 1) { $look } else { "$look-$($scale * 100)" }
            $page = "$pages\page-controls-$state-$end.png"
            $script = "$to\$state.script"
            $states[$state] | Set-Content $script
            $shot = "$to\ours-$state-$end.png"
            $flags = @('--scale', $scale, '--size', "$(1920 * $scale)x$(1080 * $scale)")
            if ($look -eq 'light') { $flags += '--light' }
            & $editor --sheet --script $script --shot $shot @flags
            if ($LASTEXITCODE) { throw "orrery-editor didn't save $shot." }

            # Ours alone takes the pair's name, or a pair from an earlier run would be left there.
            if (-not (Test-Path $page)) {
                $name = Split-Path $page -Leaf
                Write-Host "There's no $name, so ours is saved alone."
                $missing += $name
                Save-Part $shot $whole 1 "$to\controls-$state-$end.png" $scale
                Save-Part $shot $close[$state] $enlarged "$to\controls-$state-$end-close.png" $scale
                continue
            }

            Save-Pair $page $shot $whole 1 "$to\controls-$state-$end.png" $scale
            Save-Pair $page $shot $close[$state] $enlarged "$to\controls-$state-$end-close.png" $scale
            if ($state -eq 'picker' -and $scale -eq 1) {
                Show-Shades $page $shot "The picker's colours, $look"
            }
        }
    }
}

foreach ($look in 'dark', 'light') {
    foreach ($state in $alone.Keys) {
        $one = $alone[$state]
        $script = "$to\$state.script"
        $one.steps | Set-Content $script
        $shot = "$to\ours-$state-$look.png"
        $flags = @('--size', ($one.size ?? '1920x1080'), '--movement', ($one.movement ?? 'on'))
        if ($look -eq 'light') { $flags += '--light' }
        & $editor --sheet --script $script --shot $shot @flags
        if ($LASTEXITCODE) { throw "orrery-editor didn't save $shot." }

        Save-Part $shot $one.part $one.larger "$to\controls-$state-$look.png"
    }
}

# Dark over light for each of the four, close to.
$closes = foreach ($state in $four) {
    foreach ($look in 'dark', 'light') { "$to\controls-$state-$look-close.png" }
}
Save-Column $closes "$to\controls.png"

if ($missing) {
    Write-Host "This isn't a whole set. $($missing.Count) of the page's pictures are missing from ${pages}:"
    $missing | ForEach-Object { Write-Host "  $_" }
    Write-Host "Take them with prototypes/imgui-check/controls.js."
}
