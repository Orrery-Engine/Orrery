# Runs the tests that need a graphics card, which have a program of their own.
# tools/dev.ps1 test gpu runs it, after a build.

# Without it a program that isn't there leaves no exit code, and ctest, which runs this script by itself, counts a pass.
$ErrorActionPreference = 'Stop'

& "$PSScriptRoot\..\build\dev\gpuTests.exe"
exit $LASTEXITCODE
