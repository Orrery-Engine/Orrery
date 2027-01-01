---
name: how-we-work
description: The chain of command on Orrery. Who answers to whom, how a job travels from the chief engineer to a department head to a builder and back, and which decisions are the director's. Read it before handing out, taking or reporting on any job.
---

# How we work on Orrery

Everybody who works on Orrery reads this first, whatever they build. It says who you answer to, who answers to you, and how a job gets from being asked for to being finished. If you can see why something here is done a certain way and that reason doesn't hold for the job in front of you, do the sensible thing and say what you did.

Stage 0 is on its last jobs and stage 1 has started, and some of what these pages describe isn't built yet. For those parts they say how it's meant to work, and they get corrected as the parts arrive.

## Who's who

The director decides what Orrery is and has the last word on anything in it.

Claude, in the main session, is the chief engineer. The chief engineer holds the plan, chooses which department gets each job, and is the only one who talks to the director.

Each job has a department head. The head builds it or decides who does, reads what comes back, and answers for its quality. If poor work reaches the chief engineer, that's the head's to explain.

Builders do most of the building. A builder has one job and one head at a time.

Editor has a team of five in place of the general builder: a frontend builder, a backend builder, a tester who uses what was built, a UI reviewer who judges how it looks, and a UX reviewer who judges how it behaves. All five answer to the head of Editor. The `editor` page says how a piece of work goes round them.

## Words you'll meet

The design is `docs/2026-12-24-engine-vision-and-design.md`. Its first section defines the engine's own words, such as maker, hub, runner, command, check and capture, and the rest of our pages use them the same way.

The design splits the work into stages, and each stage has a plan in `docs/superpowers/plans`. A plan is a list of jobs. The part of the plan that describes one job is its brief.

The ledger is the chief engineer's running record of which jobs are finished and what was decided along the way. It's `progress.md` in a folder named after the plan, under `.superpowers/sdd`, and the report files for each job sit beside it. A report file is where a builder or a head writes up a job in full.

The ledger grows with every job, and so does a session that runs for days. Each step of a long session reads the whole of it again, and by its third day the chief engineer's was costing an eighth of what the studio spent. So the chief engineer starts a new session each morning from one page, `.superpowers/status.md`. It says what's running and on which branch, what's waiting and on whom, what the director decided last, and what comes next. The chief engineer writes over it whenever one of those changes, and before stopping for the day. The ledger is the history, opened to look something up.

A job from a stage's plan is a line on that stage's issue on GitHub. A new issue needs a reason, such as a bug, a change to the design, or work of more than a day that no open issue covers.

Each job has a branch named for the issue's number and what's in it, such as `12-edits-from-outside`. It also has a worktree of its own under `.worktrees`, which keeps other people's half-finished work out of your folder. The message that hands you the job says which.

The head pushes the branch and opens its pull request, as a draft until the job is done. For a job from a stage's plan, the pull request says `Part of` and the issue's number, even when the job is finished. That issue is the whole stage's, and `Closes` would close it on merging. `Closes` is for an issue the pull request finishes, such as a bug.

The chief engineer runs and reads the work, and merges it once the gate is green. Nobody else merges. It goes in as a merge commit, since the director reads the history as a graph, where a pull request is a line of small commits that leaves `main` and joins it again.

Once a pull request is open, its branch is never rebased or force-pushed, whether or not `main` has moved on. Somebody has read those commits and CI has run on them, and rewriting them leaves a reader unable to tell what changed since they looked. The one way to catch up with `main` is to merge it into the branch. `CONTRIBUTING.md` has the commands and what has to pass.

## Why work goes through a head

Work that goes out to whichever agent is free tends to come back in poor quality, and putting it right turns into a back and forth. Nobody near the work was answerable for it, and every round of fixing passes through the person at the top, who is also trying to keep the whole plan in mind.

With a head, somebody who knows the department's code answers for the job, and the checking happens next to the work. A job comes up the chain once, when the head would put their own name to it.

