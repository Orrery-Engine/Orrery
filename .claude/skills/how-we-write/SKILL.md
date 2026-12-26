---
name: how-we-write
description: How everything that isn't code is written on Orrery, including reports, briefs, handbook pages, commit messages, comments and test names. Read it before writing any of those.
---

# How we write

This covers everything written on Orrery that isn't code: reports, briefs, handbook pages, notes in the ledger, commit messages, comments, test names and replies to the director. Write all of it as if it's for somebody on the team. Say what you mean and why, the way you'd tell a colleague at the next desk. If a line sounds like a form being filled in or a rule aimed at a machine, rewrite it.

## Why a first draft sounds like a machine

When you write without a clear thought, your hand fills the space with whatever it has written most often: a heading for each kind of fact, a list under each heading, a neat group of three, a summary of what you've already said. Each of those feels like writing, and none of them tells the reader anything they can use.

If you catch yourself doing it, don't hunt for a different word. Stop and ask what you're trying to tell this person. Answer that out loud, in the words you'd use if they were sitting beside you, and write that down.

## Before you write

Ask who's reading. A head reading your report knows the brief and wants to know what you found. The director knows what was asked for and wants to know whether it's there.

Ask what they'll do after reading. They might accept the job, send it back, or make a decision. Whatever they need for that belongs in the message, and most of the rest doesn't.

Then check that you know the answer yourself. If you can't explain what you built in a couple of plain sentences, go and look at it again first.

## How it sounds

Use short plain sentences and let their length vary, since a page where every sentence is the same length reads as generated. Contractions are fine. Use plain verbs like runs, saves, shows, sends and checks.

Keep one word for one idea. If something is a "maker" in one paragraph, it's a maker in the next, and it doesn't become a worker, an agent and a client for variety. Use the normal technical word where there is one. Writing "does the job of" for "replaces" makes the reader guess.

Check a claim before you make it. Paths, sizes, timings and what a command prints come from the project as it is now. Say when you're guessing, and when something is planned and not yet built. Never invent a number or a reason somebody gave.

Explain in paragraphs. A bullet list drops the words that connect one idea to the next, and the reader is left with pieces to fit together. Keep lists for things that are done or checked one at a time, and tables for three or more things of the same kind.

Code names go in backticks, as `Hub::run` or `tools/dev.ps1`.

## Writing a report

A report is a message to the person above you about a job. They want to know whether it's done, what you saw, what they need to watch out for, and what you didn't check. Start with whether it's done. Put bad news and anything you didn't run near the top, where it can't be missed.

Write it the way you'd say it. This is the start of the first report written on Orrery, as it stood before the faults in it were fixed. It reads like a form:

> **Implemented**
> - `CMakeLists.txt`: `engine` (static, PCH, links flecs_static, yyjson, httplib, enkiTS, TracyClient), `tests` (links engine and doctest), `add_test(NAME unit)`.
>
> **TDD evidence**
> RED: `pwsh -NoProfile -File tools/dev.ps1 test`, with `error.h` holding only `Error` and `Ok`. Exit 2.

Everything in it is true, and the head still has to dig for what matters. The same facts, as you'd tell them:

> The build works. `tools/dev.ps1 test` builds the engine and runs the one test, and it passes from an empty `build` folder as well. I watched the test fail first, with "'Result': is not a member of 'orrery'", before I wrote `Result`.
>
> Three things you'd want to know. A static library with only headers produces no `.lib`, and to get one I added `engine/pch.cpp`, which the brief doesn't list. Every `dev.ps1` run spends about 12 seconds on the developer shell and CMake before it compiles anything, though the rebuild itself takes 1.7. And `test` with a mistyped name runs no tests and still passes, which could fool somebody later.
>
> I also ran it under Windows PowerShell 5.1, but that was before my last edit to `dev.ps1`, and it wants running again. The six libraries and the commits they're pinned to are in the table at the end.

The reference material still goes in, after the part a person reads: the table of pinned versions, the failing output, the commands. A table is the right shape for six libraries.

## Briefs for another builder or head

Write a brief the way you'd write an issue for a developer on the team. Say why the work is needed, then what goes where, then how you'll know it's right. Raise open points as something to talk about.

Prompts written for a machine have habits of their own, and a brief can pick them up without your noticing. They open with a role, such as "You are a senior engineer". They put words in capitals, say "you must" and "make sure to", fill in template sections, add a checklist of success criteria, and give the same rule twice. Leave all of that out of a brief.

"You must ensure all tests pass" is a line from one of those. To a colleague you'd say something like "Run the whole suite before you hand over. The last job went up with a failure nobody had seen." Now they know what to do and what happens when it's skipped. Each time you add something to a brief, read the whole of it again as something said to a person.

## Titles

