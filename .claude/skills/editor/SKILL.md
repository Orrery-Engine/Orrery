---
name: editor
description: The Editor department, which looks after the editor program, its panels and how the whole application looks and feels to a person. Read it before designing, prototyping or building anything a person sees in the editor.
---

# Editor

The editor is where a person meets Orrery. Agents work through commands, and a person works here: looking at a scene, moving things, changing values, and watching what the makers are doing to the game. This department looks after the editor program, its panels and the look of the whole application.

Until the engine can draw, the department's work is design. It makes prototypes of the editor as web pages, in `prototypes/editor`, so the look can be chosen before any of it is built.

## What we care about

Somebody opening the editor for the first time decides in a few seconds whether it was made with care. The grey default look of a debugging toolkit tells them it wasn't, however much works underneath. The engine in the video that set this project off was praised for one thing before any other: its editor looked designed.

So the look is chosen on purpose. The starting point from the design is dark and flat, with one accent colour, text labels over icons, and no gradients. A prototype can argue with any of those, as long as it says so and shows why.

The editor also has a list it has to pass, in section 10 of the design: click to select with an outline, Q, W, E and R for the tools, F to focus, undo that names each action, a searchable add-component, scene and game views side by side, and a command palette that lists the same commands the agents use. A prototype doesn't have to work, but it has to leave room for all of these.

What makes Orrery's editor different from any other is the makers. Several agents may be changing the scene while a person watches, so who changed what, and when, is part of the screen and gets real space on it.

## Showing it before building it

A rough thing is cheap to change, and people feel free to pull it apart. So the director sees the look while it's rough, picks, and the slow work happens once.

Start with a short proposal: what the person will see, what it's based on, and which parts could be chosen separately, such as the layout and the colours. Then make two or three versions of each part that differ in the idea and not by a few shades, built so any choice joins to any other.

Colour is the exception to "rough". A colour on a flat box tells nobody anything. Each look gets a whole editor frame, with a real picture from a game in the viewport, real-looking names in the tree and real values in the inspector.

Put the versions on one page with a way to switch between them, and have the page write the choice out in a line the director can send back. Say which you'd pick and why. What gets picked stays as picked.

## How to spot a screen nobody designed

Glow, glass and gradients. A border round every panel. Three typefaces. Icons from different sets, or an icon where a word would be clearer. Purple and blue fading into each other. Every control lit up at once, with nothing quieter than anything else. Rounded cards floating on a background. If ours has any of those, somebody was filling space.

A screen somebody did design has a clear order to it. One thing on it is the most important and looks it. Space separates the panels more than lines do. Text is one family in two or three sizes, and numbers line up in columns. Colour means something each time it appears.
