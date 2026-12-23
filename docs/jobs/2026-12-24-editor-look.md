# The editor's look, as a prototype

The design says mockups of the editor come before any of its UI is built, and the director has asked to see the look now. This job makes that first prototype. Nothing from it ships. It exists so the director can choose a direction while changing it costs nothing.

## What the director will see

One web page that opens straight from disk, `prototypes/editor/index.html`, with no build step and nothing fetched from the network. It shows the whole editor frame as it might be on a 1920 by 1080 screen, and scales down to fit a smaller window.

The frame holds what section 10 of the design lists: a 3D viewport, a scene tree, an inspector, a content browser with thumbnails, a timeline and a console sharing a strip, the tool row, and an activity panel showing which maker changed what. The viewport shows a real picture from a game. Use the candle-lit front room from Zombies2, which is at `C:\Users\va495\Documents\Unreal Projects\Zombies2\docs\log\2026-12-23-front-room\light-2-vigil-start.png`. Copy it into the prototype's folder. That project is read-only for us.

Fill it with things that look real. The scene is a room with a lamp, a door, a table and a few more. The lamp has a transform and a light, with a kind, a colour and 450 lumens. The activity panel shows several makers at work at once, since that is the thing no other editor has.

## The parts to choose

There are two, and any choice of one has to join to any choice of the other.

The first is the layout: where the panels sit and how much room each gets. Make three that differ in the idea. One might keep the familiar arrangement of tree on the left and inspector on the right. Another might give the viewport nearly everything and tuck the rest away until asked for. A third might be built around the makers, with the activity panel as a first-class column.

The second is the look: colour, type and how tightly things are packed. Make three, each a whole frame and each finished enough to judge, since a colour on a flat box tells nobody anything. They need to differ the way three different products differ. The design's starting point is dark and flat with one accent, text labels over icons and no gradients, and at least one look follows it closely. Another can argue with it, and a light one is welcome if it's good.

The page needs a quiet strip for switching layout and look, and it writes the current choice out in one line the director can copy, such as "layout 2, look 3".

## How much of it works

Enough to feel like a program. Clicking an object in the tree selects it, outlines it in the viewport and fills the inspector. Tabs switch. Q, W, E and R change the highlighted tool. Ctrl+K opens a command palette listing commands such as `object.set` and `scene.create`. Hovering shows what can be clicked. None of it has to change real data.

## What it must not look like

The `editor` page has the list of what marks a screen nobody designed. The short version is no glow, no glass, no gradients, no icon soup and no purple fading to blue. Use fonts that are already on Windows 11, such as Segoe UI Variable, Bahnschrift and Cascadia Code, so the page works offline.

## How we'll know it's right

The head opens the page in a browser at 1920 by 1080 and at 1366 by 768, tries every layout with every look, and checks the console is clean. A screenshot of each look goes in `prototypes/editor/shots`. Then the head says which layout and which look they'd choose and why, in a sentence or two each. The director chooses from the page itself.

## Whose files

Everything under `prototypes/editor` belongs to this job. Nothing else changes. Foundation is building in `engine` and `tests` on the same branch at the same time, so commits go in by named path.
