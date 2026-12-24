# Puts the page and the native window side by side, page on the left, and measures how far apart they are.
#   prototypes/imgui-check/compare.ps1 [-text shaped]
# Run build.ps1 first, and page.js through Playwright, which leaves its pictures of the page in build.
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

    public static void Pair(Bitmap page, Bitmap native, Rectangle box, int larger, string path) {
        const int gap = 16;
        using var pair = new Bitmap(box.Width * larger * 2 + gap, box.Height * larger);
        using var to = Graphics.FromImage(pair);
        to.Clear(Color.White);
        // Whole pixels, so no viewer or filter smooths what is being judged.
        to.InterpolationMode = InterpolationMode.NearestNeighbor;
        to.PixelOffsetMode = PixelOffsetMode.Half;
        Copy(to, page, box, 0, larger);
        Copy(to, native, box, box.Width * larger + gap, larger);
        pair.Save(path);
    }

    // A row of small pieces, each out of its own picture, all enlarged alike.
    public static void Row(Bitmap sheet, Bitmap[] from, Rectangle[] boxes, int left, int top, int larger) {
        using var to = Graphics.FromImage(sheet);
        to.InterpolationMode = InterpolationMode.NearestNeighbor;
        to.PixelOffsetMode = PixelOffsetMode.Half;
        to.TranslateTransform(0, top);
        for (int index = 0; index < boxes.Length; index++) Copy(to, from[index], boxes[index], left + index * boxes[index].Width * larger, larger);
    }

    public static string Mean(Bitmap from, Rectangle box) {
        double red = 0, green = 0, blue = 0, count = box.Width * box.Height;
        for (int y = box.Top; y < box.Bottom; y++) for (int x = box.Left; x < box.Right; x++) {
            var colour = from.GetPixel(x, y);
            red += colour.R; green += colour.G; blue += colour.B;
        }
        return $"{red / count,5:0.0} {green / count,5:0.0} {blue / count,5:0.0}";
    }

    static double Light(Color colour) { return 0.2126 * colour.R + 0.7152 * colour.G + 0.0722 * colour.B; }

    // How much light the words add to what's behind them on each side, or take from it, and the average distance between the two pictures.
    public static double[] Weigh(Bitmap page, Bitmap native, Rectangle box) {
        double pageBack = Light(page.GetPixel(box.X, box.Y)), nativeBack = Light(native.GetPixel(box.X, box.Y));
        double pageSum = 0, nativeSum = 0, apart = 0;
        for (int y = box.Top; y < box.Bottom; y++) for (int x = box.Left; x < box.Right; x++) {
            double one = Light(page.GetPixel(x, y)) - pageBack, other = Light(native.GetPixel(x, y)) - nativeBack;
            pageSum += one; nativeSum += other; apart += Math.Abs(one - other);
        }
        return new[] { pageSum, nativeSum, apart / Math.Abs(pageSum) };
    }
}
'@

# Every box is in the page's pixels.
$words = [ordered]@{
    'Lamp, 17 strong' = 1634, 66, 48, 24
    'Transform, 13 strong' = 1566, 146, 64, 18
    'Add component, 13' = 1693, 478, 98, 20
    '-0.42, 13' = 1688, 178, 37, 18
    '1.22, 13' = 1862, 178, 28, 18
    'Position, 12' = 1566, 179, 46, 17
    'Note under Lumens, 12' = 1650, 431, 190, 18
}
# Places on the glass with nothing written on them.
$bare = [ordered]@{ 'top left' = 760, 140, 60, 24; 'top right' = 1140, 140, 60, 24; 'middle' = 960, 400, 60, 24; 'left foot' = 780, 600, 60, 24; 'right foot' = 1150, 600, 60, 24 }

function Box($place, $scale) { [System.Drawing.Rectangle]::new([Math]::Round($place[0] * $scale), [Math]::Round($place[1] * $scale), [Math]::Round($place[2] * $scale), [Math]::Round($place[3] * $scale)) }

$page = @{}; $native = @{}
foreach ($scale in 1, 1.5) { foreach ($look in 'dark', 'light') { foreach ($what in 'inspector', 'palette') {
    $name = "$what-$look-$(100 * $scale)"
    $flags = @(if ($look -eq 'light') { '--light' }) + @(if ($what -eq 'palette') { '--open' })
    & "$PSScriptRoot\build\check.exe" --size 1920x1080 --scale $scale --text $text @flags --shot "$PSScriptRoot\build\native-$text-$name.png"
    if ($LASTEXITCODE) { throw 'The picture of the window was not saved.' }
    $page[$name] = [System.Drawing.Bitmap]::new("$PSScriptRoot\build\page-$name.png")
    $native[$name] = [System.Drawing.Bitmap]::new("$PSScriptRoot\build\native-$text-$name.png")
    $end = if ($scale -eq 1) { '' } else { '-150' }

    if ($what -eq 'inspector') {
        [Pictures]::Pair($page[$name], $native[$name], (Box (1512, 40, 408, 492) $scale), 1, "$to\inspector-$look$end.png")
        $kind = if ($look -eq 'light') { '-light' } else { '' }
        [Pictures]::Pair($page[$name], $native[$name], (Box (1560, 136, 176, 96) $scale), 6, "$to\text-close$kind$end.png")
        "$name, $text"
        foreach ($each in $words.Keys) {
            $theirs, $ours, $apart = [Pictures]::Weigh($page[$name], $native[$name], (Box $words[$each] $scale))
            '  {0,-24} weight {1,5:p0} of the page, apart by {2,4:p0}' -f $each, ($ours / $theirs), $apart
        }
    } else {
        if ("$look$end" -ne 'light-150') { [Pictures]::Pair($page[$name], $native[$name], (Box (564, 84, 800, 640) $scale), 1, "$to\palette-$look$end.png") }
        "$name, the glass's red, green and blue, the page's first"
        foreach ($each in $bare.Keys) {
            $box = Box $bare[$each] $scale
            '  {0,-24} {1}    {2}' -f $each, [Pictures]::Mean($page[$name], $box), [Pictures]::Mean($native[$name], $box)
        }
    }
} } }

# Copy, the fold, the axes' link and plus from the inspector, then search, play and Player's folder from the command box.
$icons = @('inspector', 1870, 76, 24, 24), @('inspector', 1876, 143, 24, 24), @('inspector', 1622, 247, 24, 24), @('inspector', 1670, 476, 24, 24), @('palette', 640, 140, 24, 24), @('palette', 644, 357, 24, 24), @('palette', 644, 437, 24, 24)
$sheet = [System.Drawing.Bitmap]::new(2 * 7 * 144 + 16, 2 * 144 + 16)
# At 150% there are more pixels to an icon and each is enlarged less, so both rows come out the same size.
foreach ($row in @(1, 6, 0), @(1.5, 4, 160)) {
    $scale, $larger, $top = $row
    $boxes = $icons | ForEach-Object { Box $_[1..4] $scale }
    [Pictures]::Row($sheet, ($icons | ForEach-Object { $page["$($_[0])-dark-$(100 * $scale)"] }), $boxes, 0, $top, $larger)
    [Pictures]::Row($sheet, ($icons | ForEach-Object { $native["$($_[0])-dark-$(100 * $scale)"] }), $boxes, 7 * 144 + 16, $top, $larger)
}
$sheet.Save("$to\icons-close.png"); $sheet.Dispose()
foreach ($each in @($page.Values) + @($native.Values)) { $each.Dispose() }
