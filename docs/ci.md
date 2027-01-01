# Working on the CI

[CONTRIBUTING.md](../CONTRIBUTING.md) says what a pull request has to pass. This page is for changing what checks it.

## How it's laid out

`.github/workflows/ci.yml` is what runs on a pull request. It calls one workflow for each suite, `ci-rules.yml`, `ci-lint.yml` and `ci-build.yml`, and ends in a job called `gate`. The rule on `main` asks for `gate` and nothing else, so suites can come and go without anybody touching that rule. `main.yml` is what runs on a push to `main`, and has no say in a merge.

The scripts the jobs run are in `.github/scripts`, and `tests/rules.ps1` breaks each rule on purpose to see it turned away. `labels.yml` puts department labels on pull requests and has no say in a merge.

## What a run builds and tests

A ready pull request builds and tests only what its changed files can reach. `run.ps1` lists the files, `reach.ps1` decides, and the answer is left in `build/dev/reach.json` for the summary.

A file under `engine` or `editor` runs the tests labelled with its library and builds that library's `Reach` target. Ninja says which library a folder is compiled into, so one inside another, such as `editor/ui`, counts as its own once CMake makes it one. A folder that compiles nothing goes with the nearest one above it that does, unless there's code in a folder below it. Nobody can say whose its headers are then, and everything runs. The labels and targets are made in `tests/CMakeLists.txt` from what each program links, and no other list of them exists. A `.cpp` under `tests` runs the one program ninja says it's compiled into. A file that `builds.ps1` says can't change the build is passed over. Any other path runs everything, CMake files in an engine folder included, and so does anything the script can't read.

The summary opens with what the run covers and skips, and `gate` prints the same line as a notice. It fails a run where a test that was meant to run isn't in ctest's log.

The tests run side by side, as many at once as the machine has processors, there and in `tools/dev.ps1`. `gpu` runs with nothing beside it, as the software renderer takes every processor. A new test can find any other running next to it, so it keeps its files in a folder with its process number in the name and takes whatever port is free. One that can't share the machine gets `RUN_SERIAL` in `tests/CMakeLists.txt`, with the reason.

## What runs on `main`

A merge gets a full run on `main` when its pull request's own run skipped some tests. Anything that run skipped wrongly then shows with the merge that caused it. To stop that or make it nightly, change `main.yml` alone.

When the pull request ran every test, or changed nothing that can change the build, `main` runs nothing more. That leans on the rule on `main` that a branch has to be up to date before it merges. What lands is then file for file what the pull request's run built, and running it again would tell us nothing. **Don't turn that rule off without knowing this.** `main.yml` compares the merge with the branch's last commit, so a branch that was behind would get a full run, and most merges would soon be paying for one.

`gate` titles its notice "Ran every test" or "Skipped some tests", and `main.yml` reads that title from the branch's last commit. `owed.ps1` decides. When the title is missing, GitHub doesn't answer or the script fails, everything runs. The titles are written in `ci.yml` and read in `owed.ps1`, and `tests/rules.ps1` fails when they don't match.

When that full run doesn't pass, `main.yml` opens an issue called "main is red", naming the merge and linking the run. If one is already open it adds a comment there. `red.ps1` writes the text and can be run by hand to see it. Close the issue once a full run on `main` has passed, or the next failure is added to the old one. To turn this off, delete the job called `tell` in `main.yml`. It's the only job in CI with `issues: write`.

## What's kept between runs

Only the outside libraries are kept, as sources and compiled. Our own code is compiled from nothing on every run, because a kept build of it could pass on old code. The compiled libraries sit in a folder named after everything that goes into them, so a change to any of it compiles them again.

A pull request can read what it saved itself and what `main` saved. `libraries.yml` does the saving on `main`, when a merge changes one of the files the cache's key is made from. A pull request that changes one itself fetches and compiles everything once and then finds its own. GitHub drops a cache nobody has read for seven days, and the oldest ones once they pass 10 GB together. If builds start fetching or compiling libraries with none of those files changed, run the latest `libraries` run again by hand.

## Adding a suite

Write it as `.github/workflows/ci-<name>.yml` with `on: workflow_call`. In `ci.yml`, give it a job of two lines, its name and `uses:`, and add the name to `needs` on `gate`. A suite left out of `needs` can fail without stopping a merge.

