# Runs the tests that need a graphics card, which have a program of their own, and passes on whatever
# doctest options it's given. tools/dev.ps1 test gpu runs it, after a build.

# Without it a program that isn't there leaves no exit code, and ctest, which runs this script by itself, counts a pass.
$ErrorActionPreference = 'Stop'

$program = "$PSScriptRoot\..\build\dev\gpuTests.exe"

# The tests that draw are skipped when no card opens, and doctest counts that as a pass. That's right with no card, or
# with one too old to trace rays, which the program lists by name. A card whose driver has failed is one that Windows
# still lists and the program doesn't. Only a real card is on the PCI bus. The displays that remote desktops and virtual
# machines add aren't.
$listed = (& $program '--test-case=every GPU here is listed with whether it traces rays') -join "`n"
if (-not $listed.Contains('gpu() says yes')) {
    $lost = @(Get-CimInstance Win32_VideoController |
            Where-Object { $_.PNPDeviceID -like 'PCI\*' -and $listed -notmatch "$([regex]::Escape($_.Name)), \d+ MB" })
    if ($lost) {
        $listed
        "This machine has $($lost.Name -join ' and '), which Direct3D can't open, so no picture would be checked."
        'Restart, or install the driver again.'
        exit 1
    }
}

& $program @args
exit $LASTEXITCODE
