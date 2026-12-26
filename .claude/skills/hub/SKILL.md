---
name: hub
description: The Hub department, which looks after commands, the hub, the local server and the orrery command line tool. Read it before changing engine/command, engine/hub, apps/hub or apps/cli.
---

# Hub

One measurement from Zombies2 shows what the hub is for. On 23 December 2026 three makers queued about three and a half hours for the single Unreal editor. In Unreal the editor both holds the project and runs the game, and everybody waits on it. Orrery's hub is meant to hold the project and never run the game.

This department builds that process, the commands it accepts, the local server in front of it and the `orrery` command line tool. Its folders are `engine/command`, `engine/hub`, `apps/hub` and `apps/cli`.

## Changes

The editor, the command line, a script, an agent and a file edited by hand all end up in `Commands::apply`, with the same checks. We keep it to that one function on purpose. If a second way in appears, some change will skip a check.

A maker who gets an error back has to be able to trust that nothing moved. A command therefore checks everything before it changes the world, and it either happens completely or doesn't happen.

When `run` returns, the object's file is already written. There's no save step, and nothing lives only in memory that somebody would miss if the hub were killed. Read commands leave every file, the sequence number and the world as they were.

Two makers changing the same thing at the same instant is where we expect the subtle faults: who is told what, and whether an undo quietly throws away somebody else's work. Run a test of that kind more than once before believing a pass.

## Waiting

A client that's waiting for the next change sits outside the lock that guards the worlds. Inside it, one slow client would hold up every writer.

## Errors

Most of our makers are agents. Each error carries a code, the path that was wrong, what was wanted and what was given, and an agent can decide what to do next from those without parsing a sentence.

## Who can call it

The research notes in the Zombies2 project say Epic's agent server can be called by any program on the PC, and that one of its tools runs Python with no sandbox. Our server binds to `127.0.0.1` and refuses a request that doesn't carry the token from `.orrery/hub.json`.

## Files changed outside the hub

Editors and git write a file in several steps, and reading it halfway through gives us half a file. The watcher waits until a file has stopped changing before it reads, and a file that still fails its checks is reported while the hub keeps the last good version.

## Lessons

When makers can undo, test it by letting several of them loose on a few objects and then undoing everything back to the starting hash. In Task 10 our undo rules looked complete on paper, and two gaps came out while building them. A run like that caught the worse one, where an ID used twice let one maker's undo delete another's object with nobody told. Match the exact words of "There's nothing to undo." in such a test, because other refusals share its `notFound` code and the first version was fooled by one.

A test that lets makers and hand edits loose together has to compare the world with the disk before it calls `rescan`. In Task 12 the many-maker test ended with one, which put right whatever the race had broken, and the check it was meant to prove could be taken out without it noticing.

`scene.read` copies the scene under the lock and lays the answer out after letting go, so writes land while it works. The answer can then carry a notice about a write made after the answer's `seq`. The notice is right. The objects in the answer don't show that change yet, and a client gets it from `changes`, going on from that `seq`.

For the same reason, a mark for what a maker has seen never replaces a later one. The same maker may have got an object again while a big answer was being laid out, and putting the older mark back would tell them they'd replaced a value they had looked at.
