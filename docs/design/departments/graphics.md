# How Graphics' part works

## What it is for

### One renderer draws every picture.

An agent checks its work in a picture, you look at the editor, and a player looks at the game. All three are meant to come from the same place, so what one of them sees, the others see.

## Judging a picture

### A picture can pass its tests and still look wrong.

A test can find the floor dark under a table, where the shadow belongs. It can't say that a room looks flat or that the wood looks like plastic.

So every job that draws ends with somebody looking. The first picture of each new kind comes to you before more is built on it.

## Shadows

### Every shadow is found by following the light.

The engine sends a ray from a surface to the lamp and sees whether anything is in the way. It needs a graphics card that can do that.

There's an older and cheaper way that needs no such card. Using it would mean a second kind of light with its own faults, and that choice would be yours.

## Small jobs

### The sun came before the lamps on purpose.

When a shadow falls in the wrong place and there's one light in the room, there's very little it could be. The jobs are kept that small, and they go one after another.

## Two machines

### Your two PCs won't draw quite the same picture.

The laptop has an NVIDIA card and the desktop has an AMD one. How far apart two pictures may be is a guess until both have drawn the same room.

Some of what makes a picture sharper runs only on NVIDIA cards. The desktop will show what everybody else gets.

## Learnt the hard way

### The floor disappeared when the camera stood over a corner.

It happened only with the camera at an exact round number. A millimetre to one side and the floor came back, so for a while nobody saw it.

Tests that draw now stand the camera on a round number at least once.
