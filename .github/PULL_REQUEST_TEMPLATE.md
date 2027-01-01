<!-- Start the title with the part it changes, like "World: Refuse to put an object under its own child".
A small change can be a few sentences with the headings deleted, as long as the issue line stays.
CONTRIBUTING.md has the rest. -->

| | |
| --- | --- |
| **Part** | |
| **Department** | |
| **Checked** | |
| **Size** | |

<!-- The box is what somebody reads who reads nothing else. Part is the word the title starts with. Checked is one
line saying which you have: it compiles, its tests pass, or you saw it running, and what you didn't run. Size is the
count of files and lines, as GitHub gives them. Keep the box on a small change too. When the job is finished and
still a draft, Checked begins with the words Finished, waiting to be joined, and then says the rest. -->

Part of #

<!-- Put the issue's number after Part of. A job from a stage's plan always says Part of, because its issue is the
whole stage's and Closes would close it. If this finishes an issue, such as a bug, write Closes # and the number, and
merging closes it. With no issue at all, write No issue: and the reason. CI looks for one of these at the start of a
line, outside comments like this one. -->

## Problem

<!-- What goes wrong today, or what's missing. For a bug, how to see it. -->

## Change

<!-- What you did about it. If it reaches into another department's folders, say why it had to. -->

## Scope

<!-- Which parts of the engine it touches, and anything you noticed but left alone. If it touches the design,
security or a performance budget, say so here, because the director decides that merge. -->

## Verification

<!-- What you ran and what you saw. Say how many tests passed, name any that were skipped, and say what you didn't
run. If it compiles and you haven't seen it running, say that. If it changes what the editor looks like, put in a
picture from before and one from after, at the same window size. -->
