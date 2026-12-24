---
name: how-we-write-code
description: How Orrery's C++ is written so a person can read and change it. Covers naming, where things go, when a function or a class has earned its place, and how code is laid out on the page. Read it before writing or checking any engine code.
---

# How we write Orrery's code

You're writing for whoever changes this next, and they won't be able to ask you what you meant. The code is meant to be read by a person. That means organised, plain, and no bigger than the job.

Everything on this page comes with its reason. When your case isn't covered, work from the reason. A function, a class or a file is there when the code needs it, and you can say what it needs it for.

## Before you write

Say what the code does in a sentence or two. "The hub takes a command, checks it, applies it, writes the object's file and tells whoever is waiting." When that sentence won't come, you don't know enough yet. Read more or ask.

Then look for what's already there. The standard library, a library we already use, or a function two folders away may do the job. Open the file most like the one you're about to write and follow how it does things, even where you'd have done it differently. With two ways of doing the same thing in the code, the next person has to guess which one to copy.

Layout is the one thing not to copy from an older file. Much of the engine was written before the part below called "Laying it out", and it's still packed tighter than we now want. New functions and new files follow this page. A small fix inside an old function keeps that function's layout, so that the change shows only what you changed.

Think about what comes from outside. A command, a file and a network request can each be missing, enormous or the wrong type. Check them where they arrive: commands in `Commands::apply`, object files in `readObject`. After that the value is trusted. If you check it again further in, a reader starts wondering how a bad value could have got that far.

Build what the brief asks for. An extra option, or a guard against something that can't happen, still has to be read and tested by somebody.

## Names

This part is closer to a rule than the rest of the page.

There's no snake case anywhere, and no capitals with underscores. `MAX_OBJECT_COUNT` is ugly to read and makes code look machine-written. Types are in PascalCase, like `Record` and `Hub`. Everything else is in camelCase, like `tickRate` and `fileLimit`, and that includes constants.

A short word, a dot and another short word read better than one long name. `record.parent`, `hub.notices`, `path.field`, `id.kind()`. When you catch yourself writing `objectParentIdentifier` or `getNoticeListForMaker`, the long name is doing the work of a struct or a namespace that doesn't exist yet. Give the thing a home and the name falls apart into short pieces, such as `notices.take(maker)`. In C++ the dot is for members, and `::` does the same job for namespaces and nested types, as in `platform::now()` and `Field::Kind`. The commands are named the same way: `object.set`, `scene.create`.

One word is usually enough for a name. Use two when one would mislead. Wanting three is the sign described above.

Words are spelled out, even in a one-line lambda. In `[](const Record& record)` you can see what's being handled, where `r` leaves the reader to work it out, and `component` costs nothing over `comp`. Choose the word that says what's in the thing, like `lamp`, `record` or `notice`. `data`, `result` and `temp` only say that something is there.

Once a thing has a name, use that name everywhere: in code, commands, files and docs. The design fixes maker, hub, runner, command, check and capture, and a reader who meets "worker" halfway down a file will think it's something new.

A name that comes from somewhere else keeps its own spelling. `ReadDirectoryChangesW`, `size_t` and doctest's `TEST_CASE` stay as they are, and so does `params`, which is JSON-RPC's own word for what a command carries. Respelling them would hide what they are. We don't write macros of our own.

`Manager`, `Handler`, `Helper` or `Util` on the end of a name usually means the thing hasn't been given a job yet. `Notices` says more than `NoticeManager` does.

## Where things go

The engine is split by topic, with a folder for each: `core`, `describe`, `world`, `project`, `command`, `hub` and `sim`. Includes point one way through that list, and `sim` uses `world` and `command`. A file in `world` never includes one from `hub`. If you find you need it to, the code you're writing belongs in a different folder.

A file is about one thing, and you ought to be able to say what in a sentence. Somewhere past 300 lines, which is our own guess at where to look, check whether a second job has moved in. If it has and you can name it, give it a file. A long file that does one job in order stays whole. Cut into pieces, it becomes several files passing the same five values between them, and that's harder to read than the long one was.

We keep three kinds of code apart. Rules are plain functions and structs that need no files, no network and no clock: checking a value, applying a command, stepping the simulation. A test can run them in a moment, and most of the engine is meant to be rules for that reason. Edges are the parts that touch the outside, like the project folder, the HTTP server and `windows.cpp`. They're kept thin and they call the rules. Then there's data, which is anything somebody will want to tune. A limit or a tuning number is named once, at the top of the file that uses it, with a line giving its unit, what it's for, and why it has that value if there's a reason to give. One that several files share is named in the file for its topic, as the switch further down takes its slide and fade times from `look`.

