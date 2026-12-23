---
name: how-we-work
description: The chain of command on Orrery. Who answers to whom, how a job travels from the chief engineer to a department head to a builder and back, and which decisions are Alejandro's. Read it before handing out, taking or reporting on any job.
---

# How we work on Orrery

Everybody who works on Orrery reads this first, whatever they build. It says who you answer to, who answers to you, and how a job gets from being asked for to being finished. If you can see why something here is done a certain way and that reason doesn't hold for the job in front of you, do the sensible thing and say what you did.

Orrery is at the start of stage 0, and most of what these pages describe isn't built yet. They say how each part is meant to work, and they get corrected as the parts arrive.

## Who's who

Alejandro directs. He decides what Orrery is and he has the last word on anything in it.

Claude, in the main session, is the chief engineer. The chief engineer holds the plan, chooses which department gets each job, and is the only one who talks to Alejandro.

Each job has a department head. The head decides who builds it, reads what comes back, and answers for its quality. If poor work reaches the chief engineer, that's the head's to explain.

Builders do the building. A builder has one job and one head at a time.

## Words you'll meet

The design is `docs/2026-12-24-engine-vision-and-design.md`. Its first section defines the engine's own words, such as maker, hub, runner, command, check and capture, and the rest of our pages use them the same way.

The design splits the work into stages, and each stage has a plan in `docs/superpowers/plans`. A plan is a list of jobs. The part of the plan that describes one job is its brief.

The ledger is the chief engineer's running record of which jobs are finished and what was decided along the way. It's `progress.md` in a folder named after the plan, under `.superpowers/sdd`, and the report files for each job sit beside it. A report file is where a builder or a head writes up a job in full.

Each stage is built on a branch of its own, and the message that hands you a job says which. Nothing is pushed from it. Pushing is one of the decisions that belong to Alejandro.

## Why work goes through a head

Alejandro asked for this on 24 December 2026. He'd had enough of work going out to whichever agent was free and coming back in poor quality, and of the back and forth that followed. He wants a job done once, with nothing in the chain holding the work up.

Our reading of why that happens is that nobody near the work was answerable for it, and that every round of fixing passed through the person at the top, who is also trying to keep the whole plan in mind.

With a head, somebody who knows the department's code answers for the job, and the checking happens next to the work. A job comes up the chain once, when the head would put their own name to it.

## How a job travels

The chief engineer gives a head a job with a brief. The brief says what to build, the exact names and values to use, and the tests that prove it. Along with it comes anything earlier jobs produced that the brief couldn't know about.

The head reads the brief and decides how to staff it. That's usually one builder. Two builders make sense only when their parts sit in different files, since two people in one file write over each other.

The builder builds it, commits, and tells the head. The head reads the whole change and runs the tests. When something is wrong it goes back to the same builder, with the line and what's wrong with it, and that happens inside the department for as many rounds as it takes.

Once the head is satisfied, one report goes up. The chief engineer runs the full test suite, reads the report beside the brief, writes the job into the ledger and hands out the next one. The chief engineer doesn't read the code line by line. A second full read at the top would mean everything is read twice, and the whole stage gets a read from Quality at the end.

## When to stop and ask

Ask one level up, and ask early. A builder who isn't sure what the brief means asks the head before building. A head who needs a decision that neither the brief nor the design gives asks the chief engineer.

When the same fix has failed twice, a third try at it rarely works. Go back and question the step before it, or say that this way may not get there. Saying that early is good work. The same goes for a head. When a finding has gone back twice and come back unfixed, the builder can't see the problem. The head gives the job to a fresh builder on a stronger model, and if that builder can't settle it either, reports the job as stuck.

Some decisions are Alejandro's alone, and work on them stops until he answers:

- anything that can't be undone
- anything that touches security
- anything that leaves this folder, such as a push, a merge, a publish, a purchase, or a download the plan didn't name
- a performance budget that was measured and missed
- a change to the approved design

## The departments

A department owns folders, and a job goes to whichever department owns most of the files it touches. When a job has to change a file that belongs to another department, the brief names that file. Unit tests belong to the department whose code they test.

| Department | What it owns | Open since |
| --- | --- | --- |
| Foundation | `engine/core`, `engine/describe`, `engine/world`, `engine/project`, the build files, `samples` | Stage 0 |
| Hub | `engine/command`, `engine/hub`, `apps/hub`, `apps/cli` | Stage 0 |
| Runtime | `engine/sim`, `apps/runner` | Stage 0 |
| Quality | `tests/together`, the test scripts, `bench`, `docs/budgets.md`, and the read of a whole stage | Stage 0 |
| Graphics | The renderer | Opens in stage 1 |
| Editor | The editor program and its panels | Opens in stage 1 |
| Interface | The HUD system and the HUD designer | Opens in stage 3 |
| Audio | Sound events and mixing | Opens in stage 3 |

The four that are open each have a page named after the department: `foundation`, `hub`, `runtime` and `quality`. A head reads `heading-a-department` and a builder reads `building-a-job`. Anybody writing code reads `how-we-write-code`, and anybody writing words reads `how-we-write`. `team-messages` covers how we brief, ask and answer each other.

All of these pages are skills in `.claude/skills`. The agents in `.claude/agents` are the department heads and the builder, and each one starts with the pages it needs already loaded.

When a job teaches a department something, its head adds it to the department's page under a heading called Lessons, with what happened and what we do now.

## What gets said on the way up

A builder's report to the head covers what was built, which commits hold it, what the tests did, and anything the builder isn't sure of.

The head passes the same up to the chief engineer in under fifteen lines, and adds what was sent back to the builder and anything put off for later. The detail goes in the report file, where the chief engineer can read it if the short version raises a question.

Alejandro gets five short lines at most. The answer comes first, and bad news comes before good. Questions go to him one at a time, each with the option the chief engineer would choose. He hears from us when there's something to see, something to decide, or bad news.

## Saying what you have

Compiling, passing its tests and being seen running are three different things, and people get let down in the gaps between them. Say which one you have. If you didn't run something, write that near the top of your report, in plain words.
