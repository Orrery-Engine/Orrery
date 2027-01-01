---
name: graphics
description: The Graphics department, which looks after the renderer, the shaders and the tests that need a graphics card. Read it before changing engine/render, shaders or the renderer's tests in tests/gpu.
---

# Graphics

An agent checks its work by looking at a capture, a person looks at the editor's viewport, and a player looks at the game. All three pictures are meant to come out of one renderer, and this department builds it. Its folders are `engine/render` and `shaders`, along with the renderer's tests in `tests/gpu`, which need a graphics card to run. Editor's tests for its panels sit in that folder too, and those stay Editor's.

Graphics opened for stage 1. So far it opens a card, makes the pipelines on its list and draws every mesh in a level as flat colour or as normals, with the object at each pixel. A sun lights it, with one traced ray a pixel for its shadow, and points and spots come in job 49. A changed shader is drawn after a reload, and an eye's picture shows in a real window. The rest of what's here comes from section 9 of the design and from the stage 1 briefs, `docs/superpowers/plans/2026-12-25-stage-1-briefs.md`.

`panel.slang`, `shadow.slang` and `glass.slang` are the shaders the editor draws its panels with. They sit in `shaders` with ours and they belong to Editor. An Editor job writes them, and a change to one is Editor's to make.

## A picture can pass its tests and still look wrong

A test can read the floor under a table and find it black, where the shadow belongs. It can't say that the room looks flat or that the wood looks like plastic. Every job that draws therefore ends in a capture that somebody looks at, saved under `docs/pictures/stage-1/<job>/` in its pull request. The head looks before anybody further up does.

The first picture of each new kind, such as the first traced shadow or the first room lit by a lamp, goes through the chief engineer to the director before more is built on it. A look that's turned down at that point costs one job.

Say what's missing on purpose when you show one. Nothing in stage 1 bounces light, and a room is black wherever its lamp can't see. Somebody who hasn't been told will take that for a fault.

## Small jobs, one at a time

Our jobs are cut smaller than feels natural, to keep a wrong one cheap. The sun comes before the lamps, and when a shadow falls in the wrong place with one sun in the scene, there's very little it could be. If a brief looks too small to bother with, leave it that size.

They also run one after another. Nearly all of them change `renderer.cpp` and the few files round it, and two jobs in there at once would write over each other.

## Where a picture gets checked

GitHub's machines have no graphics card. A green gate on one of our pull requests says nothing about the picture. For now the laptop is the only check, and the chief engineer runs `tools/dev.ps1 test` there before each merge with nothing else building. Quality has an early job to find out whether GitHub's machines can trace rays in software.

The table of jobs in the briefs says which proof each job owes. Numbers is a test with exact values that needs no card. GPU is a test in `tests/gpu` that draws a small picture and reads its pixels. Capture compares a picture with one a person approved, and Eye means the director looks at it.

A test that finds no card has to be counted as skipped. One that looks for a card inside itself and returns early counts as passed, and nobody learns that it checked nothing. The brief for job 17 shows how to write the skip. Each pull request says how many `tests/gpu` cases ran and how many were skipped.

## Every shadow is traced

Orrery needs a graphics card that traces rays. Each light's shadow is found by sending a ray from the surface to see whether the light can reach it, and there are no shadow maps, which would have to be drawn and stored for every light. The same ray tracing scene serves bounced light and reflections when they arrive in stage 5.

Sooner or later a shadow map will look like the quick way out of a slow frame or an older card. It would give us a second lighting path, with its own faults and its own look to approve. It would also change the design, and that's the director's to decide.

## Budgets

Three of stage 1's budgets rest mostly on the renderer: 1.5 seconds from starting a runner to its first capture, 50 ms for each later capture at 1080p, and one second to reload a shader. All three are guesses until they're measured.

A missed budget goes to the director with the figure and where the time went, and nobody tunes for it before there's an answer. Anti-aliasing is where we'll be tempted first. A capture then draws eight frames before it's read, and drawing fewer would improve the figure and spoil the picture.

## Two graphics cards

The director tests on two machines. The laptop has an NVIDIA RTX 4070, and a desktop with an AMD Radeon RX 9070 is expected about 29 December 2026. Say in a report which card you saw the picture on, as the two won't draw quite the same pixels. How much difference a capture check allows is a guess until both have drawn the same room.

DLSS and NVIDIA's denoiser run only on NVIDIA cards. When they come in stage 5 they can be tried on the laptop alone, and the desktop will show what AMD owners get in their place.

## Windows and Direct3D