`gate` passes a job only when it succeeded, so a skipped one fails it too. The one exception is a build that `rules` said wasn't needed. A suite with an `if` has to be let through by name in `gate`, so think about what a wrong condition would let through.

A called workflow gets no more permission than the job calling it grants. If a suite's own files can change what gets built, add it to the pattern in `builds.ps1` beside `ci-build.yml`.

## What CI can draw

CI's machine has no graphics card. `ci-build.yml` sets `ORRERY_SOFTWARE=1`, so the tests that draw run on Windows' software renderer, and `ORRERY_GRAPHICS_DEBUG=1`, which turns on Direct3D's debug layer.

On 25 December 2026 (run 51739896985, Windows 10.0.26100.34034) a renderer opened there, opened and closed twenty times, and gave blank captures that matched byte for byte, up to 8192 by 16 and 16 by 8192. With both settings, 12 graphics tests ran, 1 was skipped and none failed, the same counts as the laptop. The debug layer was on, but nobody has made a mistake on purpose there to see that its message is heard and fails a test.

Every picture so far was blank. No shape, light or shadow has been drawn there, and no ray has been traced. The software renderer says it traces rays, and that's only its own word until job 21 traces one.

It costs little so far. The graphics tests took about 0.1 seconds without the debug layer and 0.8 with it. The whole build job took 15:36 with the software renderer alone, against 14:38, 15:20 and 16:23 in three runs without it, so the difference is lost in how much a build varies. With both settings on, it has taken 11:52 and 14:29.

A run that was meant to check pictures and checked none fails, and the job summary says so. That's one where `gpuTests.exe` doesn't print `gpu() says yes`. Look first for `ORRERY_SOFTWARE=1` on the test step in `ci-build.yml`. If it's still there, the runner's image may have changed.

On a laptop the same thing is caught by `tests/gpu.ps1`. When no card opens, it asks Windows for the cards on the PCI bus, where one stays listed after its driver has failed, and fails if Direct3D doesn't list one of them. A card too old to trace rays is listed by both, so there the tests that draw are skipped, as they are with no card at all. If a laptop has two cards and only one opens, the tests draw on that one and pass.

One test is now run nowhere. "with no GPU that traces rays, opening says so" is skipped on the laptop and on CI alike. That's still open, and Graphics is being asked for a way to run it that needs no machine without a card.

## Things you'll meet

A new folder in the engine needs a line in `$allowed` in `.github/scripts/rules.ps1`, naming the folders it may include. Any folder that's going to include it needs its name added to that folder's line. It also needs a line in `.github/labeler.yml` to get a department, and a case in `tests/rules.ps1` that sees an include refused. In `CMakeLists.txt` it needs an `addLibrary` line with the same folders linked, or the build refuses their headers.

The job summary counts the cases of every test ctest runs whose name ends in `Tests`, and of `gpu`. A new test program named that way needs no line in `summary.ps1`, and none in `reach.ps1`.

A change in a new folder at the top of the repo gets built, unless it's only Markdown. That stays so until somebody lists the folder in `.github/scripts/builds.ps1` among the things that can't change the build. A CMake file outside `prototypes` can't name anything on that list, and `tests/rules.ps1` fails if one does. It follows paths from the top of the repo or the file's own folder, and not one held in another variable.

A library's settings live in `cmake/deps.cmake`. One given with `-D` doesn't reach the libraries, and CMake warns that the variable wasn't used. `TRACY_ENABLE` is the one that does reach them. A library's source edited by hand in `build/shared` isn't compiled again either, until you delete the `compiled-` folder beside it.

A new version of an action arrives as a pull request from Dependabot, once a month and at least a week after the release. It doesn't have to name an issue. If it changes `ci-build.yml`, it costs a Windows build.

A new runner image is the `runs-on` line and the cache key below it, in both `ci-build.yml` and `libraries.yml`. The compiler may change with the image. CMake prints its version in the log of the `run.ps1` step, and the job summary has it too. The Linux jobs name `ubuntu-24.04` in `ci.yml`, `ci-rules.yml`, `ci-lint.yml` and `labels.yml`, and that image will be retired too. Dependabot doesn't change either image.

Nothing runs on a schedule yet. When a suite does, have it open an issue when it fails, because nobody watches a red run. It'll need `issues: write` for that.

A test that fails some of the time gets an issue of its own. CI never retries one.
