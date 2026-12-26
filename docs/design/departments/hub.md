# How Hub's part works

## What it is for

### The hub holds the project and never runs the game.

On 23 December three makers queued for about three and a half hours to use one Unreal editor. An Unreal editor holds the project and runs the game as well, so everybody waits on it.

Orrery keeps the two apart. The hub holds the project. Running the game is another program's work.

## One way in

### Every change comes in the same way.

The editor, the command line, a script, an agent and a file you edit by hand all meet the same checks. If there were a second way in, some change would skip one.

A change is checked before anything moves, and it happens completely or not at all. By the time the answer comes back it's on the disk. There's no save button to forget.

## Two at once

### Two people can change the same thing in the same instant.

This is where we expect the quiet faults. Somebody has to be told what the other one did, and an undo mustn't throw away work that wasn't theirs.

A test of this can pass by luck, so it's run more than once before we believe it.

## Files changed by hand

### It waits for a file to settle before reading it.

A text editor writes a file in several steps. Read it halfway and you have half a file.

If the file still fails its checks once it has settled, the hub says so and keeps the last good version.

## Who can call it

### Only programs on this laptop can call it, and only with its key.

Our notes say any program on the PC can call Epic's agent server, and that one of its tools runs code with nothing holding it in. The hub turns away anybody without the key.

Most of its callers are agents. When it refuses one, it says what was wrong, what it wanted and what it was given, and the agent can work out what to do next.

## Learnt the hard way

### Undo looked finished on paper.

Two gaps came out while it was being built. In the worse one, an undo by one maker could delete another maker's object, and nobody was told.

What caught it was letting several makers loose on a few objects, then undoing everything to see whether the project came back exactly as it started. We test undo that way now.
