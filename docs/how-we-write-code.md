# How we write Orrery's code

Author: Alejandro Vicente Vasquez
Date: 24 December 2026
Revision: 1

You're writing for whoever changes this next, and they can't ask what you meant. The owner wants code they could read themselves. That means plain, organised, and no bigger than the job.

Each part below gives its reason. When a case isn't covered, work from the reason: ask what would make the next change easy and safe, and do that. A function, a class or a file has to earn its place. Nobody adds one because a rule said to.

This page is the engine's version of the studio's `clean-code` skill and the owner's own code rules. Where they disagree with this page, they win.

## Before you write

Say what the code does in a sentence or two. "The hub takes a command, checks it, applies it, writes the object's file and tells whoever is waiting." If you can't get that sentence out, find out more before you start.

Look for what's already there. The standard library, a library we already use, or a function two folders away may do the job. Then open the file most like the one you're about to write and do it the same way, even where you'd have chosen differently. Two ways of doing one thing means the next person has to guess which to copy.

Check what comes from outside at the place it arrives. A command, a file and a network request can each be missing, huge or the wrong type. Commands are checked in `Commands::apply` and object files in `readObject`. Past that point a value is trusted. A second check deeper in makes a reader wonder how a bad value got that far.

Build what the task asks for and stop. An extra option or a guard against something that can't happen still has to be read and tested by somebody.

## Where things go

The engine is split by topic, one folder each: `core`, `describe`, `world`, `project`, `command`, `hub`, `sim`. Includes point one way, in that order, and `sim` uses `world` and `command`. A file in `world` never includes one from `hub`. When you want to break that, the code is in the wrong folder.

A file is about one thing, and you should be able to say what in a sentence. Past about 300 lines, check whether a second job has crept in. If it has, and you can name it, it gets its own file. A long file with one job stays whole.

Three kinds of code are kept apart, and each has a reason.

- **Rules** are plain functions and structs that need no files, no network and no clock. Validation, applying a command and stepping the simulation are rules. A test runs them in a moment.
- **Edges** touch the outside: the project folder, the HTTP server, `windows.cpp`. They are thin, and they call rules.
- **Data** holds what somebody will tune. A limit or a tuning number is named once, at the top of the file that uses it, with a line saying why it's that value and its unit.

Parts tell each other things through what they return and through events. The hub returns what changed, and the server never looks inside a world. Later the HUD listens to the game, and the game never knows there is a HUD. Either side can then change without the other.

## Names

One word is usually enough. Use two when one would mislead. Wanting three usually means there's a struct you haven't made yet: `record.parent` reads better than `objectParentIdentifier`.

- Spell words out. `component`, never `comp`. In a lambda, `[](const Record& record)`, never `r`.
- Pick the word that says what's in it: `lamp`, `record`, `notice`. `data`, `result` and `temp` only say that something is there.
- Once a thing has a name, use that name everywhere: code, commands, files and docs. The design fixes maker, hub, runner, command, check and capture.
- Types are PascalCase. Everything else is camelCase with no underscores, constants included. A name from a library or the operating system keeps its own spelling.
- No `Manager`, `Handler`, `Helper` or `Util`. Those names say nobody decided what the thing is.

## Functions, classes and templates

Write a function when one of these is true.

- Two places do the same thing and have to change together.
- Something needs one to call: a command, a system, a test.
- A long condition would read better with a name, as in `if (stale)`.
- A function has grown to do two jobs you can name. Move one out when what's left can be followed without opening it.

Otherwise leave the lines where they run. Three lines in place read faster than a jump to another file.

This has been split too far:

```cpp
Result<Id> target(const Command& command) { return Id::parse(command.params["id"].asText()); }
Error missing(Id id) { return {"notFound", "id", id.text(), "", ""}; }

auto id = target(command);
if (!world.has(id.value())) return missing(id.value());
```

Each helper has one caller, and you have to read both before the last two lines make sense. Written where it's used:

```cpp
auto id = Id::parse(command.params["id"].asText());
if (!id.ok()) return id.error();
if (!world.has(id.value())) return Error{"notFound", "id", id.value().text(), "", ""};
```

The same test applies to bigger pieces.

- A class is for state that has to stay consistent between calls, like the hub's worlds and its sequence number. Anything else is a struct and some functions.
- A virtual interface needs a second implementation that exists today.
- A template needs a second type that exists today.
- Store each fact once and work the rest out from it. One `status` beats three flags that every change has to keep in step.

## Comments

A comment says what the code can't: why this order, why this number, why the obvious way didn't work. A comment that repeats the line under it gets deleted.

## Errors

A failure somebody can cause from outside is returned as an `Error` with one of the listed codes. A caller can act on a code. Throw only for a programmer's mistake, such as registering a component under a reserved name.

Handle an error where you can do something useful with it. Otherwise pass it up unchanged. Never swallow one. What a person reads has to say what happened and what they can do next.

## Tests

Run the thing, even when it looks right as you read it. Try the ordinary case, then whatever you thought might go wrong.

Test what a caller would notice: the result, the error code, the file on disk. A test tied to how the code works inside breaks when somebody tidies it. Name the test after what happens, as in `"a later value stands and the earlier maker is told both values"`.

Once a test passes, take your change out and run it again. It should fail. If it still passes, it isn't testing your change.

When you hand over, say what ran, what passed, what failed and what you didn't run.

## Reading it back

Before you hand over, read your code from the top and ask what would break without each line. Where the answer is nothing, delete it. These turn up most often:

- a class that only passes calls along
- an interface or a template with one user
- an option nobody asked for
- a check for something that can't happen, which hides it when it does
- the same fact stored in two places
- a comment that repeats its line
- a file doing two jobs
- a name nobody thought about, such as `handleObjectUpdateProcessManager`

Then say which choices somebody might question, what else you could have done, and why you went this way.
