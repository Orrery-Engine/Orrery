---
name: building-a-job
description: How a builder takes one job from its brief to a commit and a report. Read it when a head has given you something to build.
---

# Building a job

This page is for a builder: somebody a department head has asked to build one job. It's how we'd like you to go about it. `how-we-write-code` covers the code itself, and you'll want to read that before you write any.

## Before you start

Read the brief to the end. It gives you the files, the names and signatures to use, the values that are fixed, and the tests that prove the job. Use its names and values as written, since other jobs are built against them.

Then write one sentence about what somebody will be able to do when you've finished, like "a maker can ask for a new object and gets back an ID that never changes". If the sentence won't come, or two parts of the brief disagree, ask your head now. That question takes a minute and can save an afternoon.

Your head's notes name the department's page by its path, such as `.claude/skills/hub/SKILL.md`. Read it as a file before you start. It has what that department has learned the hard way.

Open the files you'll touch and the one most like what you're about to write, so yours fits in beside it.

## Building it

Write the test first and watch it fail. A test you've only ever seen pass might be passing for the wrong reason, and seeing the failure is how you know it's looking at your code.

Then write the least code that makes it pass, and stop at what the brief asked for. If you can see a simpler way to give the same result, or you think something is missing, tell your head and let them decide.

Look up a library call before you use it, with Context7 if you have it. What we remember of a library can be from an older version, and a wrong guess costs a build to find.

Stay in the files you were given. Somebody else may be working in the others, and a change there that nobody was told about is how two jobs break each other.

Stay inside the project's folder when you look for something, too. Never search from the top of the disk or list folders outside the project to see where a thing is. The laptop is the director's own. A library's source is unpacked under `build`, and `cmake/deps.cmake` says where. If it isn't where you expect, ask your head. `how-we-work` has the rule under "Staying inside the project".

If your notes say the laptop is held for somebody else, write and read, and ask your head before any build or test.

While you're working, run the test for the part you're changing:

```powershell
tools/dev.ps1 test world
```

Run it once more before you commit, along with the tests of anything else your change reaches. If you changed how the world stores a parent, the commands that move objects are worth a run too.

The whole suite is CI's to run. When your job is joined with other finished ones, CI builds from nothing and runs the tests for the parts your change touches, or every test when it can't tell, and a merge that skipped any gets them all afterwards. Several makers share this laptop, and a full run here takes the processor from all of them to prove what CI is about to prove anyway. Say in your report which tests you ran by name.

A build uses the whole machine, so gather your changes and build once where you can.

Run a build or a test in the foreground, with a time limit long enough for it to finish, ten minutes if it needs that. Don't start one in the background and sleep until it's done. Every look at a log is a step that reads again all you've gathered so far, so ten looks cost ten times what one wait does. If a run is still going at ten minutes, wait once more for as long as you think it needs, then look, and tell your head how long it took. A server you have to use while it runs is the one thing to start in the background, and you stop it when you've finished.

Your head gives the piece a time to be back by. When you reach it, stop at the nearest safe point, commit what passes its tests, and tell your head what's done and what's left. Don't cut a test or call something finished to make the time. Half a piece that's honest is worth more to your head than a whole one that isn't. If it ran over, say by how much and what held you up, since that's how the next piece gets cut to the right size.

## Committing

`how-we-write` says how a commit message reads. Commit the files you changed by name, since other people's work may be sitting in the same folder. A commit message carries no co-author line for Claude or any other AI tool, whatever your own session suggests, because the director keeps those out of the history. Leave the pushing to your head, who does it once they've read the change.

## Before you hand over

Read your own diff from the top, the way a stranger would, and go through the "Reading it back" part of `how-we-write-code`. Take out whatever the job wouldn't miss.

Then take your change out, run the test and see it fail, and put the change back. That's how you find a test that was passing by accident.

Last, run the repo's formatter over every C++ file you added or changed, which is `clang-format` with the `.clang-format` at the root, and keep what it gives you. CI refuses a file the formatter would lay out differently, and it reads the whole file, so one you only touched has to pass too. A job that passed every test went red on 26 December 2026 for 447 lines nobody had run it over.

## What to tell your head

Your head gets a report file and a short message.

The report is where the detail goes. Write it the way you'd tell a colleague who asked how it went: whether it's done, what you saw when you ran it, anything they'd want to watch out for, and what you didn't check. `how-we-write` has an example of a report written as a form and the same report written as a person would say it, and we want the second kind. The commands, the failing output from before your change and the passing output after it go at the end, as reference.

The message is a few short paragraphs, as `team-messages` shows. Say whether it's done, point at the part you doubt, and link the report.

Be exact about which of the three things in `how-we-work` you have: compiled, passed its tests, or seen running. Your head will rely on whichever one you claim.

## When you're stuck

If you've tried the same thing twice and the second go was no better than the first, stop. Tell your head what you tried and where it fails. They can change something you can't, like the brief or the model you're running on.

Sometimes your session will stop and ask for the director's say before it does something, such as a download. That's the director's decision, so stop there and tell your head what was asked. Getting the same thing by another route skips the decision, however harmless the thing is.

Your head checks the work, so you don't need to arrange a review of your own or pass part of the job to anybody else.
