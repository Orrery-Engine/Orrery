# Working on the CI

[CONTRIBUTING.md](../CONTRIBUTING.md) says what a pull request has to pass. This page is for changing what checks it.

## How it's laid out

`.github/workflows/ci.yml` is what runs on a pull request. It calls one workflow for each suite, `ci-rules.yml`, `ci-lint.yml` and `ci-build.yml`, and ends in a job called `gate`. The rule on `main` asks for `gate` and nothing else, so suites can come and go without anybody touching that rule.

The scripts the jobs run are in `.github/scripts`, and `tests/rules.ps1` breaks each rule on purpose to see it turned away. `labels.yml` puts department labels on pull requests and has no say in a merge.

Two of them can be run from the repository root:

```
.github/scripts/rules.ps1 .
tests/rules.ps1
```

## Adding a suite

Write it as `.github/workflows/ci-<name>.yml` with `on: workflow_call`. In `ci.yml`, give it a job of two lines, its name and `uses:`, and add the name to `needs` on `gate`. A suite left out of `needs` can fail without stopping a merge.

`gate` names any job that failed or was cancelled, and reads a skipped one as fine. The build is the one job it asks more of, since it passes a skipped build only when `rules` said none was needed. If your suite has an `if`, think about what a wrong condition would let through.

A called workflow gets no more permission than the job calling it grants. If a suite's own files can change what gets built, add it to the pattern in `builds.ps1` beside `ci-build.yml`.

## Things you will meet

A new folder in the engine needs its name in `$order` in `.github/scripts/rules.ps1`, where it belongs in the order. It can include the folders before it, and the ones after can include it. It also needs a line in `.github/labeler.yml` to get a department.

A change in a new folder at the top of the repo gets built, unless it's only Markdown. That stays so until somebody lists the folder in `.github/scripts/builds.ps1` among the things that can't change the build.

A new version of an action arrives as a pull request from Dependabot, once a month and at least a week after the release. It doesn't have to name an issue. If it changes `ci-build.yml`, it costs a Windows build.

A new runner image is the `runs-on` line in `ci-build.yml`, and the cache key a few lines below it. The compiler may change with the image. CMake prints its version in the log of the `tools/dev.ps1 test` step, and the job summary has it too. The Linux jobs name `ubuntu-24.04` in `ci.yml`, `ci-rules.yml`, `ci-lint.yml` and `labels.yml`, and that image will be retired too. Dependabot doesn't change either image.

Nothing runs on a schedule yet. When a suite does, have it open an issue when it fails, because nobody watches a red run. It'll need `issues: write` for that.

A test that fails some of the time gets an issue of its own, and CI never retries it.
