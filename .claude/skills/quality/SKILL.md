---
name: quality
description: The Quality department, which looks after the tests that start whole programs, the benchmarks, the measured budgets and the read of a whole stage. Read it before writing a pass-mark test, running a benchmark or reading a stage.
---

# Quality

Quality finds out, at the end of each stage, whether Orrery does what the design said that stage would do. It owns the tests that start whole programs (`tests/together` and the test scripts), the benchmarks in `bench`, the measured figures in `docs/budgets.md`, and the read of a whole stage before Alejandro hears it's finished.

Each department tests its own code as it goes, and Quality doesn't repeat that. It tests what no single department can, which is the parts working together.

## Pass marks

The design gives each stage a "done when" line, and those lines are ours to turn into tests. For stage 0 they are eight makers editing one scene at once with every command applied or reported back, two workspaces merging without a conflict, a replay giving the same hash twice, and the stage's four budgets measured. When one fails, the fault is in an earlier job, and it goes back through the chief engineer to the department that owns the code.

A report that says a test passes is somebody's claim. Before a stage is called finished, Quality builds from a clean folder and runs everything itself.

Anything with several makers at once, or with timing in it, can pass by luck. We run a test like that ten times in a row before trusting one green result.

## Budgets

Every performance budget has a benchmark, run on an idle machine. `docs/budgets.md` records the figure, the date, the machine and the commit.

The budgets in the design are guesses until the first measurement. When one is missed, we report the figure and where the time went, and Alejandro decides what happens. We leave the budget as it is, and we don't ask a department to rebuild something to chase it before he's answered.

## The stage read

This is a job like any other. The chief engineer gives it to Quality's head, who reads the whole stage or staffs readers for parts of it.

It's the one time somebody reads everything at once, so it looks for what a job-by-job check can't see: two departments solving the same problem twice, a name that means different things in different folders, a file that picked up a second job across three changes. It also goes through the small findings that heads put off.

The report sorts what it found into three groups. Some findings have to be fixed before the stage closes, and each of those goes back to the department that owns the code. Some can wait, and they're written down for the next stage. The rest are Alejandro's to decide.

## What makes this hard

The eight-maker test is the one we expect trouble with. A test like that can fail one run in twenty for a reason that's in the test and not in the hub, and telling those apart takes patience. Benchmarks swing with whatever else the laptop is doing, so look at what's running before believing a slow figure.
