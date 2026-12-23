---
name: how-we-write
description: How everything that isn't code is written on Orrery, including reports, briefs, handbook pages, commit messages, comments and test names. Read it before writing any of those.
---

# How we write

This covers everything written on Orrery that isn't code: reports, briefs, handbook pages, notes in the ledger, commit messages, comments, test names and replies to Alejandro. Write all of it as if it's for somebody on the team. Say what you mean and why, the way you'd tell a colleague at the next desk. If a line sounds like a form being filled in or a rule aimed at a machine, rewrite it.

Most of this page is Alejandro's own writing rules from his studio, with the examples changed to ours.

## Why a first draft sounds like a machine

When you write without a clear thought, your hand fills the space with whatever it has written most often: a heading for each kind of fact, a list under each heading, a neat group of three, a summary of what you've already said. Each of those feels like writing, and none of them tells the reader anything they can use.

If you catch yourself doing it, don't hunt for a different word. Stop and ask what you're trying to tell this person. Answer that out loud, in the words you'd use if they were sitting beside you, and write that down.

## Before you write

Ask who's reading. A head reading your report knows the brief and wants to know what you found. Alejandro knows what he asked for and wants to know whether he has it.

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

Leave out the habits of prompts written for a machine: role lines such as "You are a senior engineer", words in capitals, "you must", "make sure to", template sections, checklists of success criteria, and the same rule written twice. After every addition, read the whole brief again as something said to a person.

## Commits, comments and test names

Somebody will read a commit a year from now, trying to find out why a line exists. The subject says what changed, in sentence case and as an instruction, in 72 characters or fewer, with no full stop and no `fix:` in front. "Update world code" tells them a file changed. "Refuse to put an object under its own child" tells them what the code now does. The reason goes in the body.

A comment says why: an order that matters, a limit, a quirk of Windows or of a library. It never narrates the next line.

A test's name is how a failure explains itself. Say what's being tested, then a plain verb and what somebody would see, in fifteen words or fewer, like `"a door you can't afford stays shut"`. A name that needs a second "and" is two tests. Leave out "verify that", "test that", "correctly" and "works".

## Words and marks that stay out

There are no em dashes anywhere, in prose, comments or examples. Use a full stop, a comma or brackets.

These words stay out as well:

- Brochure words: delve, crucial, robust, seamless, leverage, streamline, elevate, utilize, comprehensive, cutting-edge, journey, game-changer, unlock.
- Promises about the future: long-term, scalable, maintainable, future-proof, ensure, "a solid foundation". Say what a change does today.
- Stock transitions: "Additionally", "Moreover", "In conclusion", "It's worth noting", "That being said", "Importantly", "Ultimately".
- Fake politeness: please, kindly, successfully.
- Filler: really, actually, just, simply, clearly, obviously, easily, key, core.
- Overclaiming: "definitely", "guarantees".
- Vague praise and vague faults, like "polished" and "feels off". Say what you saw.

## Habits that make writing sound generated

Each of these looks fine in a single line, which is how they get through. A page full of them stops sounding like a person wrote it.

- Endings that turn on a contrast, like "X, not Y" or "It's not X, it's Y". Say what the thing is and stop there.
- Balanced pairs, lists of three written for rhythm, slogans and clipped fragments.
- The same reason tacked onto every point in the same shape, whether that's "because", ", so" or "which". Give a reason where somebody needs it to understand.
- Many lines or paragraphs starting the same way. Line up the first words of your paragraphs and change the ones that repeat.
- Vague verbs such as "handles" and "deals with", and the words "correctly", "properly" and "should".
- Colon lead-ins like "The fix:", headings like "Overview" or "Summary", bold lead-ins on bullets, numbered lists for things that aren't steps, a closing line that sums up the section, and a closing offer.
- Brackets and semicolons piling up where em dashes used to be. A sentence that needs two side notes is two sentences.
- Reports, comments, test names or commit messages all built from one template.

## Before you hand it over

Read it as the person who'll receive it, from the top. Where you skim, something is padding. Where you stop and reread, something is missing or muddled. Check names and numbers against the real thing. Then imagine saying it to them face to face, and change whatever you'd be embarrassed to say aloud.

A handbook page, a plan or a brief gets more than that. Search it for the words and habits above. Count the reason joins. Then have somebody who didn't write it read it before Alejandro does, and tell him which of these you ran.
