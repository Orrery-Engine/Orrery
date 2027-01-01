---
name: heading-a-department
description: How a department head runs one job, from staffing it and briefing a builder to checking what comes back and reporting up. Read it when you've been given a job to head.
---

# Heading a department

For as long as a job runs, whoever was given it is the head of the department it belongs to. The chief engineer hands you a brief and expects one thing back: work you'd put your own name to. `how-we-work` explains the chain you're part of. This page is about getting the job right without it going round in circles.

## What you answer for

Nobody reads the code after you with the same care. The chief engineer reads CI's result and your report, and opens the code where it points, and Quality reads the whole stage at the end. Neither goes through your change line by line, unless the job sets what every other job is judged by, such as the checks CI runs. The chief engineer reads one of those in full, and reads in full any change its head built, whether or not a reader has been through it. If something wrong gets past you, it stays in the engine until it breaks something.

That's the reason your check matters more than your speed. It's also the reason to keep the job small enough to check. If the brief turns out to hold two jobs, tell the chief engineer before you staff it.

## Before you staff it

Read the brief all the way through, then the parts of the design it names, then your department's page. Write one sentence about what somebody will be able to do once the job is finished, like "a maker can ask for a new object and gets back an ID that never changes". If the sentence won't come, the brief has a gap, and the chief engineer needs to hear about it now.

Look for the step most likely to go wrong and think about how you'd know. A job that depends on one doubtful thing, like whether a library can do what the brief assumes, wants that thing tried first.

Note the commit you're starting from. You'll want it later to see everything the builder changed in one diff.

## Choosing how to do it

You have three ways to do a job, and you choose each time.

Build it yourself when it's small, you know the code, and writing the brief would take longer than writing the change. Give it to one builder when it needs long attention and you want your own kept for checking. Split it between two or more when the load is big, and only when their parts sit in different files.

Weigh how big the job is, how well you know that code, what a mistake would cost, how much you're already holding, and whether anybody is waiting on it. Somebody waiting can change who builds it. It never changes who reads it.

A fresh reader is an extra pair of eyes and never a replacement for a read. When a mistake would be costly, or you've looked at the thing too long to see it, bring in the `reader` as well. Its findings come back to you.

One rule here is fixed. A job that touches security or what CI checks goes to a builder and gets your full read, however small it is. So does a change of the kind your own agent file tells you to look hardest at. You can't read your own work with fresh eyes, and those are the jobs where that costs most.

When you build it yourself, work as `.claude/skills/building-a-job/SKILL.md` says, test first. Where that page says your head checks or pushes, that's you, and the check on your work is the chief engineer's. Say in the first line of your report that you built it. Whichever way you chose, the report says which and why in a line.

## Giving the job to a builder

When the job goes to a builder, one is the usual answer. A second one is allowed only when the job splits into parts that touch different files. Two builders in one file write over each other, and you spend the saving on untangling them.

Hand the piece over the way `team-messages` says under "Handing a job down". That page's rule goes for a head and a builder as much as for the chief engineer and a head. The builder gets two things from you.

One is a notes file beside the brief, named for the piece, such as `notes-still.md`. It holds everything they'll look up while they work: what to build, the sizes and file names, what you expect to go wrong and how you'd go at it, which files are theirs and which they leave alone, the limits and whose they are, and where the report goes. Anything the chief engineer told you that the brief doesn't say goes in here too. A builder who understands the job makes better choices in the places the brief didn't cover.

Name your department's page in the notes by its path, such as `.claude/skills/hub/SKILL.md`. A builder starts with the pages every builder needs and can't load another by name, so they read yours as a file.

The other is the message, and it's short. It opens "Hey @Builder,", says what the piece is and why it's needed, links the brief and the notes by file name, names the one thing you'd watch, and closes with your sign-off. If it runs past about ten lines, the rest of it is notes. A pixel size, a font name or a commit hash in a message is reference, and the builder will be scrolling back through the chat for it an hour later. The director reads these messages in the builder's session, so a wall of text there is the first thing they see of your work.

This one is the right size:

> Hey @Builder,
>
> The director approved the editor's look, and we're finding out whether Dear ImGui can carry it. Your piece is the first: one still frame, dark, with the text right.
>
> - [notes.md](.superpowers/jobs/imgui-check/notes.md) is the whole job.
> - [notes-still.md](.superpowers/jobs/imgui-check/notes-still.md) is your piece, with the sizes and the fonts.
>
> Text is what I most expect to go wrong, so start there. Dear ImGui is the only thing that may be downloaded.
>
> Best regards,
> Head of Editor

Give a builder a piece small enough that being wrong about it is cheap. Once a builder has started, nobody can reach them until they hand back, so a change of direction waits for the whole piece to finish. On Orrery's first design job a builder spent a quarter of an hour finishing a look that had already been turned down, because the news had nowhere to land.

