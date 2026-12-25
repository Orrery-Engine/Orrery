# Orrery

Orrery is a C++20 game engine. Read the design in `docs/2026-12-24-engine-vision-and-design.md` and the code rules in `.claude/skills/how-we-write-code/SKILL.md` before changing anything.

## Build and test

Run these from the repository root in a plain PowerShell. Each enters the Visual Studio developer shell itself.

```powershell
tools/dev.ps1 build
tools/dev.ps1 test [name]
tools/dev.ps1 bench [name]
```

`test` with no name runs every test. `test <name>` runs `tests/<name>.ps1` when there is one, and otherwise the tests in `<name>.cpp`. `test engine/hub` or `test editor` runs what a change in that folder reaches.

On your own machine, run the tests for what you changed, by name. Several makers share one laptop, and every full run takes the processor from the others. Once the pull request is marked ready, CI builds from nothing and runs the tests for the parts the change touches, or every test when it can't tell. If a merge skipped any tests, CI runs them all afterwards, and a failure there goes back to the job that made the change.

A task is finished only when CI's `gate` is green. A job that changes what a graphics card draws is also run in full on the laptop before it merges, since CI's machines have no graphics card.

## Global Constraints

- C++20. No C++23 library features. Warnings are errors (`/W4 /WX`).
- Windows 11 first. Every Windows API call lives in `engine/core/windows.cpp` behind `engine/core/platform.h`. No other file includes `<windows.h>`.
- Dependencies come through CMake `FetchContent`, each pinned to a release tag and its commit hash. All must be MIT, BSD, zlib, Apache-2.0 or public domain.
- Before using any library call, look it up with Context7. Don't write library calls from memory.
- The hub listens on `127.0.0.1` only, and every request needs the bearer token from `.orrery/hub.json`.
- Spec rule 1, file format: one file per object, UTF-8, LF line endings, two-space indent, keys sorted bytewise at every level, one property per line, defaults omitted, a collection inside a file is a map keyed by ID and never a list.
- Spec rule 2: the hub, the CLI without a hub, and the file watcher all change the world through `Commands::apply` and nothing else.
- Spec rule 8: a read command changes no file and no state. Every failure is an `Error` with a `code` from this list: `notFound`, `unknown`, `mismatch`, `range`, `stale`, `cycle`, `taken`, `invalid`, `conflict`, `busy`.
- Spec rule 10 budgets for this stage: hub memory 200 MB of RAM, command round trip 1 ms median and 16.6 ms at the 99th percentile, headless runner start 300 ms to first tick, C++ rebuild after a one-file change 5 seconds. These are guesses until Task 16 measures them. If a first measurement misses, stop and report the numbers to the owner. Don't change a budget and don't restructure to chase one.
- The code follows `.claude/skills/how-we-write-code/SKILL.md`. Read it before the first task. Its main points: one-word names where one reads clearly and whole words always, PascalCase for classes and structs and camelCase with no underscores for everything else, a function or class only when it has earned its place, one topic per file, comments for why. JSON keys follow the same naming.
- Includes point one way: `core`, `describe`, `world`, `project`, `command`, `hub`. `sim` uses `world` and `command`.
- Every task's review reads the change against the "Reading it back" list in that page, and sends back a class that only passes calls along, an interface or template with one user, an option nobody asked for, or a file doing two jobs.
- Tests are named after what happens, for example `"setting a light's colour writes one line in its file"`.
- Positions and all simulation maths use `double`.
- Commit after each task with a plain-sentence message of 72 characters or fewer, with no full stop at the end and no prefix such as `fix:`. A commit names no AI tool as its co-author.