A bare `150` in the middle of a call tells a reader nothing, and whoever wants to tune it has to find it first. The 2 that halves a width can stay as it is, since nobody will ever tune it. Watch for limits that don't look like one. An array of eight is a limit of eight, and the ninth item writes past its end without a word. Write the code so it has no limit, or name the limit and check it.

A function can mix the three kinds as well. When one works out where something sits, asks the mouse about it and holds the timings too, no test can reach the arithmetic without a window. Move the arithmetic into a plain function and let the edge call it.

Parts tell each other things through what they return and through events. The hub returns what changed, and the server never reaches inside a world to find out. When the HUD arrives it will listen to the game, and no game code will mention the HUD. Each can then be changed alone.

The same goes for a single function. It gives back what happened, and the caller decides what to do about it. One that changes its caller's number through a reference does it where nobody reading the call can see. Something that exists to be changed is different, such as the `World` a command works on, and that's still passed in by reference.

## When to write a function

Write one when two places do the same thing and have to change together, or when something needs one to call, like a command, a system or a test. Arithmetic a test ought to check with exact numbers is a case of that. Write one when a long condition would read better with a name, so the line can say `if (stale)`. And write one when a function has grown to do two jobs you can name: move one out, as long as what's left can be followed without opening it.

If none of those is true, leave the lines where they run. A few lines in place are quicker to read than a jump to another file.

This has been split too far:

```cpp
// The ID a command is about.
Result<Id> target(const Command& command) {
    return Id::parse(command.params["id"].asText());
}


// The error for an ID that no object has.
Error missing(Id id) {
    return {"notFound", "id", id.text(), "", ""};
}


auto id = target(command);
if (!world.has(id.value())) {
    return missing(id.value());
}
```

Each helper has one caller, and you have to read both before the lines at the bottom mean anything. Written where it's used, it comes to this:

```cpp
auto id = Id::parse(command.params["id"].asText());
if (!id.ok()) {
    return id.error();
}

if (!world.has(id.value())) {
    return Error{"notFound", "id", id.value().text(), "", ""};
}
```

The same question applies to bigger things. A class is for state that has to stay consistent between calls, like the hub's worlds and its sequence number, and anything else can be a struct and some functions. A virtual interface or a template earns its place once the second implementation or the second type exists today. Each fact is stored once, with the rest worked out from it. One `status` is easier to keep right than three flags that every change has to update together.

## Laying it out

Code can be right, and well named, and still be a wall. The director turned a piece of ours down for that. Adding blank lines didn't mend it, as most of what made it hard to read was the numbers, the names and the jobs packed in together. So see to the parts above first, then lay out what's left.

A file opens with a line saying what it's about, and its named numbers come next. Somebody who has opened the wrong file finds out on the first line, and somebody who came to tune a number doesn't have to read the code to find it.

Above each function goes a line saying what it is and what it gives back. A reader can then go down the file and stop at the function they came for.

A blank line stands between one step and the next, and two between the top-level pieces of a file, so the bigger break looks bigger. Lines that make up one step stay together. A check sits right under the line it checks, for example, and the blank line comes after it. With a gap after every line, nobody can see where a step stops.

Each line does one thing. The body of an `if` or a loop goes on a line of its own, in braces, even when it's a single `return`. A reader running an eye down the left edge then sees every way out of the function. The braces are there for the next person, who can add a second line without changing what the `if` covers.

No line is longer than 100 characters, so two files fit side by side on a screen. When a function's parameters don't fit in that, they go one to a line. Each can then be read, and changed, on its own line.

Give a value a name when you'll read it again, or when the line would otherwise do three things at once. A call that measures a word, centres it and mixes its colour has to be taken apart in the reader's head. With `left` and `colour` worked out on the lines above, the call says what it draws. A value that's read once on a line that's already plain can stay where it's used.

## The same code before and after

This is the switch on the Lamp's panel that picks Point, Spot or Sun. The first version is the one the director turned down.

