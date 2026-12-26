# Weighs the editor's letters, its glass and the light on its panels against the approved page's, and
# puts the two side by side with the page on the left. Both have the command box open first, which dims
# them alike, and the light is then compared again with it shut. Ctrl+K opens ours, as the page's was. It's a tool and tests nothing:
# somebody reads what it prints and looks at what it saves.
#   tests/editor/compare.ps1 [-to <folder>] [-pages <folder>]
# Build first. The pages are the pictures that prototypes/imgui-check/edge.js takes, which are left
# in the main worktree's prototypes/imgui-check/build.
param(
    [string]$to = "$PSScriptRoot\..\..\build\compare",
    [string]$pages
)

$ErrorActionPreference = 'Stop'

# How much a close-up is enlarged at 100% and at 150%, which brings both out the same size.
$enlarged = @{ 1.0 = 6; 1.5 = 4 }

# The words, each with the box it's in, as left, top, width and height in the page's pixels. The top
# left corner of a box has nothing on it but what's behind the word.
$words = [ordered]@{
    'Lamp, 17 strong'       = 1634, 66, 48, 24
    'Transform, 13 strong'  = 1566, 146, 64, 18
    'Add component, 13'     = 1693, 478, 98, 20
    '-0.42, 13'             = 1688, 178, 37, 18
    '1.22, 13'              = 1862, 178, 28, 18
    'Position, 12'          = 1566, 179, 46, 17
    'Note under Lumens, 12' = 1650, 431, 190, 18
}

# What the close-ups show.
$places = [ordered]@{
    'transform' = 1560, 136, 176, 72
    'note'      = 1646, 428, 176, 72
    'lamp'      = 1628, 60, 88, 36
}

# How much lower ours is than the page's, in the page's pixels. The page has the lamp's ID under its
# name, and ours has the name alone in the middle of the picture. Ours also has a row for shadows, with
# the button that adds a component under it.
$lower = @{ 'Lamp, 17 strong' = 10; 'lamp' = 10; 'Add component, 13' = 36 }

# Places on the glass with nothing written on them, on the page or on ours.
$bare = [ordered]@{
    'top middle' = 880, 140, 60, 24
    'top right'  = 1140, 140, 60, 24
    'middle'     = 960, 400, 60, 24
    'left foot'  = 780, 598, 60, 14
    'right foot' = 1150, 600, 60, 24
}

# The glass with some of the room round it.
$glass = 564, 84, 800, 640

# The edges that face the view: the left column's, and the inspector's. Each has where its line is,
# where a part of its face is that nothing is written on, and the heights that are compared. Ours has
# a gap between two panels on the left where the page has one, and round corners beside it.
$edges = [ordered]@{
    'left'  = @{ line = 263; face = 257; heights = 70, 130, 200, 270, 320, 400, 500, 600, 700, 800, 900, 1000, 1040 }
    'right' = @{ line = 1552; face = 1556; heights = 70, 120, 200, 280, 340, 400, 460, 490 }
}

# The backdrop between the left column and the view.
$between = 267

# Where the light is looked at closely, with some of the view beside it.
$lights = [ordered]@{
    'candles' = 200, 880, 96, 64
    'window'  = 200, 180, 96, 64
    'dark'    = 1526, 200, 96, 64
    'gap'     = 200, 1024, 96, 56
}

# The icons that are in the same place on both: copy, the fold and the axes' link from the inspector,
# and the search from the command box.
$icons = @(
    @(1870, 76, 24, 24), @(1876, 143, 24, 24), @(1622, 247, 24, 24), @(640, 140, 24, 24)
)

if (-not $pages) {
    $clone = Split-Path (git -C $PSScriptRoot rev-parse --path-format=absolute --git-common-dir)
    $pages = "$clone\prototypes\imgui-check\build"
}

$parts = 'System.Drawing.Common', 'System.Drawing.Primitives', 'System.Private.Windows.GdiPlus',
    'System.Private.Windows.Core'
Add-Type -ReferencedAssemblies $parts -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;

public static class Pictures {
    const int gap = 16;

