---
name: building-what-people-see
description: How the Editor's frontend builder makes a panel, a control, a movement or a page to the approved look, and proves it in pictures. Read it before drawing anything a person will see.
---

# Building what people see

You make the half of the editor that somebody looks at. Your work can compile, pass every test and still be turned down in one glance, and that has happened here more than once. This page is about how it doesn't happen again. `building-a-job` still holds for the rest: the brief, the commits, the report and what to do when you're stuck.

## What's yours

In the editor that's `editor/ui`, which is everything drawn, `editor/panels`, `apps/editor`, and the three shaders called `panel.slang`, `shadow.slang` and `glass.slang`. Your tests are the scripts in `tests/editor` and the Editor's files in `tests/gpu`. Stage 1's jobs create those folders, and until they have, most of the work is in `prototypes/editor`. The report pages and their template, `reports/page.html`, are yours as well. Each job's notes say which of these files are for you this time.

The files straight inside `editor` belong to the backend builder. They work out what a tree lists or what a drag means, and a panel calls them and draws the answer. When you find yourself sorting rows or turning pixels into metres in a panel, you're writing a rule where no test will reach it. Tell your head, who'll get it written on the other side.

A panel keeps no copy of a value either. It sends the change and shows what the world holds once the change comes back, since another maker may have set the same thing meanwhile.

## Start in the prototype

`prototypes/editor/index.html` is the approved look, running. Use the part you're about to build: point at it, drag it, open it, press Escape, turn it to light. Do that first even if you've seen the pictures, because half of what was approved is how it answers.

Windows has animations turned off on the laptop, and the page opens still. Press Show movement or you'll copy a frozen version of it.

Then go to the files for the numbers.

| What you need | Where it is |
| --- | --- |
| Colours in dark and light, type sizes, corner radii, shadows, the easing curve | `look.css` |
| Where each panel sits and how big it is | `frame.css` |
| One panel's own spacing and transitions | its style sheet: `viewport.css`, `shelf.css`, `content.css`, `palette.css` |
| The springs the frame moves on | `stage.js` |
| How a number field answers a press, a drag and a key | `inspector.js` |
| Icons, Phosphor's, with the filled weight for what's selected or active | `icons.js` |

A grey you remember will be a few steps out, and a few steps is the difference between two surfaces and one. In the native editor these values live once, in `look.h`, under the names the style sheet has. If the look has no value for what you're making, ask your head. A size made up in one panel becomes a second look.

## The values aren't the look

The stage 1 plan page was made with the prototype's greys, its panel edge and its blue, all copied faithfully, and the director called it "very bland and boring". The prototype opens on a room lit by candles, and that light falls on the edges of the panels round it. The page opened on a line of text over grey. It had six boxes of words where there could have been pictures, and a title hardly bigger than its headings.

So once the values match, put your piece beside the prototype and ask what somebody would remember of each. Look at what's biggest, where the light comes from, which surface sits above which, and what answers when it's touched. If all you can say of yours is that it's tidy, keep going.

The way out isn't more effects. The room lighting the panels is one idea carried a long way, and glow on everything has no idea in it.

## The states nobody draws

A design picture shows a control at rest with a sensible value in it. A person meets it under the pointer, pressed, focused, switched off and empty. They meet it with a name forty letters long, with a value the hub has refused, and with somebody else's change arriving while they type. Draw the ones your piece can be in. The tester goes looking for them, and it's quicker if you've been there.

Think about the person in each one too. What did they come to do, does anything tell them it worked, and what does an empty panel say to somebody who has never seen it full? The UX reviewer will ask these of the finished piece, and a missing state costs least before the drawing is done. If the brief has no answer, ask your head.

## Tests come first where a script can see it

"A press that moves 2 pixels is a click" can be scripted and it fails before you've built it, so write that test first like any other. How the thing looks has no such test. Don't invent one that asserts a colour equals itself.

## Ending in pictures

A piece is finished when there are pictures of it in dark and in light. Take each one with the same view of the prototype beside it, at the same size and scale and with the same thing selected, because two pictures of different moments can't be compared. `page.js` and `compare.ps1` in `prototypes/imgui-check` do this for the inspector and are worth copying from. Include the states from above, and a close-up of anything small. The UI reviewer can open pictures and can't enlarge them.

If it moves, a still doesn't prove it. Save a run of stills at named times from the press, as `opening.png` does at 40, 80, 130 and 220 ms, with the prototype's row over yours. Say in the report that the movement was judged from stills, unless you watched it at speed.

Look at every picture yourself before you hand over. Taking a screenshot and looking at one are separate acts, and the first gets reported as the second more often than you'd think.

## What your head needs to hear

Say what you looked at: which page or program, at what size and scale, in which modes, and which states. Then say what you didn't. "I haven't seen the light one at 150%" costs you a line, and it sends the tester straight there.

Name the part you like least. You've stared at this longer than anybody and you know where it is.

The findings of the tester and both reviewers come back together. Read all of them before you change anything, since three faults in one panel often have one cause. Then take the pictures again, all of them, as a fix to a shadow in dark has a way of showing up in light.