```cpp
void controls::segments(const Pen& pen, const char* name, const Box& box, std::span<const char* const> choices, int& chosen) {
    ImGui::PushID(name);
    field(pen, box);
    auto count = float(choices.size());
    float wide = (box.w - 4 - 2 * (count - 1)) / count;
    auto choice = [&](float index) { return Box{box.x + 2 + index * (wide + 2), box.y + 2, wide, box.h - 4}; };
    // Every choice is asked before anything is drawn, as the thumb lies under their words.
    bool lit[8]{};
    for (int index = 0; index < int(choices.size()); index++) {
        if (press(pen, choices[index], choice(float(index)))) chosen = index;
        lit[index] = ImGui::IsItemHovered();
    }
    auto thumb = choice(motion::ease(ImGui::GetID("thumb"), float(chosen), 200, motion::quick));
    shadow::draw(pen, thumb, look::tight, pen.look.thumbShadow);
    pen.fill(thumb, look::tight, pen.look.thumb);
    for (int index = 0; index < int(choices.size()); index++) {
        ImGui::PushID(index);
        auto place = choice(float(index));
        float bright = motion::ease(ImGui::GetID("bright"), index == chosen || lit[index], 150);
        text::draw(pen, body, place.x + (wide - text::width(body, choices[index])) / 2, place.y + 3, 18, mix(pen.look.dim, pen.look.ink, bright), choices[index]);
        ImGui::PopID();
    }
    ImGui::PopID();
}
```

`200`, `150`, `3` and `18` don't say what they are. `lit[8]` breaks with a ninth choice, and nothing tells you. `chosen` belongs to the caller and gets changed in the middle of a loop. Working out where a choice sits, asking the mouse and drawing are all in one function, and `lit` and `wide` make you go back to see what they hold.

The director approved this one. It's the whole file, apart from its includes, and it hasn't gone into the prototype yet.

```cpp
// controls/segments.cpp
// A row of choices with one picked, such as Point, Spot and Sun.

// Pixels between two choices, and between a choice and the edge of the row.
constexpr float gap = 2;

// Pixels from the top of a choice to its word, and the height of that word's line.
constexpr float drop = 3;
constexpr float line = 18;


// Where a choice sits in the row. The index can fall between two, for the thumb on its way.
Box segments::place(const Box& row, int count, float index) {
    float width = (row.w - gap * (count + 1)) / count;

    return {row.x + gap + index * (width + gap), row.y + gap, width, row.h - 2 * gap};
}


// Draws the row and gives back the choice pressed this frame, if there was one.
std::optional<int> segments::draw(
    const Pen& pen,
    const char* name,
    const Box& row,
    std::span<const char* const> choices,
    int picked
) {
    ImGui::PushID(name);
    int count = int(choices.size());

    field(pen, row);

    // Every choice is asked before anything is drawn, as the thumb lies under their words.
    std::optional<int> pressed;
    std::optional<int> hovered;

    for (int index = 0; index < count; index++) {
        if (press(pen, choices[index], place(row, count, float(index)))) {
            pressed = index;
        }

        if (ImGui::IsItemHovered()) {
            hovered = index;
        }
    }

    float sliding = motion::ease(ImGui::GetID("thumb"), float(picked), look::slide, motion::quick);
    Box thumb = place(row, count, sliding);

    shadow::draw(pen, thumb, look::tight, pen.look.thumbShadow);
    pen.fill(thumb, look::tight, pen.look.thumb);

    for (int index = 0; index < count; index++) {
        ImGui::PushID(index);

        Box box = place(row, count, float(index));
        bool bright = index == picked || index == hovered;
        float brightness = motion::ease(ImGui::GetID("bright"), bright, look::fade);

        float left = box.x + (box.w - text::width(body, choices[index])) / 2;
        ImU32 colour = mix(pen.look.dim, pen.look.ink, brightness);

        text::draw(pen, body, left, box.y + drop, line, colour, choices[index]);

        ImGui::PopID();
    }

    ImGui::PopID();
    return pressed;
}
```

`place` is arithmetic and nothing else, so a test can give it a row and check the box that comes back. `draw` is the edge, and it calls `place` for each choice and for the thumb. The two timings come from `look`, where other controls can share them.

`hovered` replaces the array. The mouse is over one choice at most, and once that's what the code stores, there's no eight to run out of.

`draw` no longer changes the caller's value. It gives back the choice that was pressed, and the change happens where a reader of the panel can see it:

```cpp
if (auto kind = segments::draw(pen, "kind", row, kinds, lamp.kind)) {
    lamp.kind = *kind;
}
```

The comment inside `draw` was in the first version too. It gives the reason for an order that somebody tidying up would otherwise change.

## An example that can fail

