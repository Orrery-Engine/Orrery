# Weighs the editor's letters against the approved page's, and puts the two side by side with the
# page on the left. It's a tool and tests nothing: somebody reads what it prints and looks at what
# it saves.
#   tests/editor/compare.ps1 [-to <folder>] [-pages <folder>]
# Build first. The pages are the pictures that prototypes/imgui-check/page.js takes, which are left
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

public static class Letters {
    const int gap = 16;

    // The same part of both pictures, side by side and enlarged.
    public static void Pair(Bitmap page, Bitmap ours, Rectangle box, int larger, string path) {
        int width = box.Width * larger, height = box.Height * larger;
        using var pair = new Bitmap(width * 2 + gap, height);
        using var drawing = Graphics.FromImage(pair);
        drawing.Clear(Color.White);

        // Whole pixels, so that nothing smooths what's being judged.
        drawing.InterpolationMode = InterpolationMode.NearestNeighbor;
        drawing.PixelOffsetMode = PixelOffsetMode.Half;
        drawing.DrawImage(page, new Rectangle(0, 0, width, height), box, GraphicsUnit.Pixel);
        drawing.DrawImage(ours, new Rectangle(width + gap, 0, width, height), box,
            GraphicsUnit.Pixel);
        pair.Save(path);
    }

    static double Light(Color colour) {
        return 0.2126 * colour.R + 0.7152 * colour.G + 0.0722 * colour.B;
    }

    // How much light the words add to what's behind them, or take from it, as a share of what the
    // page's do. Then how far apart the two pictures are on average, as a share of the same.
    public static double[] Weigh(Bitmap page, Bitmap ours, Rectangle box) {
        double pageGround = Light(page.GetPixel(box.X, box.Y));
        double ourGround = Light(ours.GetPixel(box.X, box.Y));
        double pageSum = 0, ourSum = 0, apart = 0;

        for (int y = box.Top; y < box.Bottom; y++) {
            for (int x = box.Left; x < box.Right; x++) {
                double theirs = Light(page.GetPixel(x, y)) - pageGround;
                double mine = Light(ours.GetPixel(x, y)) - ourGround;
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

$null = New-Item -ItemType Directory -Force $to
$to = (Resolve-Path $to).ProviderPath
$editor = "$PSScriptRoot\..\..\build\dev\orrery-editor.exe"

foreach ($scale in 1.0, 1.5) {
    foreach ($look in 'dark', 'light') {
        $percent = [int](100 * $scale)
        $name = if ($percent -eq 100) { $look } else { "$look-$percent" }
        $shot = "$to\sheet-$name.png"

        $page = "$pages\page-inspector-$look-$percent.png"
        if (-not (Test-Path $page)) {
            throw "There's no $page. Take the page's pictures with prototypes/imgui-check/page.js."
        }

        $flags = @(if ($look -eq 'light') { '--light' })
        $size = "$(1920 * $scale)x$(1080 * $scale)"
        & $editor --sheet --size $size --scale $scale @flags --shot $shot
        if ($LASTEXITCODE) { throw "orrery-editor didn't save $shot." }

        $theirs = [System.Drawing.Bitmap]::new($page)
        $ours = [System.Drawing.Bitmap]::new($shot)
        try {
            "$look at $percent%"
            foreach ($word in $words.Keys) {
                $box = Get-Place $words[$word] $scale
                $weight, $apart, $pageGround, $ourGround = [Letters]::Weigh($theirs, $ours, $box)
                '  {0,-24} weight {1,5:p0} of the page, apart by {2,4:p0}, on {3:0} and {4:0}' -f `
                    $word, $weight, $apart, $pageGround, $ourGround
            }

            foreach ($place in $places.Keys) {
                $box = Get-Place $places[$place] $scale
                [Letters]::Pair($theirs, $ours, $box, $enlarged[$scale],
                    "$to\sheet-$name-$place.png")
            }
        } finally {
            $theirs.Dispose()
            $ours.Dispose()
        }
    }
}
