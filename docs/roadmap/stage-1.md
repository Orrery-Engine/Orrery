# What each job of stage 1 did

Stage 1 is about seeing the same change at the same time. These are the jobs finished by the evening of 26 December. The builders' own reports have the detail.

## The graphics libraries

The outside code the renderer needs is in, each piece held at one version.

## Where each object stands

The engine can work out where an object is, which way it faces and how big it is, even when it sits under another one that has been turned and stretched.

## Cameras and models in a level

A level can hold cameras and models, saved in files like everything else.

## Comparing two pictures

Two pictures can be compared, and the places where they differ are marked. That's how a change to the look of something will be caught.

## A room to test in

There's a small room with a crate and a lamp to try things on. Every picture so far is of it.

## Bringing in a model

A model made in another program can be brought in with the pictures on its surface. After the first time it loads from a faster copy. A very large one now takes half the memory it did.

## The whole level at one moment

The editor can ask for a whole level as it stood at one instant. It used to hold everybody else's saves up while it did, and that's mended.

## Who changed what, tried out

We tried having the hub write the project's history as people work. It was always right, and it was too slow: it fell 20 minutes behind in a 10 minute session.

## A game that joins a live level

A running game can join a level people are working in, and their changes arrive while it runs.

## Timing a live change

A change reaches the running game in about 19 thousandths of a second. The slowest one in a hundred takes about 40, and we allowed 100.

## A window

The engine opens a window that keeps going while you hold its title bar. The tests that checked it used to fail now and then, and they're steady now.

## Finding the graphics card

The engine finds a card that can trace rays, and says so plainly when there isn't one.

## Drawing on GitHub's machines

GitHub's machines can draw a picture slowly, without a graphics card. A run that checked no picture now counts as a failure.

## Effects that reload

Somebody can change a visual effect and see it without starting again.

## The first picture

The engine draws the test room, in flat colour at first. Every dot of the picture knows which object it belongs to, which is how a click will find one.

## Pictures in a window

The room shows in a real window, follows its size and closes cleanly.

## A sun and its shadows

The room has a sun, and each shadow is found by following the light. The floor used to go missing when the camera stood right over a corner, and that's mended.

## An agent takes a picture

An agent can take a picture of the game from the command line. Each one after the first takes about 90 thousandths of a second, and we allowed 50. Most of that is saving the file.

## What the editor lists

The rules behind the editor's list of objects are written: what's in it, in what order, and what a search finds. No panel draws it yet.

## Clicking and dragging

The rules for what a click picks and what a drag moves are written. Nobody has used them by hand, as the editor doesn't open yet.

## The approved look, drawn for real

The panels you approved are drawn by our own renderer, and catch the room's light along their edges.