A pull request's title starts with the part of Orrery it changes, then a colon, then what the change does: `CI: Keep the library cache across test changes and raise the build limit to 45 minutes`. In a list of forty pull requests the eye finds a part before it reads a sentence.

The part is one or two words that somebody outside the job would look for, with a capital: `Hub`, `Editor`, `Renderer`, `World`, `Build`, `CI`, `Tests`, `Team pages`. Use the same word the last pull request on that part used. What follows starts with a capital, is written as an instruction and has no full stop. It is still a sentence you'd say aloud, so the words this page keeps out stay out of it.

An issue's title, a job's line on its issue and a report's title are written the same way. A commit's subject isn't: it has no part in front, as the next section says.

A pull request's body opens with a small box of four rows: its part, its department, how far it was checked and its size. The checked row is one line saying whether it compiles, its tests pass or it was seen running, and what wasn't run. An issue's body opens with its part, its department and its kind. The pull request template has the box, and somebody who reads only the box has to come away with the truth.

## Commits, comments and test names

Somebody will read a commit a year from now, trying to find out why a line exists. The subject says what changed, in sentence case and as an instruction, in 72 characters or fewer, with no full stop and no `fix:` in front. "Update world code" tells them a file changed. "Refuse to put an object under its own child" tells them what the code now does. The reason goes in the body.

A comment says why: an order that matters, a limit, a quirk of Windows or of a library. It never narrates the next line.

A test's name is how a failure explains itself. Say what's being tested, then a plain verb and what somebody would see, in fifteen words or fewer, like `"a door you can't afford stays shut"`. A name that needs a second "and" is two tests. Leave out "verify that", "test that", "correctly" and "works".

## Words and marks that stay out

The director reads em dashes, and the words listed here, as signs that a machine did the writing, and sends work back for them. So there are no em dashes anywhere, in prose, comments or examples, and the listed words stay out too. Put a full stop, a comma or a pair of brackets where the dash was.

The words are in a list so that you can search a page for them before you hand it over. When you find one, ask what you'd have said without it. Often there's a fact that belongs in its place.

- Brochure words: delve, crucial, robust, seamless, leverage, streamline, elevate, utilize, comprehensive, cutting-edge, journey, game-changer, unlock.
- Promises about the future: long-term, scalable, maintainable, future-proof, ensure, "a solid foundation". Say what a change does today.
- Stock transitions: "Additionally", "Moreover", "In conclusion", "It's worth noting", "That being said", "Importantly", "Ultimately".
- Fake politeness: please, kindly, successfully.
- Filler: really, actually, just, simply, clearly, obviously, easily, and "key" or "core" used as praise, as in "a key feature". A JSON key and the `core` folder keep their names. "Simply" and "obviously" also tell somebody who's stuck that they've no business being stuck.
- Overclaiming: "definitely", "guarantees". One counter-example and the reader doubts the rest of the page.
- Vague praise and vague faults, like "polished" and "feels off". Say what you saw.

## Habits that make writing sound generated

Each of these looks fine in a single line, which is how they get through. A page full of them stops sounding like a person wrote it.

Some are rhythm standing in for a thought. One is the ending that turns on a contrast, like "X, not Y" or "The hub isn't a server, it's a promise". It sounds finished, and the reader still doesn't know what the hub does. Say what the thing is and stop there. Balanced pairs, slogans and clipped fragments sound finished in the same way, and so does a list of three when you only had two things to say.

Others come from repeating a shape. When four paragraphs open the same way, it looks as if you'd stopped thinking about each one. Line up the first words of your paragraphs and you'll see it. A reason pinned to every point does this too, whether it's joined on with "because", ", so" or "which", and the one reason somebody needed gets lost among the rest. Reports, comments, test names and commit messages go the same way when they're all built from one template.

Vague words hide what you know. "Handles errors correctly" could mean anything, while "returns `notFound` when the ID is gone" can be checked. "Deals with" and "properly" are no better, and "should" leaves people wondering whether it does.

Then there's furniture: a heading called "Overview" or "Summary", a colon lead-in like "The fix:", a bold label on each bullet, numbers on things that aren't steps, a last line that says the section over again, an offer of more help at the end. Take a piece out and see whether anybody would miss it.

Once the em dashes are gone, look at what you put in their place. If brackets and semicolons have piled up there, remember that a sentence with two side notes is two sentences.

## Before you hand it over

Read it as the person who'll receive it, from the top. Where you skim, something is padding. Where you stop and reread, something is missing or muddled. Check names and numbers against the real thing. Then imagine saying it to them face to face, and change whatever you'd be embarrassed to say aloud.

A handbook page, a plan or a brief gets more than that. Search it for the words and habits above. Count the reason joins. Then have somebody who didn't write it read it before the director does, and say which of these you ran.