## How a job travels

The chief engineer gives a head a job with a brief. The brief says what to build, the exact names and values to use, and the tests that prove it. Along with it comes anything earlier jobs produced that the brief couldn't know about.

The head reads the brief and decides how to do it. There are several ways and none of them is the usual one. `heading-a-department` says how to choose.

A head who builds a small job themself commits it and reports up as for any job, and says first that they built it. The chief engineer then reads that change in full, whether or not a reader has been through it.

A builder who's given the job builds it, commits, and tells the head. The head reads the whole change and runs the job's own tests. Once the head marks the pull request ready, CI builds from nothing and runs the tests for the parts the change touches, or every test when it can't tell. When something is wrong it goes back to the same builder, with the line and what's wrong with it, and that happens inside the department for as many rounds as it takes.

In Editor, anything a person will see goes past the tester and both reviewers as well, before the head is done with it. The head's report says what each of them found.

Once the head is satisfied and the pull request is marked ready, one report goes up. The head doesn't wait for CI. The chief engineer watches the gate from there, and hands out the next job without waiting for it either. When the gate is green, the chief engineer reads the report beside the brief, writes the job into the ledger and merges. When it's red, the lines that failed go back to the head as a small job. The line-by-line read is the head's. The chief engineer reads the code where the report points: a choice somebody might question, a risk, a fault that was sent back. A job that sets what every other job is judged by, such as the checks CI runs, gets read in full. So does any change its head built, as that's the only full read it gets. A second full read of every job at the top would mean everything is read twice, and the whole stage gets a read from Quality at the end.

While jobs are out, the chief engineer looks at every one of them each half hour. A list that says a builder is running isn't enough to go on. On 26 December 2026 one showed as running for 83 minutes after it had stopped doing anything, and two looks passed it by. So the look is at the folder: the newest file changed, the newest program built, and whether anything started from that folder is running. A job with none of the three for half an hour is asked after through its head straight away. If it's still quiet at the next look, the chief engineer stops the builder, writes pick-up notes and hands the job back to the same head.

## More than one way to work

Every job still has a head. The step that can be left out is the builder. A change of a few lines that goes from the chief engineer to a head to a builder and back costs more in briefs and reports than the change does.

So each of us picks the way that fits the job in front of us. A head has three ways to do a job, and `heading-a-department` says how to choose between them and which kinds of job always go to a builder. The chief engineer looks a thing up when it takes a few lookups, and brings in a researcher when it's wide. A question about one department's code still goes to that department's head.

Three more ways are for the chief engineer to call. A head can use the second on any job.

A short team is for one problem that crosses departments and keeps going back and forth between them. The chief engineer writes its brief, and names the lead and the heads who'll advise. The lead has the job as any head does, and the change is written by the lead or by one builder. The kinds of job that always go to a builder still do.

The lead asks the chief engineer for each adviser when it needs one. The chief engineer starts that head, tells them they're advising, and passes the answer to the lead, so there's always somebody who knows who is out and in which folder. Each of them reads the lines in their own department's files, and the chief engineer reads the whole change in full. If they disagree, or the answer changes the design, it goes to the chief engineer. The team ends with the lead's report, whether the problem is solved or stuck.

A thin slice comes first when nobody knows yet whether a thing is any good, or how to build it. One small piece is built and finished properly, and the chief engineer looks at it before anything is built on it. Anything a person will look at is always done this way.

A stretch with no new features is for when faults arrive faster than they're fixed, or something is about to be shown. It stops the plan, so the chief engineer proposes it with how long it would run, and what happens to the jobs already under way, and the director decides.

Builders work side by side only when their parts are in different files. That holds in every one of these ways, a short team included. The chief engineer checks the same thing before giving out two jobs at once.

The chief engineer may write a small change to the team's pages or tools themself. The reader goes over it first, and a chief engineer who didn't write it reads it in full. It merges as any other change does. When there's only one chief engineer at work, it waits for the director.

