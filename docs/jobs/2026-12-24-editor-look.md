# The editor's look, as a prototype

The design says mockups of the editor come before any of its UI is built. This job makes that prototype as a web page. Nothing from it ships. It exists so the look can be settled while changing it costs nothing.

## Where this stands

The first attempt was three layouts and three looks to choose between. The director saw it while it was being built and turned it down: bland, no taste, and closer to a tool from the early 2000s than to anything made now. A set of safe options isn't wanted either. The ask is for one design with the kind of taste Apple's apps have, done properly.

So the brief has changed. Make one design, and finish it.

## What the page is

One web page that opens straight from disk, `prototypes/editor/index.html`, with no build step and nothing fetched from the network when it's viewed. It shows the whole editor frame as it might be on a 1920 by 1080 screen and scales down to fit a smaller window.

The frame holds what section 10 of the design lists: a 3D viewport, a scene tree, an inspector, a content browser with thumbnails, a timeline and a console, the tools, and an activity panel showing which maker changed what. The viewport shows the candle-lit front room from Zombies2, which is at `C:\Users\va495\Documents\Unreal Projects\Zombies2\docs\log\2026-12-23-front-room\light-2-vigil-start.png`. Copy it into the prototype's folder. That project is read-only for us.

Fill it with things that look real: a room with a lamp, a door and a table, and a lamp with a transform and a light of 450 lumens. Several makers are at work at once, since that is the thing no other editor shows.

## What modern means here

Look before drawing. Find real screenshots of Final Cut Pro, Xcode's inspector, Linear, Figma and Raycast, and work out what they have in common. Then look at Unreal 5 and Blender for what a professional tool has to fit on the screen. The job is the taste of the first group with the capability of the second.

These are what I'd expect to find, and they're a starting point to argue with once you've looked.

Shape. Corners are rounded everywhere, on a small set of radii that repeat: something like 12 pixels for panels, 8 for controls and 6 for the small things inside them. A panel is a surface resting on a backdrop with space round it. Ruled-off boxes sharing borders are the 2000s look.

Depth. Surfaces sit at different heights and it shows, through soft layered shadows and a hairline of light along a top edge. Things that float over the rest, such as the command palette and menus, can be translucent with the background blurred behind them. It's used sparingly, which is what makes it read as quality.

Type. One family does everything: Segoe UI Variable on Windows, and the system font elsewhere. Three sizes at most, with weight doing the work of hierarchy. Numbers in the inspector use tabular figures so columns line up. A monospace face appears only for commands and IDs.

Icons. One set, Phosphor, used with a label wherever the meaning isn't obvious. One weight for ordinary icons and the filled one for whatever is selected or active. The director chose it on 24 December 2026 in place of Lucide, which the first version of this page named. Copy the icons you need into the page as SVG, so it still opens offline.

Colour. Dark first, with a light mode finished to the same standard. One accent colour, and each use of colour means something: this is selected, this is that maker.

Motion. Nothing snaps. A hover eases in, a press answers, the selection outline draws itself, a panel opens with a short spring, and the command palette arrives. The activity panel shows changes landing as they happen, and the timeline's playhead moves. Keep each movement between about 150 and 250 milliseconds, and honour the system's reduced-motion setting.

Hierarchy. The viewport is the reason the program exists, and it gets the room. Everything else is quiet until it's needed. Tools sit in small floating groups, and related controls are joined into one segmented control.

There are two ways to get this wrong. One is the old tool look: hard corners, bevels, grey on grey, rows of tiny icons. The other is the look of something generated: neon gradients, glow on everything, purple fading into blue, glass on every surface. If a screen has either, it goes back.

## What the director can change

A switch between dark and light, and a small choice of accent colours. One layout, with panels that collapse, and a key that hides everything but the viewport.

## How much of it works

Enough to feel like a program. Clicking an object in the tree selects it, outlines it in the viewport and fills the inspector. Tabs switch. Q, W, E and R change the tool. Ctrl+K opens a command palette listing commands such as `object.set` and `scene.create`, and typing filters it. None of it has to change real data.

## How we'll know it's right

The head opens it in a browser at 1920 by 1080 and at 1366 by 768, in both modes, uses everything on it, and checks the console is clean. Screenshots of both modes go in `prototypes/editor/shots`.

Then the head asks the question that matters: put beside one of Apple's own pro apps, would this look as if it belonged? If the honest answer is no, it isn't finished, and the report says what's still off.

## Whose files

Everything under `prototypes/editor` belongs to this job, and the first attempt there can be thrown away. Nothing else changes. Foundation is building in `engine` and `tests` on the same branch, so commits go in by named path.
