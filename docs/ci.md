# Working on the CI

[CONTRIBUTING.md](../CONTRIBUTING.md) says what a pull request has to pass. This page is for changing what checks it.

## How it's laid out

`.github/workflows/ci.yml` is what runs on a pull request. It calls one workflow for each suite, `ci-rules.yml`, `ci-lint.yml` and `ci-build.yml`, and ends in a job called `gate`. The rule on `main` asks for `gate` and nothing else, so suites can come and go without anybody touching that rule.

The scripts the jobs run are in `.github/scripts`, and `tests/rules.ps1` breaks each rule on purpose to see it turned away. `labels.yml` puts department labels on pull requests and has no say in a merge.

## What's kept between runs

The build folder isn't kept. The engine and the tests are compiled from nothing on every run, because a kept build folder could pass on old code.

Two things about the libraries are kept, by `.github/actions/libraries`. One is their sources. The other is what sccache compiled from them. It takes a file from there only when the preprocessed source, the flags and the compiler are the same as when it was saved, so a changed library or a changed flag is compiled again. If the cache is missing, or sccache can't be fetched, the run says so and compiles everything.

A pull request can read what it saved itself and what `main` saved. `libraries.yml` does the saving on `main`, when a merge changes a CMake file. After a new compiler arrives with the runner image, the compiled files don't match any more, and builds are slower until `main` saves again. The latest `libraries` run can be run again by hand for that. The last step of a build prints how many files came from the cache.

## Adding a suite

Write it as `.github/workflows/ci-<name>.yml` with `on: workflow_call`. In `ci.yml`, give it a job of two lines, its name and `uses:`, and add the name to `needs` on `gate`. A suite left out of `needs` can fail without stopping a merge.

`gate` passes a job only when it succeeded, so a skipped one fails it too. The one exception is a build that `rules` said wasn't needed. A suite with an `if` has to be let through by name in `gate`, so think about what a wrong condition would let through.

A called workflow gets no more permission than the job calling it grants. If a suite's own files can change what gets built, add it to the pattern in `builds.ps1` beside `ci-build.yml`.

## What CI can draw

CI's machine has no graphics card. `ci-build.yml` sets `ORRERY_SOFTWARE=1`, so the tests that draw run on Windows' software renderer, and `ORRERY_GRAPHICS_DEBUG=1`, which turns on Direct3D's debug layer.

On 25 December 2026 (run 51739896985, Windows 10.0.26100.34034) a renderer opened there, opened and closed twenty times, and gave blank captures that matched byte for byte, up to 8192 by 16 and 16 by 8192. With both settings, 12 graphics tests ran, 1 was skipped and none failed, the same counts as the laptop. The debug layer was on, but nobody has made a mistake on purpose there to see that its message is heard and fails a test.

Every picture so far was blank. No shape, light or shadow has been drawn there, and no ray has been traced. The software renderer says it traces rays, and that's only its own word until job 21 traces one.

It costs little so far. The graphics tests took about 0.1 seconds without the debug layer and 0.8 with it. The whole build job took 15:36 with the software renderer alone, against 14:38, 15:20 and 16:23 in three runs without it, so the difference is lost in how much a build varies. That run didn't have the debug layer on for the main test step, so the build's time with both settings hasn't been measured.

A run that checks no picture fails, and the job summary says so. That's any run where `gpuTests.exe` doesn't print `gpu() says yes`. Look first for `ORRERY_SOFTWARE=1` on the test step in `ci-build.yml`. If it's still there, the runner's image may have changed.

One test is now run nowhere. "with no GPU that traces rays, opening says so" is skipped on the laptop and on CI alike. That's still open, and Graphics is being asked for a way to run it that needs no machine without a card.

## Things you'll meet

A new folder in the engine needs a line in `$allowed` in `.github/scripts/rules.ps1`, naming the folders it may include. Any folder that's going to include it needs its name added to that folder's line. It also needs a line in `.github/labeler.yml` to get a department, and a case in `tests/rules.ps1` that sees an include refused.

A change in a new folder at the top of the repo gets built, unless it's only Markdown. That stays so until somebody lists the folder in `.github/scripts/builds.ps1` among the things that can't change the build.

A new version of an action arrives as a pull request from Dependabot, once a month and at least a week after the release. It doesn't have to name an issue. If it changes `ci-build.yml`, it costs a Windows build.

A new runner image is the `runs-on` line in `ci-build.yml` and in `libraries.yml`, and the first cache key in `.github/actions/libraries/action.yml`. The compiler may change with the image. CMake prints its version in the log of the `tools/dev.ps1 test` step, and the job summary has it too. The Linux jobs name `ubuntu-24.04` in `ci.yml`, `ci-rules.yml`, `ci-lint.yml` and `labels.yml`, and that image will be retired too. Dependabot doesn't change either image.

Nothing runs on a schedule yet. When a suite does, have it open an issue when it fails, because nobody watches a red run. It'll need `issues: write` for that.

A test that fails some of the time gets an issue of its own. CI never retries one.
