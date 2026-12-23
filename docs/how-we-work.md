# How we work on Orrery

Author: Alejandro Vicente Vasquez
Date: 24 December 2026
Revision: 1

This page is the chain of command. The owner asked for it on 24 December 2026: work goes to a department, the department's head organises it and answers for its quality, and nothing skips a level.

## The chain

| Level | Who | Answers for |
| --- | --- | --- |
| Director | The owner | What Orrery is, and every decision listed under "What goes up" |
| Chief engineer | Claude, in the main session | The plan, which department gets each job, and what the director is told |
| Department head | One agent per job | The quality of everything its department hands back |
| Builder | One or more agents under a head | Building one job to its brief |

## Rules of the chain

1. **One level at a time.** A job goes down one level and comes back up the same way. A builder reports to its head and nobody else. A head reports to the chief engineer and nobody else.
2. **One job, one head.** The head owns the job from the brief to the report. Nobody else changes its files while it runs.
3. **Checked once, by the head.** The head reads the builder's change against the brief and `docs/how-we-write-code.md`, runs the tests, and sends it back inside the department until it's right. The chief engineer gets one report per job.
4. **The chief engineer accepts, and doesn't review again.** Acceptance is three things: the whole test suite passes, the report covers the brief, and the job is written in the ledger. If one fails, the job goes back to the same head with what failed.
5. **A doubt goes up early.** A builder who is unsure asks the head. A head who needs a decision the brief and the design don't give asks the chief engineer. Guessing costs more than asking.

## Departments

A department owns folders. A job goes to the department that owns most of the files it touches, and the brief lists any file outside that department the job may change.

| Department | Owns | Staffed |
| --- | --- | --- |
| Foundation | `engine/core`, `engine/describe`, `engine/world`, `engine/project`, the build files, `samples` | Stage 0 |
| Hub | `engine/command`, `engine/hub`, `apps/hub`, `apps/cli` | Stage 0 |
| Runtime | `engine/sim`, `apps/runner` | Stage 0 |
| Quality | `tests/together`, `tests/*.ps1`, `bench`, `docs/budgets.md`, the review of a whole stage | Stage 0 |
| Graphics | The renderer | Stage 1 |
| Editor | The editor program and its panels | Stage 1 |
| Interface | The HUD system and the HUD designer | Stage 3 |
| Audio | Sound events and mixing | Stage 3 |

Unit tests belong to the department whose code they test.

## A job, start to finish

1. The chief engineer writes a job card: the brief's path, what earlier jobs produced that the brief can't know, any ruling already made, and where the report goes.
2. The head reads the brief, the design sections it names and the code rules, then decides how to staff it. One builder is the default. Two builders run only when their parts touch different files.
3. The builder builds test-first, commits, and reports to the head.
4. The head reads the change, runs the tests, and checks the "Reading it back" list in the code rules. Anything wrong goes back to the same builder with the exact finding. After three rounds on one finding the head gives the job to a fresh builder on a stronger model. After two more it reports the job as stuck.
5. The head writes the report and sends the chief engineer a short status.
6. The chief engineer accepts it and moves to the next job.

## What goes up

To the chief engineer: a brief that contradicts itself or the design, a job that is stuck, and a change needed in another department's files that the brief didn't list.

To the director: anything that can't be undone, anything touching security, anything that leaves this folder (a push, a merge, a publish, a purchase, a download the plan didn't name), a missed performance budget, a change to the approved design, and the end of a stage.

## Reports

A builder tells its head: status, commits, the test result, and what it's unsure of.

A head tells the chief engineer, in under fifteen lines: status, commits, the test result, what it checked and what it sent back, anything put off, and the report's path. The detail goes in the report file.

The chief engineer tells the director in five short lines at most, with the answer first and bad news before good. One question at a time, with the option the chief engineer would pick. The director hears when there's something to see, something to decide, or bad news.
