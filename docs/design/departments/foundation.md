# How Foundation's part works

## What it is for

### Everybody else's work stands on this.

Foundation looks after what an object is, how it's written to a file, how a level is held in memory and how the engine is built. When something here is wrong, every other department finds out.

## Why files matter

### The same thing is always written the same way.

Two people's work merges cleanly when each of them changed different lines. That only holds if a file never rearranges itself.

So every value has a line of its own, in a fixed order, and anything left at its usual value isn't written at all. We check the files character by character.

## Looking changes nothing

### Checking a project leaves it exactly as it was.

People check a project to see what a merge did to it. If checking changed files as well, nobody could tell the merge's changes from ours.

## Bad files

### A file can hold anything, so nothing in it is believed.

Its parent may have been deleted, a number may make no sense, or it may be half of two people's work. All of that is caught as the file is read, and the message names the file and the line.

Everything after that point can trust what it's given.

## The same everywhere

### Two copies of a level come out identical.

The hub loads a level in one order and a running game loads it in another. If that made any difference, a recorded run wouldn't play back the same.

## Learnt the hard way

### A folder can be a door to somewhere else.

Windows lets a folder be a link to another place. A save once followed one and wrote outside the project, and we only found out by trying it.

Now the engine asks whether something is a link before it touches it.