The renderer's Windows calls all go in `engine/render/direct3d.cpp`, behind `direct3d.h`, which has no Windows types in it. `AGENTS.md` still says every Windows call goes in `engine/core/windows.cpp`. The director has allowed this second file, and job 5 of stage 1 brings `AGENTS.md` and CI's rules up to date.

## Lessons

Read a picture back at a width that isn't a multiple of 64. Direct3D pads each row it copies back to 256 bytes, and 64 pixels are 256 bytes exactly. Job 17's brief asked for 64 by 36, and that test passed with the rows copied wrongly. A second size, 50 by 20, caught it. A test that reads pixels now uses a width that shows the padding.

What runs before `main` runs on every start of a program. Job 17 asked whether there was a card in `skip(!gpu())`, inside `tests.exe`, and the platform tests start that about thirty times. They went from 6 seconds to 70. The graphics tests now have a program of their own, `gpuTests.exe`, and `tests.exe` never touches a card.

Run the graphics tests with `tools/dev.ps1 test gpu` and `ORRERY_GRAPHICS_DEBUG=1`. Without it nobody hears the debug layer, and a device that leaks closes without a word. A test that draws holds a `Quiet` from `tests/gpu/gpu.h`, declared ahead of its renderer, and that fails the test if either layer said anything. The test of twenty opens and closes is skipped when the layer is off, as it would prove nothing.

Windows can list a screen as a graphics card. The laptop showed its RTX 4070 twice, and the second was a remote desktop's virtual display under the same name and numbers. We leave out what Windows marks as a display with no renderer, and never match by name, since a machine can have two cards of one model.

A file in `tests/gpu` has a name no file in `tests/unit` has. `tools/dev.ps1 test <name>` runs only the unit one when both exist, and passes. Job 18's brief gave both files the name `shader.cpp`, so the graphics one is `pipelines.cpp`.

The files in a cache and their times can't show that nothing was made again. `Cache::keep` leaves an entry alone when it already holds the same bytes, so they stay as they were either way. Put bytes in the entry that no compiler would make, and see that they come back.

Time the renderer in a program that hasn't asked for a card yet. `gpuTests.exe` asks every card before `main`, which wakes them, and the opens job 18 first timed there couldn't be used.

A box can't show a normal that's bent by the wrong matrix. Its faces are square to its own axes, and for those the object's matrix and the right one agree however uneven the scale is. Job 21's test turns a child inside an unevenly scaled parent, and it's the only one that catches the mistake.

The sample room in flat colour was one grey from edge to edge, as every mesh in it was the same grey box with no light on it. That picture proves nearly nothing. Take the normals and the objects as well, and look at those.

A picture read back from an eye says nothing about a window. Job 26's brief compared the eye after `show` with a capture, and a `show` that did nothing would have passed. `tests/gpu/show.cpp` reads the window's own pixels with Windows' `PrintWindow`, which works when the window is covered and never takes anybody else's.

The laptop's NVIDIA driver is set to turn vertical sync off for every program, so waiting on the swap chain waits for nothing. Our window ran at up to 911 frames a second on a 120 Hz screen. The Intel card did the same and sent two builders the wrong way, as both screens hang off the NVIDIA one. A small program with nothing of ours in it settled it, and that's the place to start when a machine and our code could each be at fault. `show` now keeps its own time as well.

NVRHI crashes when it opens a command list on a card that has been taken away. Ask `direct3d::removed` before each piece of work. Anything in `editor/ui` that draws on the device itself has to ask too.

NVRHI leaves depth clipping off unless a pipeline asks for it. A level camera exactly over a box's edge then lost the whole floor in front of it, as a corner level with the camera came out with a `w` of -0 and the card dropped its triangles. Every pipeline on our list asks for it now. A test that draws should stand its camera on a round number at least once, since a millimetre to the side hides this.

A shadow ray that starts on its own surface doesn't always show. With job 22's 1 mm bias taken out, a flat floor under a sun 45 degrees up still passed, speck count and all. Only a sun 10 degrees up caught it, so a test of shadow rays has a low sun in it.

Time a small cost against a noisy laptop inside one program, taking turns. Two builds of job 22 gave `refresh` anything from 11 to 27 ms, and once the branch came out faster than `main`. The same program doing it both ways, 400 times each in turn, gave a steady 3.5 to 4 ms.

NVRHI ignores a draw's scissor rectangle unless the pipeline has scissoring on, as it does with depth clipping. Job 27 held the outline's pass to a small part of the picture, every test passed, and the pass still ran over all of it. Only timing it again showed that. `Pipelines::make` now turns both on.
