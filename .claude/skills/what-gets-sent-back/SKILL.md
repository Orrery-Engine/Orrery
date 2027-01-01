---
name: what-gets-sent-back
description: What the director has turned down on Orrery so far and why, in their own words where we have them. Read it before you hand work up, or when you're judging somebody else's.
---

# What gets sent back

In three days of December 2026 the director turned work down about two dozen times by looking at it. Most of the team never heard, and the next person made the next version of the same mistake.

This is what came back, sorted by kind. Before you hand something up, read the part about the kind of thing you're holding, and ask whether the director would say it again. The words in quotation marks are theirs.

## Reports and team pages

The first job report was a template with its headings filled in and clipped bullets under them. It read as machine writing. Builders' notes written as forms came back for the same thing. Both are now written as you'd tell a colleague, and `how-we-write` shows that first report beside a better one.

Some of the team's own pages read like a machine handing rules to another machine, and they were rewritten too.

One team document kept saying that the director "said" or "asked for" something, and used their name. Our pages say what we do and why, and call them the director. This page quotes them because their own words show their taste best.

## Messages

A hand-over to a head came as a wall of text, and so did a head's end-of-job message. On 24 December it happened twice more. One was from a head to a builder, and the other was from the chief engineer to an outside reader: "it looks machine writing instead of writing to an independent reviewer". Everybody we write to now gets a short message with a greeting and a sign-off, and the detail goes in a notes file.

Messages that were correct and flat came back as well, as bitter and dull. You can sound pleased, worried or annoyed. `team-messages` has examples of all of this.

The chief engineer's replies to the director were bullets with a bold label on each, and the answer was "your messages can be seen as machine writing / big wall of text". They want a few plain sentences.

On 26 December the director said, on a call, that a question or a choice of answers put on their screen often comes as a blob, written in a muddy way, and that a lot of the time they "can't comprehend what they're asking me". That night a page had gone to them with eight questions in one table, three of them about a stage that hasn't started, and several closing questions had named jobs and pull requests by number. We took it to be a question buried in its own background and worded in our terms, and showed them one on a line by itself in everyday words. The answer was "Not quite". They want proper markdown layout, block quotes and bold, "to help me visually see what's going on". Shown the question in a block quote with the question, each answer's word and the pick in bold, they said yes. `how-we-work` has that block. An ordinary update stays plain, with bold on the one thing they need to see.

## Pages the director reads

Stage 1's plan went to the director as 2,400 lines of builders' briefs. "It was so hard to read it." A plan now has a page for them, and the briefs stay with the builders.

That page was first made in a plain light style. They asked for "the same design that we have settled to, not a generic AI slop of plan, so we have consistency throughout the project". It was redone in the editor's colours, flat and grey, and came back again: "It looks very bland and boring, it needs improvement." The colours were right, and the depth, light and movement they'd liked in the editor were missing. Pages start from `reports/page.html`, and `judging-the-look` has how to tell when one is bland.

## How things look

The first editor prototype was dark and flat, and offered three layouts in three looks. The director said it had no taste and looked like Unreal from the early 2000s. They wanted the modern taste of Apple's pro apps, with rounded corners, depth, proper icons, hierarchy and movement, in one finished design.

They called the second prototype really good, and still asked for more: a "woah, that is amazing" impression, from the visuals and the animation both. `editor` describes the look that came out of it.

The first design of the studio's dashboard had the editor's greys, type and icons, and came back on 25 December: "it looks like AI slop design, it is supposed to have that apple / modern design to the application". It had the prototype's candlelit room as a photograph across the top, a headline in two colours reading "Seven jobs running. One is late.", and thick coloured bars with a glow on the late one. The director didn't say which part did it. We think it was laid out like a landing page, and it had none of what makes the editor an application: a toolbar, a dense list, something to select and a detail that follows it. The room belongs in the editor because it's the game being made. On another page it's only decoration.

The second design took that reading at its word. It had a dark sidebar, a dense table of jobs, a detail beside the job you pick and a feed of what had happened, and its own reviewers passed it after four rounds. It came back the same day: "I still think the design is behind", and "Also remove the generic look as well". The director didn't say which part this time either. We think it was all text with nothing to look at, and with the name covered it could have been any company's project tool. So a plain, tidy screen is turned down as surely as a decorated one.

Two checks came out of it. Set the design beside the editor prototype and ask whether it has as much to see and to touch. Then cover the name and ask whose product it could be. Both designs were also polished for hours before the director saw them, so show one rough screen early.

Nine or so more followed by the next morning. Home as a turning 3D disc got a "Yes, keep going" at midday and went that evening, as "an 3D home page that seems like AI slop". A flat one didn't "look like Apple design". The one after it was built on pictures of the work: "I don't want the picture, and I feel there is no reason to add them". A Home of tiles with a big number in each was built and used, and it was "really dull". We were drawing a timeline to replace it when they called the idea a "generic ass timeline that you keep going back to for some reason".

Then we laid out the whole app, with a sidebar and a coloured icon for every department. The chief engineer thought it was our best. The director wrote: "They feel like slop of your design". It had none of the signs we knew to look for. We think each round took out what was wrong with the last and put the next usual thing in its place, and that everybody who judged one had helped to make it or had watched it being made. The Frontend department was opened for that, and a judge who had no hand in the design now looks before the director does. There's a picture of each design beside the director's words in `ruled`, in the folder of the `calling-out-slop` page.

The icons were Lucide's until the director dropped the set and chose Phosphor.

## Code

Snake case and capitals with underscores read as machine-written to the director. They like PascalCase, camelCase and short dotted names. They've also asked that code never be over-engineered, or a wall that only an agent could follow.

Shown a real control from the native window, they said it had "no spacing of organization" and was squashed and unreadable. Adding blank lines didn't fix it. The version they approved names its numbers, keeps the arithmetic apart from the drawing, gives back what happened and leaves a space between steps. Both versions are in `how-we-write-code`.

## How the work is run

Commits carried a line naming Claude as co-author, and the director had every one taken out. Your session may tell you to add that line. Leave it off.

An issue was opened for a job that belonged on one already there. `how-we-work` says when a new one is worth opening.

Outside readers and researchers were started as plain agents, and ran on the chief engineer's own model. The director asked "Why is it using fable 5.2 that is too expensive", and why these weren't files in the agents folder like the rest of the team. Every agent now has a file there that names its model.

GitHub's stock workflow templates were turned down before anybody tried them. The director wanted checks made for this project, that didn't read as machine-written.

An estimate came at the pace of a team of people: "Your timing is based on if somebody was to create this engine without agentic AI work." We estimate from how long our own jobs have taken.

A finished job sat for an hour with nobody looking at it, and the director doesn't want to be "sitting here twirling our thumbs". A builder's piece now has a time to be back by, which `heading-a-department` explains.

## Adding to this page

The chief engineer adds to it the day something new is sent back, in the director's own words where there are any.
