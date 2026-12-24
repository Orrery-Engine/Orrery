---
name: building-the-editors-rules
description: How the Editor's backend builder writes what the editor decides, as plain functions proved with exact numbers, and the session that keeps it in step with the hub. Read it before changing the files straight inside the editor folder.
---

# Building the editor's rules

Somebody drags an arrow 60 pixels to the right. How far did the crate move, along which axis, and does it snap? You write the function that answers, and a test that says 0.5 metres. Whoever draws the arrow never works any of that out.

We keep the two apart because of where they can be checked. GitHub's machines have no graphics card, so a rule buried in a panel is only tested on the laptop, through a script and a window. As a function it's tested on every pull request in a moment. A wrong sign in a camera is also far easier to find in a number than on a screen.

This page is what's particular to the editor's rules. `building-a-job` has the rest of how a job goes.

## What's yours

Your files sit straight inside `editor`: the tree's rows, the inspector's entries, the orbit, following, picking, the gizmo, the activity, the palette's offers, the frame's boxes and the session. Each has a test file of the same name in `tests/unit`, apart from the session, whose tests start a hub and live in `tests/together`. Stage 1's jobs create the folder.

They include nothing from `render`, `window` or `editor/ui`. The need for one usually means the function has started to draw. `gizmo.cpp` is the example to follow: it gives back the strokes, as an `Overlay`, and the renderer draws them. Text, sizes in pixels and icon names can all be returned as values.

`editor/ui` and `editor/panels` belong to the frontend builder. Leave them alone even for a one-line call to your own function, since the frontend builder may have the same file open and one of you would write over the other.

## A function that can be asked twice

A rule takes everything it needs and gives back everything it found. The orbit is the pattern:

```cpp
Orbit pushed(Orbit orbit, double notches);
```

The old orbit goes in, the new one comes out, and nothing else has changed. So the test needs no setup, and the panel can ask what a drag would do on every frame without having done it.

Time and the pointer are arguments as well. A rule that reads the clock gives a different answer each run, and the easing test wants to say "after 0.3 seconds" and mean it.

What a rule gives back is the whole contract with the panel. Your notes have the signature, settled before either of you started, and the panel may be half written against it. Adding a field that nobody asked for is a change to it too. When it's wrong, stop and say so.

## Work the number out before you write the code

Every test here has a figure in it, and the figure comes from arithmetic you can show. To frame a 1 metre box at 60 degrees, filling 0.6 of the height, the camera stands at 0.5 / (0.6 × tan 30°), which is 1.44 metres. Write that in the test's comment and compare to 1e-9.

If you run the function and paste what it printed, the test agrees with the code whatever the code does. That's the one way to fail at this job without noticing.

Pick inputs that could catch you. A drag along X on an object that isn't turned passes with the axes muddled, so turn the parent first. Easing from 350 degrees to 10 shows whether it goes the short way. Two objects with the same name show whether a list keeps its order. A limit wants a test on each side of it, such as a press that moves 2 pixels beside one that moves 3.

Then go for what a level does to you: an empty scene, an object deleted while it's selected, a model still importing, ten thousand rows. The answer to "there's nothing there" is part of the rule, and an empty `optional` says it better than a zero that a panel will draw.

No test here fails on a clock. If a rule has to be quick, count something, or put the time in your report.

## The session is the exception

`session.cpp` is the one part of this half that holds state, has threads and talks to somebody. It keeps the editor's copy of the scene, sends what a person does, and takes in what everybody else did. Three things about it are easy to break without a test turning red.

The frame never waits for the hub. `step` applies whatever has arrived and returns, and the calls to the hub happen on the session's own threads. An early reading put one round trip at 10 ms, and a frame has 8.

The copy is never changed from here. A command goes to the hub and the world changes when it comes back through `step`. Changing it early would feel quicker, and it would show this person an order of events that nobody else saw.

Whatever a test does with one maker, do again with two. The later value stands, the earlier maker is told, and an undo that somebody has written over is a `conflict`. A test that only ever has one maker in it hasn't tried what the session is for. The hub stopping and coming back wants the same care.

## Handing over

Nobody uses your piece by hand and nobody judges how it looks, so the tests are all the proof there is, and your head will read them closely. Say in the report where each expected number came from, which inputs you tried that the brief didn't name, and any case where you had to choose the answer yourself.

If a panel will have to do something for your function to be right, such as passing the scene as it was before a change, say that too. The frontend builder will be told from your report.