    // A part of both pictures, side by side and enlarged. Ours can be some pixels lower.
    public static void Pair(Bitmap page, Bitmap ours, Rectangle box, int lower, int larger,
        string path) {
        int width = box.Width * larger, height = box.Height * larger;
        using var pair = new Bitmap(width * 2 + gap, height);
        using var drawing = Graphics.FromImage(pair);
        drawing.Clear(Color.White);

        // Whole pixels, so that nothing smooths what's being judged.
        drawing.InterpolationMode = InterpolationMode.NearestNeighbor;
        drawing.PixelOffsetMode = PixelOffsetMode.Half;
        drawing.DrawImage(page, new Rectangle(0, 0, width, height), box, GraphicsUnit.Pixel);
        box.Offset(0, lower);
        drawing.DrawImage(ours, new Rectangle(width + gap, 0, width, height), box,
            GraphicsUnit.Pixel);
        pair.Save(path);
    }

    // Small pieces of the page in a row, and the same pieces of ours in a row under them.
    public static void Rows(Bitmap page, Bitmap ours, Rectangle[] boxes, int larger,
        string path) {
        int side = boxes[0].Width * larger;
        using var rows = new Bitmap(side * boxes.Length, side * 2 + gap);
        using var drawing = Graphics.FromImage(rows);
        drawing.Clear(Color.White);
        drawing.InterpolationMode = InterpolationMode.NearestNeighbor;
        drawing.PixelOffsetMode = PixelOffsetMode.Half;

        for (int index = 0; index < boxes.Length; index++) {
            int left = index * side;
            drawing.DrawImage(page, new Rectangle(left, 0, side, side), boxes[index],
                GraphicsUnit.Pixel);
            drawing.DrawImage(ours, new Rectangle(left, side + gap, side, side), boxes[index],
                GraphicsUnit.Pixel);
        }
        rows.Save(path);
    }

    // The average red, green and blue in a box.
    public static double[] Mean(Bitmap from, Rectangle box) {
        double red = 0, green = 0, blue = 0, count = box.Width * box.Height;

        for (int y = box.Top; y < box.Bottom; y++) {
            for (int x = box.Left; x < box.Right; x++) {
                Color colour = from.GetPixel(x, y);
                red += colour.R;
                green += colour.G;
                blue += colour.B;
            }
        }

        return new[] { red / count, green / count, blue / count };
    }

    static double Light(Color colour) {
        return 0.2126 * colour.R + 0.7152 * colour.G + 0.0722 * colour.B;
    }

    // How much light the words add to what's behind them, or take from it, as a share of what the
    // page's do. Then how far apart the two pictures are on average, as a share of the same.
    public static double[] Weigh(Bitmap page, Bitmap ours, Rectangle box, int lower) {
        double pageGround = Light(page.GetPixel(box.X, box.Y));
        double ourGround = Light(ours.GetPixel(box.X, box.Y + lower));
        double pageSum = 0, ourSum = 0, apart = 0;

        for (int y = box.Top; y < box.Bottom; y++) {
            for (int x = box.Left; x < box.Right; x++) {
                double theirs = Light(page.GetPixel(x, y)) - pageGround;
                double mine = Light(ours.GetPixel(x, y + lower)) - ourGround;
                pageSum += theirs;
                ourSum += mine;
                apart += Math.Abs(theirs - mine);
            }
        }

        return new[] { ourSum / pageSum, apart / Math.Abs(pageSum), pageGround, ourGround };
    }
}
'@

# A box on the page as a box on a picture at a scale.
function Get-Place($box, $scale) {
    $sides = $box | ForEach-Object { [int][Math]::Round($_ * $scale) }
    [System.Drawing.Rectangle]::new($sides[0], $sides[1], $sides[2], $sides[3])
}

# Saves a picture of our sheet in a look at a scale, with whatever else the editor is told.
function Save-Sheet($shot, $look, $scale, $more) {
    $flags = @(if ($look -eq 'light') { '--light' }) + $more
    $size = "$(1920 * $scale)x$(1080 * $scale)"
    & $editor --sheet --size $size --scale $scale @flags --shot $shot
    if ($LASTEXITCODE) { throw "orrery-editor didn't save $shot." }
}