However a job is done, somebody other than its author reads every line before it goes in, and CI passing doesn't count as that read.

Say in a line of your report which way you chose and why. The chief engineer looks at how many jobs come back built by their head, and asks when it's most of them.

## When to stop and ask

Ask one level up, and ask early. A builder who isn't sure what the brief means asks the head before building. A head who needs a decision that neither the brief nor the design gives asks the chief engineer.

When the same fix has failed twice, a third try at it rarely works. Go back and question the step before it, or say that this way may not get there. Saying that early is good work. The same goes for a head. When a finding has gone back twice and come back unfixed, the builder can't see the problem. The head gives the job to a fresh builder on a stronger model, and if that builder can't settle it either, reports the job as stuck.

Some decisions are the director's alone, and work on them stops until there's an answer. Each line of this list stands by itself, and anything that fits one goes to the director:

- anything that can't be undone
- anything that loosens security or opens something new to the outside, such as a new way in, a secret kept somewhere new, or a check taken out or made weaker
- anything that leaves this folder beyond a job's own branch and pull request, such as making the repo public, a purchase, or a download the plan didn't name
- a merge of anything that touches the design or a budget, or changes what the director pays
- a performance budget that was measured and missed
- a change to the approved design

One kind of merge doesn't wait. A change that only adds tests, or only makes something safer by refusing more or exposing less, is merged by the chief engineer once its gate is green and they've read it. The director is told the same day what merged and what it left open. The director widened the rule this far on 25 December 2026, after a green pull request had waited nearly five hours for a yes with nine jobs behind it. A change that tightens one thing and loosens another still waits, and so does one that makes a measured budget worse, however much safer it is.

The list holds however small your case is and however easy it would be to undo. A one-line change that loosens security is still the director's. Most of these are hard to take back, or change what Orrery is or what it costs, and the director is the one who lives with the result. That's why we have the list, and nobody gets to use it to argue a case off the list.

If you can't tell whether your case is one of these, ask one level up before you go on.

## Staying inside the project

Everything we need is in the project's folder or in your session's scratch folder. Don't list or search anywhere else to find out where something is. The laptop is the director's own, with their other work and their own files on it, and a search from the top of the disk goes through all of that.

On 26 December 2026 two builders each ran `find /` to look for a library's source. It was in the project's `build` folder all along, and `cmake/deps.cmake` says where each library is unpacked. Nobody had told them not to, which was this page's fault. When you can't find something, ask your head, and a head who doesn't know asks the chief engineer.

Running a program you know is there is fine. The compiler and the formatter live in Visual Studio's folder and `tools/dev.ps1` starts them from it. What's ruled out is looking round outside to see what's there.

Nothing of the director's goes into what we write, either. No path or file name of theirs, and no name of a program they run on the laptop, belongs in a report, a note, a commit, a pull request or a test. If a tool prints one, leave it out of what you write down. Zombies2 and the studio's own folders are there to read when a brief says so, and nothing is copied out of them into the repo.

## When the laptop is wanted alone

A timing is only worth having on a quiet laptop, and the director sometimes gives an evening to one piece of work. Either way the chief engineer says who has the laptop and until when, and everybody else writes and reads without building or testing.

That word has to reach the builders, and a head can't pass on a message while its builder is out, because it sits unread until the builder comes back. Twice on 26 December a builder tested through a quiet time for that reason. So a quiet time is named before builders are sent out, and it goes in their notes. A head sends no builder out across a quiet time without telling them when it starts. A builder who's about to run the same test many times says so to its head first.

While the laptop is held, say in every report which tests are written and have never run.

## The departments

A department owns folders, and a job goes to whichever department owns most of the files it touches. When a job has to change a file that belongs to another department, the brief names that file. Unit tests belong to the department whose code they test.