This is how deleting an object reads. It's `destroy` from `engine/command/command.cpp`, laid out the way this page asks. The file itself keeps its older layout until the engine's code is laid out again.

```cpp
// Deletes an object and everything below it. Gives back what went and the commands that undo it.
static Result<Applied> destroy(
    World& world,
    const Json& params,
    Random&,
    const Migrations& migrations
) {
    auto id = existing(world, params, "id");
    if (!id.ok()) {
        return id.error();
    }

    // Every object is taken before any is destroyed, as take can refuse.
    auto going = below(world, id.value());
    going.push_back(id.value());

    std::vector<Record> records;

    for (auto each : going) {
        auto record = take(world, each, migrations);
        if (!record.ok()) {
            return record.error();
        }

        records.push_back(std::move(record.value()));
    }

    Applied applied;
    applied.erased = world.destroy(id.value());

    Json::List deleted;

    for (auto each : applied.erased) {
        deleted.push_back(each.text());
        applied.touched.push_back({each, ""});
    }

    applied.result["deleted"] = std::move(deleted);

    for (const auto& record : ordered(std::move(records))) {
        applied.inverse.push_back(recreate(record));
    }

    return applied;
}
```

The steps come in the order you'd explain them to somebody: find the object, keep a record of everything that's about to go, then delete and say what happened. Everything that can fail comes first and returns straight away with an error the caller can act on, and nothing in the world changes until all of it has passed.

The comment inside the function is there for the order. Destroying first and taking the records afterwards would look the same to a reader, and a `take` that refused halfway would leave the world with a hole in it and no way to undo.

`going` and `records` have names, being read more than once. `each` is the loop's word when no better one is free. The records go through `ordered` on their way into the inverse, as an undo has to create parents before their children.

`existing`, `below` and `recreate` are functions for different reasons. Every method that takes an ID starts with the same parse and the same `notFound`, so `existing` has six callers and they have to change together. `below` and `recreate` have plain names that let this function be read without opening them.

## Comments

A comment says what the code can't: why this order, why this number, why the obvious way didn't work. One that repeats the line under it gets deleted.

The line at the top of a file and the line above a function have a different job. They say what the thing is, for somebody deciding whether to read on. Inside a function, a comment only ever says why.

## When something goes wrong

A failure that somebody outside can cause comes back as an `Error` with one of the listed codes, and a caller can act on a code. Throwing is kept for a programmer's mistake, such as registering a component under a reserved name.

Deal with an error where you can do something useful about it, and pass it up unchanged everywhere else. An error that's caught and dropped hides the failure from whoever could have fixed it. Whatever a person ends up reading has to tell them what happened and what they can do next, as "No object has that ID. It may have been deleted." does.

## Tests

Run the thing, even when it looks right as you read it. Try the ordinary case, then whatever you thought might go wrong.

Test what a caller would notice, which is the result, the error code and the file on disk. A test that depends on how the code works inside breaks when somebody tidies it, although nothing changed for anyone using it. Name the test after what happens, like `"a later value stands and the earlier maker is told both values"`, and a failure explains itself.

Once a test passes, take your change out and run it again. It ought to fail. If it still passes, it isn't testing your change. Then put the change back.

When you hand over, say what ran, what passed, what failed and what you didn't run.

## Reading it back

Before you hand over, read your code from the top and ask what would break without each line. Where the answer is nothing, delete it. A read like that usually finds the same few things.

Start with what could go. A class that only passes calls along has to be read by everybody who comes this way, and so does an interface or a template with one user, or an option nobody asked for. Nothing would break without them. A check for something that can't happen is worse, since it hides the thing on the day it does. A comment that repeats its line is one more thing to change with the line, and sooner or later somebody won't.

Next, look for what will catch the person after you. When the same fact is stored in two places, one of them ends up out of date. A bare number has to be found before it can be tuned. An array of eight is a limit nothing mentions, and the ninth item writes past its end. And a function that changes its caller's value does it where nobody reading the call can see, so give the value back where you can.

Last, step back and look at the shape. A file doing two jobs makes people hunt, and so does one holding eleven things, as ours with every control in it did. With three kinds of code in one function, no test can reach the arithmetic alone. Lines squashed together, with two things on one or no gap between steps, are part of what got the switch turned down. And a name like `handleObjectUpdateProcessManager` means nobody has decided yet what the thing is for.

Then tell your head which of your choices somebody might question, what else you could have done, and why you went this way.
