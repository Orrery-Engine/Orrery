# Working on the CI

[CONTRIBUTING.md](../CONTRIBUTING.md) says what a pull request has to pass. This page is for changing what checks it.

## How it's laid out

`.github/workflows/ci.yml` is what runs on a pull request. It calls one workflow for each suite, `ci-rules.yml`, `ci-lint.yml` and `ci-build.yml`, and ends in a job called `gate`. The rule on `main` asks for `gate` and nothing else, so suites can come and go without anybody touching that rule.

The scripts the jobs run are in `.github/scripts`, and `tests/rules.ps1` breaks each rule on purpose to see it turned away. `labels.yml` puts department labels on pull requests and has no say in a merge.

## Adding a suite

Write it as `.github/workflows/ci-<name>.yml` with `on: workflow_call`. In `ci.yml`, give it a job of two lines, its name and `uses:`, and add the name to `needs` on `gate`. A suite left out of `needs` can fail without stopping a merge.

`gate` passes a job only when it succeeded, so a skipped one fails it too. The one exception is a build that `rules` said wasn't needed. A suite with an `if` has to be let through by name in `gate`, so think about what a wrong condition would let through.

A called workflow gets no more permission than the job calling it grants. If a suite's own files can change what gets built, add it to the pattern in `builds.ps1` beside `ci-build.yml`.

## Things you'll meet

A new folder in the engine needs a line in `$allowed` in `.github/scripts/rules.ps1`, naming the folders it may include. Any folder that's going to include it needs its name added to that folder's line. It also needs a line in `.github/labeler.yml` to get a department, and a case in `tests/rules.ps1` that sees an include refused.

A change in a new folder at the top of the repo gets built, unless it's only Markdown. That stays so until somebody lists the folder in `.github/scripts/builds.ps1` among the things that can't change the build.

A new version of an action arrives as a pull request from Dependabot, once a month and at least a week after the release. It doesn't have to name an issue. If it changes `ci-build.yml`, it costs a Windows build.

A new runner image is the `runs-on` line in `ci-build.yml`, and the cache key a few lines below it. The compiler may change with the image. CMake prints its version in the log of the `tools/dev.ps1 test` step, and the job summary has it too. The Linux jobs name `ubuntu-24.04` in `ci.yml`, `ci-rules.yml`, `ci-lint.yml` and `labels.yml`, and that image will be retired too. Dependabot doesn't change either image.

Nothing runs on a schedule yet. When a suite does, have it open an issue when it fails, because nobody watches a red run. It'll need `issues: write` for that.

A test that fails some of the time gets an issue of its own. CI never retries one.
