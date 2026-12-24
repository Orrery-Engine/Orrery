# Puts the window over the page at the same moments, for one field in its five states and for the command box on its way out of the pill.
# The inspector's edge in the scene list's light goes side by side, the page on the left.
#   prototypes/imgui-check/moving.ps1
# Run build.ps1 first, and movement.js through Playwright, which leaves its pictures of the page in build.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

# The pointer goes to the same place in the first field, and the clock stops at the same time.
$states = [ordered]@{
    rest = 'wait 300'
    pointed = 'point 1692 187, wait 300'
    dragged = 'point 1692 187, wait 300, press, point 1712 187, wait 300'
    chosen = 'point 1692 187, press, release, wait 300'
    caret = 'point 1692 187, press, release, wait 200, key Home, key RightArrow, key RightArrow, wait 100'
}
$moments = 40, 80, 130, 220

function Shoot($name, $steps) {
    & "$PSScriptRoot\build\check.exe" --size 1920x1080 --scale 1 --movement on --script $steps --shot "$PSScriptRoot\build\native-$name.png" | Out-Null
    if ($LASTEXITCODE) { throw "The picture of $name was not saved." }
}

# One column for each name, the page in the upper row and the window in the lower.
function Pair($names, $box, $larger, $path) {
    $gap = 12
    $wide = $box.Width * $larger; $tall = $box.Height * $larger
    $sheet = [System.Drawing.Bitmap]::new($names.Count * ($wide + $gap) - $gap, 2 * $tall + $gap)
    $to = [System.Drawing.Graphics]::FromImage($sheet)
    $to.Clear([System.Drawing.Color]::White)
    $to.InterpolationMode = 'NearestNeighbor'; $to.PixelOffsetMode = 'Half'
    $column = 0
    foreach ($name in $names) {
        $row = 0
        foreach ($from in 'page', 'native') {
            $picture = [System.Drawing.Bitmap]::new("$PSScriptRoot\build\$from-$name.png")
            $to.DrawImage($picture, [System.Drawing.Rectangle]::new($column * ($wide + $gap), $row * ($tall + $gap), $wide, $tall), $box, 'Pixel')
            $picture.Dispose()
            $row++
        }
        $column++
    }
    $to.Dispose(); $sheet.Save($path); $sheet.Dispose()
}

# The whole of the inspector's edge at its own size, then its top, middle and foot six times as large.
function Edges($path) {
    $gap = 12; $larger = 6
    $whole = [System.Drawing.Rectangle]::new(1544, 36, 200, 490)
    $close = foreach ($top in 40, 250, 472) { [System.Drawing.Rectangle]::new(1546, $top, 32, 50) }
    $wide = 2 * $close[0].Width * $larger + $gap
    $sheet = [System.Drawing.Bitmap]::new(2 * $whole.Width + 2 * $gap + $wide, [Math]::Max($whole.Height, $close.Count * ($close[0].Height * $larger + $gap) - $gap))
    $to = [System.Drawing.Graphics]::FromImage($sheet)
    $to.Clear([System.Drawing.Color]::White)
    $to.InterpolationMode = 'NearestNeighbor'; $to.PixelOffsetMode = 'Half'
    $column = 0
    foreach ($from in 'page', 'native') {
        $picture = [System.Drawing.Bitmap]::new("$PSScriptRoot\build\$from-edge.png")
        $to.DrawImage($picture, [System.Drawing.Rectangle]::new($column * ($whole.Width + $gap), 0, $whole.Width, $whole.Height), $whole, 'Pixel')
        $row = 0
        foreach ($box in $close) {
            $place = [System.Drawing.Rectangle]::new(2 * ($whole.Width + $gap) + $column * ($box.Width * $larger + $gap), $row * ($box.Height * $larger + $gap), $box.Width * $larger, $box.Height * $larger)
            $to.DrawImage($picture, $place, $box, 'Pixel')
            $row++
        }
        $picture.Dispose()
        $column++
    }
    $to.Dispose(); $sheet.Save($path); $sheet.Dispose()
}

& "$PSScriptRoot\build\check.exe" --size 1920x1080 --scale 1 --glow --shot "$PSScriptRoot\build\native-edge.png"
if ($LASTEXITCODE) { throw 'The picture of the edge was not saved.' }
Edges "$PSScriptRoot\shots\edge-light.png"
foreach ($name in $states.Keys) { Shoot "field-$name" $states[$name] }
foreach ($time in $moments) { Shoot "opening-$time" "key Ctrl+K, type la, wait $time" }
Pair ($states.Keys | ForEach-Object { "field-$_" }) ([System.Drawing.Rectangle]::new(1648, 169, 88, 36)) 5 "$PSScriptRoot\shots\states.png"
Pair ($moments | ForEach-Object { "opening-$_" }) ([System.Drawing.Rectangle]::new(616, 0, 696, 620)) 1 "$PSScriptRoot\shots\opening.png"
