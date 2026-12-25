# Runs the tests that need a graphics card, which have a program of their own, and passes on whatever
# doctest options it's given. tools/dev.ps1 test gpu runs it, after a build.

# Without it a program that isn't there leaves no exit code, and ctest, which runs this script by itself, counts a pass.
$ErrorActionPreference = 'Stop'

$program = "$PSScriptRoot\..\build\dev\gpuTests.exe"

# The tests that draw are skipped when no card opens, and doctest counts that as a pass. Windows goes on listing a card
# whose driver has failed, so the two together tell a broken card from a machine that has none. Only a real card is on
# the PCI bus. The displays that remote desktops and virtual machines add aren't.
$listed = & $program '--test-case=every GPU here is listed with whether it traces rays'
if (-not ($listed -match 'gpu\(\) says yes')) {
    $cards = @(Get-CimInstance Win32_VideoController | Where-Object PNPDeviceID -Like 'PCI\*')
    if ($cards) {
        $listed
        "This machine has $($cards.Name -join ' and '), and the renderer opened no card, so no picture would be checked."
        'Restart, or install its driver again. If the card is too old to trace rays, set ORRERY_SOFTWARE=1, and the'
        "tests draw with Windows' software renderer."
        exit 1
    }
}

& $program @args
exit $LASTEXITCODE