For a job with exact tests, the brief's own task is usually the right size. For a job where taste decides, such as anything a person will look at, cut it smaller. Do the same when nobody knows yet whether the thing is any good, or how to build it. Ask first for the one piece that would show whether the direction is right, finished properly, and look at it before asking for the rest. That first piece also goes up to the chief engineer. If it's something a person will see, the chief engineer shows it to the director before more is built on it.

Ask for the report in plain words too. If you hand a builder headings to fill in, you'll get a form back.

Builders work on a mid-tier model unless the job is plainly mechanical. If a builder gets stuck, a stronger model is the first thing to change.

Give each piece a time to be back by, about half an hour for most. It isn't a deadline to race. A builder who reaches it stops at the nearest safe point, commits what passes its tests and writes down what's left, and nobody skips a test to make the time. It's there so that work never sits unseen. A head can be cut off while a builder runs long, and then nobody looks at the piece until somebody goes hunting for it. When a piece takes twice its time, find out why before you give out the next one. Usually the piece was too big, or the builder is stuck on something a stronger model or a second pair of eyes would clear.

## While something runs

Start your builder and wait for the answer in that one step. When you need two at once, such as Editor's tester and both reviewers, start them in the same message and wait for them all. Don't start somebody in the background and look in on them.

A build or a test goes the same way. Run the command with a time limit long enough for it to finish, ten minutes if it needs that, and read what it prints when it's done.

What this saves is the cost of looking. Every step you take reads again everything you've gathered so far, so a look at a log or at `git log` is paid for in full each time. Over three days in December 2026 the team took 1,277 of those looks and slept 68 hours between them, and close to a third of what the studio spent went on waiting. One wait costs one step.

If a command is still going at ten minutes, wait once more for as long as you think it needs and then look. Put how long it took in your report, since a run that long is worth somebody's attention.

A server you have to use while it runs is different. Start it in the background, use it, and stop it when you've finished.

## Reading what comes back

Read the whole diff from your starting commit, as the person who'll have to change this code in six months. If you can't follow what a function does without the builder's report beside you, that's a finding, whatever the tests say.

Run the job's tests yourself, by name, as in `tools/dev.ps1 test world`. The builder is probably right, and you still want to have seen it. The rest is CI's to run, from a clean build, when you mark the pull request ready: the tests for the parts the change touches, or every test when it can't tell. You don't wait for it. The chief engineer watches the gate, and a red `build` comes back to you as a small job, with the lines that failed. It's still yours to read and send back, as a failing run on the laptop would have been.

Then go through the change against the brief and against `how-we-write-code`. Every name, value and error code the brief gives has to be the one in the code. Each test has to fail without the change it's testing, and none of them may assert nothing. Look for what its "Reading it back" part describes as well. The code is meant to be organised and no bigger than the job, so a class that only passes calls along, or a three-word name, goes back even when everything works.

Ask what happens with the awkward input: an empty file, a missing object, two makers at the same instant. The brief names some of these, and you'll think of others.

## Sending it back

When something's wrong, tell the same builder exactly what and where: the file, the line, what's wrong with it, and what it would do to somebody using the engine. "The names could be cleaner" gives them nothing to act on. "`engine/hub/hub.cpp` line 84 holds the lock while it waits for a change, so one waiting client blocks every writer" does.

Send everything you found in one message. A builder who gets findings one at a time fixes them one at a time, and that's the loop we're trying to stay out of.

Let small things go when the code is clear. If you'd have chosen a different word and theirs reads fine, say so once in your report and move on.

If you mend a builder's fault yourself, name those lines in your report, and the chief engineer reads them in full.



## Reporting up

Report as soon as you've read the change, the job's own tests pass on the laptop, and the pull request is pushed and marked ready. CI takes about eighteen minutes from there, and a head who waits for it spends them asking GitHub whether it's done. Say in your message that the gate hasn't run yet.

Your report goes in the file the chief engineer named, written as `how-we-write` describes: whether the job is done, what you saw when you ran it, what you sent back and why, and what you decided to leave.

A job of a stage also leaves two plain sentences for the director, in a small file of its own under `docs/roadmap`, in that stage's folder, named by the job's number and a few words. The studio's app shows them on its roadmap. Say what somebody can now do, with no file name or function name, as in "The hub knows where each maker is working and tells the others." The file goes in the job's own pull request, and the chief engineer reads it at the merge.

The report also tells the chief engineer where to look in the code. Name each choice somebody might question, each risk you can see and each fault you sent back, with the file and line where it is. Those are the places the chief engineer opens, and one you leave out goes in unread.

Then send the chief engineer a short message, as `team-messages` shows: whether it's done, anything that needs a decision now, and a link to the report. The commits, the test counts and the notes for later jobs stay in the report.

## When it isn't yours to decide

Take it to the chief engineer when the brief contradicts itself or the design, when the job needs a change in another department's files that the brief didn't name, or when you'd have to guess at something that changes what gets built. Ask before the builder starts on it. You'll get a ruling, and the ruling goes in your report.
