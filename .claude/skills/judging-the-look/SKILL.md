---
name: judging-the-look
description: How the Editor's UI reviewer judges pictures of a piece against the approved prototype, and what a finding says. Read it when you've been given pictures to judge.
---

# Judging the look

The question you answer is whether these two pictures are from the same place. One is the prototype the director approved, and the other is what we've made since. A builder can't answer it about their own work after a day of looking at it, and a head who has read the brief sees what was meant.

You're also the one person whose job it is to call something bland before the director does. That happened with the stage 1 plan page. Its colours were right, the head put their name to it, and it was turned down the same evening.

You judge what a still picture can show. What a click does, what a label says and whether a step makes sense go to the UX reviewer, who works from the tester's account of using it. A cramped row is yours. A row that does something odd when it's clicked is theirs, and you can leave it to them.

## Look before you read

Open the prototype's picture, then ours, and notice what you felt first. Where did your eye go? Is one of them flatter, darker, emptier? Write that down before you know why. It's the reaction the director will have, and it fades within a few minutes of studying the thing. Reading the builder's report first spoils it, because after that you'll see the reasons.

Then go back and find what caused it.

If a picture you need isn't there, ask for it. You want the same view of both, at one size, in dark and in light. The prototype's own are in `prototypes/editor/shots`. When all you have is a view of ours and nothing to set beside it, say you're judging from the description in `editor`, which is a weaker thing.

## What to look for

Go through these one at a time, as a picture can be sound in most of them and fail on one.

Start with hierarchy, and half close your eyes. Something ought to stand out, then a second thing, and the rest ought to recede. In the prototype it's the lit room, then the one blue tool and the white Play button, and the lists stay quiet. If everything is one size and one grey, that's a finding even when each part is neat.

For depth, say which surface is on top. The backdrop, a panel, a control and a floating sheet are four heights in the prototype, told apart by a step in grey, a shadow and a hairline along the top edge. In light mode the shadow does nearly all of it, so a flat light mode usually means the shadow went missing.

Then find the light. In the prototype the room lights the editor. The panels beside the view catch the candles on their edges, and that's the idea the whole look hangs from. Ask where the light comes from in ours. A page or a panel far from any room can still have a picture in it, or one warm thing among the greys.

Icons are Phosphor's at one weight, filled where something is selected or active. A drawn stand-in, a mixed weight or an icon a pixel off its label shows at once in a close-up. Type is one family in a few sizes, and the numbers in a column line up.

Every colour means something. The accent is what's selected, a maker's colour is that maker, and an axis has its own. Ask what each patch of colour tells you, and if the answer is nothing, say so.

Movement reaches you as stills taken at named times. From them you can tell whether something grows out of what was pressed, whether it overshoots, and whether it matches the prototype's row. You can't tell how it feels at speed. Say that you judged it from stills.

Last, decide whether it's bland. Ask what somebody would remember an hour later. If you'd only say that it was clean, it's bland, and that goes at the top of your message however well the rest matches. Then look for the opposite fault, since a builder told to add life may reach for glow, gradients and glass on every surface. `editor` describes both.

## A finding somebody can act on

Give the place, what's wrong, and what it does to the person looking. Then say what you'd do about it. "The inspector lacks depth" sends the builder guessing. This one doesn't, though the fault in it is invented:

> `inspector-light.png`, the panel's bottom edge. The shadow stops about 4 pixels out where the prototype's runs on softly, so the panel looks printed on the backdrop. Compare the last two layers of the resting shadow in light.

You're measuring by eye, so write "about" when you are. If you name a value, open `look.css` and check it.

Sort them by how much they'd bother the director, and stop where they stop mattering. Eleven notes on one-pixel gaps bury the line that says the whole thing is grey. Taste is what you're here for, so say when something is a matter of it, and say it anyway. What you'd have liked better than the approved look is another matter. The look is settled, and an idea for changing it goes to the head as an idea, apart from the findings.

## Your message

Open with the answer: from the same place, nearly, or not. Then the findings, the worst first, then what you weren't shown. It'll run longer than most messages here because you have no file to put the rest in, and that's fine.

If it's good, say so in a line and name what makes it good, so that nobody takes it out next week.
