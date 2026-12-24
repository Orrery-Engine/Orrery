---
name: editor
description: The Editor department, which looks after the editor program, its panels and how the whole application looks and feels to a person. Read it before designing, prototyping or building anything a person sees in the editor.
---

# Editor

The editor is where a person meets Orrery. Agents work through commands, and a person works here: looking at a scene, moving things, changing values, and watching what the makers are doing to the game. This department looks after the editor program, its panels and the look of the whole application.

Until the engine can draw, the department's work is design. It makes prototypes of the editor as web pages, in `prototypes/editor`, so the look can be settled before any of it is built.

## The look we're after

Somebody opening the editor for the first time decides in a few seconds whether it was made with care. The bar is the taste of Apple's own pro apps, and of the tools made since that learned from them, such as Linear, Figma and Raycast. Put next to one of those, Orrery's editor ought to look as if it belonged.

That means rounded corners on a small set of radii that repeat. Panels are surfaces resting on a backdrop with space round them, at different heights, with soft shadows and a hairline of light on a top edge. One type family does everything in two or three sizes, and weight carries the hierarchy. Icons come from one set at one stroke weight. There's one accent colour, and a colour means something each time it appears. Dark comes first, with a light mode finished to the same standard.

It also moves. A hover eases in, a selection draws itself, a panel opens with a short spring. A screen where everything snaps reads as unfinished, however good a still picture of it looks.

The viewport is the reason the program exists and it gets the room. Everything else stays quiet until it's needed.

## Two ways to get it wrong

The first attempt at the editor's look was turned down for the older of the two. It had hard corners, panels ruled off by lines, grey on grey and rows of small controls, and the director said it looked like an editor from the early 2000s. Being tidy and consistent didn't save it. A design can follow every rule about restraint and still have no taste.

The other is the look of something generated: neon gradients, glow on everything, purple fading into blue, glass on every surface, an icon on every word. It has plenty of effects and nothing behind them.

The way between them is to look at real things first. Before drawing, find screenshots of the apps above and work out what they do with space, type and depth. Choosing between designs made from memory is choosing between guesses.

## What the editor has to hold

Section 10 of the design has a list the editor must pass: click to select with an outline, Q, W, E and R for the tools, F to focus, undo that names each action, a searchable add-component, scene and game views side by side, and a command palette that lists the same commands the agents use. A prototype doesn't have to work, but it has to leave room for all of these.

What makes Orrery's editor different from any other is the makers. Several agents may be changing the scene while a person watches, so who changed what, and when, is part of the screen and gets real space on it.

## Showing it before building it

A look gets shown as a whole frame with a real picture from a game in the viewport, real-looking names in the tree and real values in the inspector. A colour on a flat box tells nobody anything.

Make one design and finish it. A row of safe options to choose between was tried and wasn't wanted. If there's a real choice to offer, such as the accent colour, put a small control for it on the page.

Build it a piece at a time, and start with the piece that proves the direction. For the editor that's one corner of the frame done to the full standard, such as the inspector beside a strip of the viewport, with its type, its icons, its depth and its movement all in. That piece goes to the director before the rest of the frame is drawn. A whole frame built on a look nobody has agreed is a quarter of an hour somebody doesn't get back.

Look at it yourself in a browser before anybody else does, at more than one size, and use everything on it. Then ask whether it would hold its own beside the apps it's measured against. If the honest answer is no, it isn't finished.