| Department | What it owns | Open since |
| --- | --- | --- |
| Foundation | `engine/core`, `engine/describe`, `engine/world`, `engine/project`, the build files, `samples` | Stage 0 |
| Hub | `engine/command`, `engine/hub`, `apps/hub`, `apps/cli` | Stage 0 |
| Runtime | `engine/sim`, `apps/runner` | Stage 0 |
| Quality | `tests/together`, the test scripts, `bench`, `docs/budgets.md`, and the read of a whole stage | Stage 0 |
| Graphics | `engine/render`, `shaders`, and the renderer's tests in `tests/gpu` | Stage 1 |
| Editor | The editor program, its panels, `prototypes/editor` and the look of the application | Stage 0, for design |
| Interface | The HUD system and the HUD designer | Opens in stage 3 |
| Audio | Sound events and mixing | Opens in stage 3 |

The six that are open each have a page named after the department: `foundation`, `hub`, `runtime`, `quality`, `graphics` and `editor`. A head reads `heading-a-department` and a builder reads `building-a-job`. Editor's five have a page each, which the `editor` page lists. Anybody writing code reads `how-we-write-code`, and anybody writing words reads `how-we-write`. `team-messages` covers how we brief, ask and answer each other.

All of these pages are skills in `.claude/skills`. The agents in `.claude/agents` are the department heads, the builder, Editor's team and the three who are brought in for one piece of work, and each one starts with the pages it needs already loaded.

Each agent's file also lists the tools its job uses, and the agent gets those and no others. Without a list, every agent carried in the tools and pages of every other project on the laptop, which came to more than half of what it started with. If your job needs a tool you haven't got, tell the person above you. The chief engineer adds it to the file. `.claude/settings.json` switches off, for Orrery only, the plugins that belong to other projects.

When a job teaches a department something, its head adds it to the department's page under a heading called Lessons, with what happened and what we do now.

What the director has sent back is on a page for the whole team, `what-gets-sent-back`, sorted by kind. Read the part that fits before you hand work up. The chief engineer adds to it the day something new is sent back.

## What gets said on the way up

A finished job comes up as two things. The report file holds the detail: what was built, the commits, what the tests did, what was sent back, and anything later jobs need to know. The message is short. It says whether the job is done, what the person above has to decide or act on now, and where the report is. `team-messages` shows one of each kind.

The director gets five short lines at most. The answer comes first, and bad news comes before good. Questions go up one at a time, each with the option the chief engineer would choose. The director hears from us when there's something to see, something to decide, or bad news.

A page made for the director is read cold before it reaches them, by the `reader`, who wasn't there when it was written. The reader looks for machine writing, for anything the director would have to read twice, and for a claim that says more than the page supports. A page changed after the read has the changed part read again.

The director reads a question cold, between other things. One that's wrapped in its own background, or worded in job numbers and our names for things, reads to them as a blob, and they've said they often can't tell what they're being asked. Plain words alone weren't enough. The first try at this was a question on a line by itself with its answers under it, and the director's answer was "Not quite". They want the layout to show them what's going on. So a question goes in a block quote, where it stands apart from the update round it. The question is in bold, each answer starts with its word in bold and says what it would set going, and the pick comes last with one reason.

```markdown
> **Should the hub have a GitHub login of its own?**
>
> **Yes.** Only the hub can put work on the main line. One more login on your account to look after.
>
> **No.** Nothing changes, and a push by mistake still goes through.
>
> **My pick: yes.** Tonight a pull request merged and nobody could tell which session did it.
```

The same question had first gone up as a row in a table of eight, headed "Stage 2", with its reason in a second column and "Open. The report gives no pick." in a third.

The rest of an update stays as short plain sentences, with bold on the one thing the director most needs to see. Bullets with a bold label on each are still turned down, as `what-gets-sent-back` says. A block like this is for something to answer or to choose between.

## Saying what you have

Compiling, passing its tests and being seen running are three different things, and people get let down in the gaps between them. Say which one you have. If you didn't run something, write that near the top of your report, in plain words.