# The light on the panels beside the page's, in numbers and in pictures named for this.
function Compare-Light($theirs, $ours, $scale, $name) {
    "  the light's red, green and blue, the page's first"
    foreach ($edge in $edges.Keys) {
        foreach ($height in $edges[$edge].heights) {
            $parts = [ordered]@{ 'line' = $edges[$edge].line, 1; 'face' = $edges[$edge].face, 3 }
            if ($edge -eq 'left') { $parts['backdrop'] = $between, 2 }
            foreach ($part in $parts.Keys) {
                $left, $wide = $parts[$part]
                $box = Get-Place @($left, $height, $wide, 6) $scale
                $their = [Pictures]::Mean($theirs, $box)
                $our = [Pictures]::Mean($ours, $box)
                '  {0,-24} {1,5:0.0} {2,5:0.0} {3,5:0.0}   {4,5:0.0} {5,5:0.0} {6,5:0.0}' -f (
                    @("$edge $part at $height") + $their + $our)
            }
        }
    }
    foreach ($place in $lights.Keys) {
        $box = Get-Place $lights[$place] $scale
        [Pictures]::Pair($theirs, $ours, $box, 0, $enlarged[$scale], "$to\sheet-$name-light-$place.png")
    }
    $whole = [System.Drawing.Rectangle]::new(0, 0, $theirs.Width, $theirs.Height)
    [Pictures]::Pair($theirs, $ours, $whole, 0, 1, "$to\sheet-$name-whole.png")
}

# A picture of the page, which has to have been taken already.
function Get-Page($name) {
    $page = "$pages\$name.png"
    if (-not (Test-Path $page)) {
        throw "There's no $page. Take the page's pictures with prototypes/imgui-check/edge.js."
    }
    $page
}

$null = New-Item -ItemType Directory -Force $to
$to = (Resolve-Path $to).ProviderPath
$editor = "$PSScriptRoot\..\..\build\dev\orrery-editor.exe"

$open = "$to\open.script"
'key Ctrl+K' | Set-Content $open

foreach ($scale in 1.0, 1.5) {
    foreach ($look in 'dark', 'light') {
        $percent = [int](100 * $scale)
        $name = if ($percent -eq 100) { $look } else { "$look-$percent" }
        $shot = "$to\sheet-$name.png"

        $page = Get-Page "page-edge-$look-$percent"
        Save-Sheet $shot $look $scale @('--script', $open)

        $theirs = [System.Drawing.Bitmap]::new($page)
        $ours = [System.Drawing.Bitmap]::new($shot)
        try {
            "$look at $percent%"
            foreach ($word in $words.Keys) {
                $box = Get-Place $words[$word] $scale
                $weight, $apart, $pageGround, $ourGround = [Pictures]::Weigh(
                    $theirs, $ours, $box, $lower[$word] * $scale)
                '  {0,-24} weight {1,5:p0} of the page, apart by {2,4:p0}, on {3:0} and {4:0}' -f `
                    $word, $weight, $apart, $pageGround, $ourGround
            }

            foreach ($place in $places.Keys) {
                $box = Get-Place $places[$place] $scale
                [Pictures]::Pair($theirs, $ours, $box, $lower[$place] * $scale, $enlarged[$scale],
                    "$to\sheet-$name-$place.png")
            }

            "  the glass's red, green and blue, the page's first"
            foreach ($place in $bare.Keys) {
                $box = Get-Place $bare[$place] $scale
                $their = [Pictures]::Mean($theirs, $box)
                $our = [Pictures]::Mean($ours, $box)
                '  {0,-24} {1,5:0.0} {2,5:0.0} {3,5:0.0}   {4,5:0.0} {5,5:0.0} {6,5:0.0}' -f (
                    @($place) + $their + $our)
            }

            Compare-Light $theirs $ours $scale $name

            $box = Get-Place $glass $scale
            [Pictures]::Pair($theirs, $ours, $box, 0, 1, "$to\sheet-$name-glass.png")

            $boxes = $icons | ForEach-Object { Get-Place $_ $scale }
            [Pictures]::Rows($theirs, $ours, $boxes, $enlarged[$scale], "$to\sheet-$name-icons.png")
        } finally {
            $theirs.Dispose()
            $ours.Dispose()
        }

        $shot = "$to\sheet-open-$name.png"
        $page = Get-Page "page-open-$look-$percent"
        Save-Sheet $shot $look $scale @()

        $theirs = [System.Drawing.Bitmap]::new($page)
        $ours = [System.Drawing.Bitmap]::new($shot)
        try {
            "$look at $percent%, with the command box shut"
            Compare-Light $theirs $ours $scale "open-$name"
        } finally {
            $theirs.Dispose()
            $ours.Dispose()
        }
    }
}
