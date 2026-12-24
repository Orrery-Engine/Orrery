---
name: quality
description: The Quality department, which looks after the tests that start whole programs, the benchmarks, the measured budgets and the read of a whole stage. Read it before writing a pass-mark test, running a benchmark or reading a stage.
---

# Quality

At the end of each stage, somebody has to find out whether Orrery does what the design said that stage would do. That's Quality. It owns the tests that start whole programs (`tests/together` and the test scripts), the benchmarks in `bench`, the measured figures in `docs/budgets.md`, and the read of a whole stage before the director hears it's finished.

Each department tests its own code as it goes, and Quality doesn't repeat that. It tests what no single department can, which is the parts working together.

## Pass marks

The design gives each stage a "done when" line, and those lines are ours to turn into tests. For stage 0 there are four: eight makers editing one scene through one hub with every command applied or reported back, two workspaces that changed different objects merging without a conflict, a replay giving the same hash twice, and the stage's budgets passing. When one fails, the fault is in an earlier job, and it goes back through the chief engineer to the department that owns the code.

Before a stage is called finished, Quality builds from a clean folder and runs everything itself, whatever the reports say.

Anything with several makers at once, or with timing in it, can pass by luck, so we run it ten times in a row before trusting a pass. The eight-maker test is the one to be careful with. It can fail one run in twenty for a reason that's in the test and has nothing to do with the hub, and telling those apart takes patience.

## Budgets

Every performance budget has a benchmark, run on an idle machine. `docs/budgets.md` records the figure, the date, the machine and the commit. A benchmark swings with whatever else the laptop is doing, so look at what's running before believing a slow figure.

The budgets in the design are guesses until the first measurement. When one is missed, we report the figure and where the time went, and the director decides what happens. We leave the budget as it is, and we don't ask a department to rebuild something to chase it before there's an answer.

## The stage read

This is a job like any other. The chief engineer gives it to Quality's head, who reads the whole stage or staffs readers for parts of it.

It's the one time somebody reads everything at once, so it looks for what a job-by-job check can't see: two departments solving the same problem twice, a name that means different things in different folders, a file that picked up a second job across three changes. It also goes through the small findings that heads put off.

The report sorts what it found into three groups. Some findings have to be fixed before the stage closes, and each of those goes back to the department that owns the code. Some can wait, and they're written down for the next stage. The rest are the director's to decide.
