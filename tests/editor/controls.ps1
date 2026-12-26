# Puts the approved page's inspector beside ours in each state a person can bring a control to, with the
# page on the left, in dark and in light, and at 150% too for a field that's being typed in. It's a tool and tests nothing: somebody looks at what it saves.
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
    focused = 'point 1690 187, press, release, point 900 900, wait 500'
    caret   = 'point 1690 187, press, release, point 900 900, wait 500, type 3.75, key Left, wait 300'
}

# The inspector, and the part of it that each state is about, as left, top, width and height.
$whole = 1544, 36, 376, 526
$close = @{
    rest    = 1560, 322, 344, 160
    pointed = 1648, 169, 172, 72
    dragged = 1648, 169, 172, 72
    slid    = 1648, 394, 252, 60
    sliding = 1648, 322, 252, 36
    focused = 1648, 169, 172, 72
    caret   = 1648, 169, 172, 72
}
$enlarged = 4

# The states that are looked at 150% as well.
$typing = 'focused', 'caret'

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

foreach ($look in 'dark', 'light') {
    foreach ($state in $states.Keys) {
        foreach ($scale in @(1) + @(if ($state -in $typing) { 1.5 })) {
            $end = if ($scale -eq 1) { $look } else { "$look-$($scale * 100)" }
            $page = "$pages\page-controls-$state-$end.png"
            if (-not (Test-Path $page)) {
                throw "There's no $page. Take the page's pictures with prototypes/imgui-check/controls.js."
            }

            $script = "$to\$state.script"
            $states[$state] | Set-Content $script
            $shot = "$to\ours-$state-$end.png"
            $flags = @('--scale', $scale, '--size', "$(1920 * $scale)x$(1080 * $scale)")
            if ($look -eq 'light') { $flags += '--light' }
            & $editor --sheet --script $script --shot $shot @flags
            if ($LASTEXITCODE) { throw "orrery-editor didn't save $shot." }

            Save-Pair $page $shot $whole 1 "$to\controls-$state-$end.png" $scale
            Save-Pair $page $shot $close[$state] $enlarged "$to\controls-$state-$end-close.png" $scale
        }
    }
}

# Dark over light for each of the four, close to.
$closes = foreach ($state in $four) {
    foreach ($look in 'dark', 'light') { "$to\controls-$state-$look-close.png" }
}
Save-Column $closes "$to\controls.png"
