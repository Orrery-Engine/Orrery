# Runs the tests that need a graphics card, which have a program of their own.
# tools/dev.ps1 test gpu runs it, after a build.

& "$PSScriptRoot\..\build\dev\gpuTests.exe"
exit $LASTEXITCODE
