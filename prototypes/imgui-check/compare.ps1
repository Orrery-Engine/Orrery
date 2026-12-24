# Puts the page and the native window side by side, page on the left, and measures how far apart they are.
#   prototypes/imgui-check/compare.ps1 [-text shaped]
# Run build.ps1 first, and page.js through Playwright, which leaves page-100.png and page-150.png in build.
param([ValidateSet('plain', 'loader', 'shaped')][string]$text = 'shaped', [string]$to = "$PSScriptRoot\shots")
$ErrorActionPreference = 'Stop'

Add-Type -ReferencedAssemblies System.Drawing.Common, System.Drawing.Primitives, System.Private.Windows.GdiPlus, System.Private.Windows.Core -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;

public static class Pictures {
    static void Copy(Graphics to, Bitmap from, Rectangle box, int left, int larger) {
        to.DrawImage(from, new Rectangle(left, 0, box.Width * larger, box.Height * larger), box, GraphicsUnit.Pixel);
    }

    public static void Pair(Bitmap page, Bitmap native, Rectangle box, int down, int larger, string path) {
        const int gap = 16;
        using var pair = new Bitmap(box.Width * larger * 2 + gap, box.Height * larger);
        using var to = Graphics.FromImage(pair);
        to.Clear(Color.White);
        // Whole pixels, so no viewer or filter smooths what is being judged.
        to.InterpolationMode = InterpolationMode.NearestNeighbor;
        to.PixelOffsetMode = PixelOffsetMode.Half;
        Copy(to, page, box, 0, larger);
        box.Y -= down;
        Copy(to, native, box, box.Width * larger + gap, larger);
        pair.Save(path);
    }

    static double Light(Color colour) { return 0.2126 * colour.R + 0.7152 * colour.G + 0.0722 * colour.B; }

    // How much light the words add to what's behind them on each side, and the average distance between the two pictures.
    public static double[] Weigh(Bitmap page, Bitmap native, Rectangle box, int down) {
        double pageBack = Light(page.GetPixel(box.X, box.Y)), nativeBack = Light(native.GetPixel(box.X, box.Y - down));
        double pageSum = 0, nativeSum = 0, apart = 0;
        for (int y = box.Top; y < box.Bottom; y++) for (int x = box.Left; x < box.Right; x++) {
            double one = Light(page.GetPixel(x, y)) - pageBack, other = Light(native.GetPixel(x, y - down)) - nativeBack;
            pageSum += one; nativeSum += other; apart += Math.Abs(one - other);
        }
        return new[] { pageSum, nativeSum, apart / pageSum };
    }
}
'@

# The page's inspector starts at 44 and ours at 8. Every box is in the page's pixels.
$down = 36
$words = [ordered]@{
    'Lamp, 17 strong' = 1634, 66, 48, 24
    'Transform, 13 strong' = 1566, 146, 64, 18
    'Add component, 13' = 1693, 478, 98, 20
    '-0.42, 13' = 1688, 178, 37, 18
    '1.22, 13' = 1862, 178, 28, 18
    'Position, 12' = 1566, 179, 46, 17
    'Note under Lumens, 12' = 1650, 431, 190, 18
}
foreach ($scale in 1, 1.5) {
    $native = "$PSScriptRoot\build\native-$text-$(100 * $scale).png"
    & "$PSScriptRoot\build\check.exe" --size 1920x1080 --scale $scale --text $text --shot $native
    if ($LASTEXITCODE) { throw 'The picture of the window was not saved.' }
    $left = [System.Drawing.Bitmap]::new("$PSScriptRoot\build\page-$(100 * $scale).png")
    $right = [System.Drawing.Bitmap]::new($native)
    $box = { param($x, $y, $w, $h) [System.Drawing.Rectangle]::new([Math]::Round($x * $scale), [Math]::Round($y * $scale), [Math]::Round($w * $scale), [Math]::Round($h * $scale)) }
    $end = if ($scale -eq 1) { '' } else { '-150' }
    [Pictures]::Pair($left, $right, (& $box 1512 40 408 492), $down * $scale, 1, "$to\inspector-dark$end.png")
    [Pictures]::Pair($left, $right, (& $box 1560 136 176 96), $down * $scale, 6, "$to\text-close$end.png")

    "At $(100 * $scale)%, $text"
    foreach ($name in $words.Keys) {
        $place = $words[$name]
        $page, $ours, $apart = [Pictures]::Weigh($left, $right, (& $box @place), $down * $scale)
        '  {0,-24} weight {1,5:p0} of the page, apart by {2,4:p0}' -f $name, ($ours / $page), $apart
    }
    $left.Dispose(); $right.Dispose()
}
