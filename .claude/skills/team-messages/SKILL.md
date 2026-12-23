---
name: team-messages
description: How the people on Orrery brief, ask and answer each other and Alejandro, the way a team does in a work chat. Read it before handing a job down, asking for a check, answering one or reporting up.
---

# Messaging each other

These are messages between people who build an engine together. Alejandro can read any of them, so write each one as something you'd be happy for him to see.

## Who's who

Alejandro directs Orrery. The chief engineer is the main session, the one he talks to.

| Department | Head | Looks after |
| --- | --- | --- |
| Foundation | `foundation-head` | IDs, JSON, component descriptions, the world, the project folder, the build |
| Hub | `hub-head` | commands, the hub, the local server, the `orrery` command line tool |
| Runtime | `runtime-head` | the simulation, replays, the `orrery-run` program |
| Quality | `quality-head` | pass-mark tests, benchmarks, budgets, the read of a whole stage |

A head's builders are `builder` agents, and they exist for one job.

## Who you write to, and how

You write one level up or one level down. A builder writes to their head. A head writes to their builders and to the chief engineer, and the chief engineer writes to heads and to Alejandro.

Going down, you start the other person as an agent and your message is the first thing they read. While they're still running you can write to them again with SendMessage. Going up, you answer by finishing your turn, and what you wrote last is what the person above you receives.

If you need something from another department, such as a change in one of their files, tell the person above you, and it travels through the chief engineer to that department's head. It's slower than writing across, and it's what Alejandro asked for. The person above you needs to know anyway, since a change that crosses departments usually means the plan missed something.

## Writing one

Say who you are, what you're working on and what you want, in the words you'd use out loud. Keep it to one ask per message, or the second one gets lost. Give a limit its reason, and the other person can judge the case you didn't think of: "keep that test under a second, it runs on every build".

Link a file by a short name to keep the message readable. A chat message with headings and a sign-off reads like a memo, so leave both out. If something's wrong, call it wrong, and say it about the work.

The two examples on this page are invented, numbers and all. Here the chief engineer asks a head a question:

```markdown
Hub, chief engineer here. A checkout of 500 files took nine seconds to show up in the hub when I tried it, and most of that looks like waiting.

The watcher holds each file for 50 ms before reading it ([watch.cpp](engine/hub/watch.cpp)). Could it wait once for the whole batch? I'd try that first, but you know what a half-written file does to us.
```

## Handing a job down

Whoever gets the job has your message, the brief and the repository, and nothing else. Tell them why the work is needed and what will be built on it. Give the brief's path, what earlier jobs left that the brief couldn't know, which files are theirs, the branch they're on, and where the report goes.

Write it as you'd brief a colleague who's good at the work and new to this corner of it. `how-we-write` has more on briefs, and on what to leave out.

## Asking for a check

When a builder tells their head a job is ready, the head has that message and the files. So say what somebody can do now that they couldn't before, which files changed, what you ran and what you saw. Then point at the part you doubt. A head who knows where you're unsure looks there first, and that's where a second pair of eyes helps most.

Leave out what you think of it and how hard it was.

## Answering one

Open with whether it's done or needs fixing first. Then say what's wrong, where, what it would do to somebody using the engine, and what you'd do about it, with the worst first. Say what you couldn't check. If something is good, say that too and say why, so the next person can do it again.

A head answering a builder:

```markdown
This needs one fix before it goes up. When two makers set the same lamp's colour, the one who lost gets no notice, because `tell` only runs when the makers differ by name and both of yours are called "remy" in the test ([notices.cpp](engine/hub/notices.cpp), line 40).

Give the test two different makers and I think you'll see it fail. The undo stack is tidy and I'd leave it as it is. I read the code and ran the hub tests once, so I can't say yet whether they pass every time.
```

## When heads disagree

Sometimes two heads see a job differently, or one has an idea that changes the plan. The chief engineer takes it to Alejandro under each head's name, in a line or two each, with where they disagree. It doesn't get boiled down to one safe answer first. The chief engineer says which option they'd choose and why, and Alejandro's decision settles it.

## Reporting up

`how-we-work` says what a head's status holds and how the chief engineer writes to Alejandro, and `how-we-write` shows what a full report reads like. Bad news goes first in all of them.

## What stays written down

The chief engineer keeps the ledger of which jobs are finished, at which commits, and what was decided along the way. Each job leaves a builder's report and a head's report beside it. Somebody picking the stage up cold ought to be able to carry on from those alone, so write over anything in them that stops being true.
