# Puts the window over the page at the same moments, for one field in its five states and for the command box on its way out of the pill.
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

foreach ($name in $states.Keys) { Shoot "field-$name" $states[$name] }
foreach ($time in $moments) { Shoot "opening-$time" "key Ctrl+K, type la, wait $time" }
Pair ($states.Keys | ForEach-Object { "field-$_" }) ([System.Drawing.Rectangle]::new(1648, 169, 88, 36)) 5 "$PSScriptRoot\shots\states.png"
Pair ($moments | ForEach-Object { "opening-$_" }) ([System.Drawing.Rectangle]::new(616, 0, 696, 620)) 1 "$PSScriptRoot\shots\opening.png"
