---
name: hub
description: The Hub department, which looks after commands, the hub, the local server and the orrery command line tool. Read it before changing engine/command, engine/hub, apps/hub or apps/cli.
---

# Hub

The hub will be the process that holds a workspace's project while people and agents work on it. This department builds it, the commands it accepts, the local server in front of it and the `orrery` command line tool. That's `engine/command`, `engine/hub`, `apps/hub` and `apps/cli`.

One measurement from Zombies2 shows what the hub is for. On 23 December 2026 three makers queued about three and a half hours for the single Unreal editor. In Unreal the editor both holds the project and runs the game, and everybody waits on it. The hub is meant to hold the project and never run the game.

## Changes

The editor, the command line, a script, an agent and a file edited by hand all end up in `Commands::apply`, with the same checks. We keep it to that single road on purpose. The day a second one appears, some change will skip a check, and we'll find out from a broken project.

A maker who gets an error back has to be able to trust that nothing moved. So a command checks everything first and changes the world last, and it either happens completely or doesn't happen.

When `run` returns, the object's file is already written. There's no save step, and nothing lives only in memory that somebody would miss if the hub were killed. Read commands are the other side of that: they leave every file, the sequence number and the world as they were.

## Waiting

A client that's waiting for the next change sits outside the lock that guards the worlds. If it sat inside, one slow client would hold up every writer, and the makers would be queuing again.

## Errors

Most of our makers are agents, and an agent acts on a structured error much better than on a sentence. Each error carries a code, the path that was wrong, what was wanted and what was given, which is enough for the maker to decide what to do next without asking anybody.

## Who can call it

The research notes in the Zombies2 project say Epic's agent server can be called by any program on the PC, and that one of its tools runs Python with no sandbox. Our server binds to `127.0.0.1` and refuses a request that doesn't carry the token from `.orrery/hub.json`.

## The parts to watch

Two makers changing the same thing at the same instant is where we expect the subtle faults: who is told what, and whether an undo quietly throws away somebody else's work. The file watcher is the other one. Editors and git write a file in several steps, and reading it halfway through gives us half a file.
