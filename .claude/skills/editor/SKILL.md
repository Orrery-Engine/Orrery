---
name: editor
description: The Editor department, which looks after the editor program, its panels and how the whole application looks and feels to a person. Read it before designing, prototyping or building anything a person sees in the editor.
---

# Editor

The editor is where a person meets Orrery. Agents work through commands, and a person works here: looking at a scene, moving things, changing values, and watching what the makers are doing to the game. This department looks after the editor program, its panels and the look of the whole application.

Until the engine can draw, the department's work is design. It makes prototypes of the editor as web pages, in `prototypes/editor`, so the look can be settled before any of it is built.

## The team

Five people work under the head of Editor, and each is an agent of their own.

| Who | What they do | Their page |
| --- | --- | --- |
| `editor-frontend-builder` | Builds what a person sees, and shows it in pictures | `building-what-people-see` |
| `editor-backend-builder` | Builds the rules behind it, proved with exact numbers | `building-the-editors-rules` |
| `editor-tester` | Uses a finished piece the way a person would | `using-it-like-a-person` |
| `editor-ui-reviewer` | Judges how it looks, from still pictures beside the prototype's | `judging-the-look` |
| `editor-ux-reviewer` | Judges how it behaves, from the tester's account of using it | `judging-the-use` |

The building is split because the plan for stage 1 splits the editor there. What a tree lists, what a drag means and how the editor keeps up with the hub are rules, with no toolkit in them. The panels draw what the rules return. The first kind is proved by a number and the second by somebody looking.

A rule goes to the backend builder and is checked as any department's work is: the head reads the change and runs the tests.

A piece that a person sees takes a longer way. The frontend builder makes it. The tester uses it next, and keeps an account and a run of pictures of something being done. Then both reviewers go through it, and they can work at the same time. The UI reviewer gets the still pictures with the prototype beside them, and the UX reviewer gets the tester's account and the run. The head gathers what all three found with what they saw themselves, and sends it to the builder as one message. After the fix, the tester repeats the steps that broke, and a reviewer sees it again if what they judged has changed. Then it goes up, and the head's report says what each of them found and what was left alone. A report page or a prototype goes the same way as a panel.

The reviewers don't overlap. A cramped row is the UI reviewer's, and a row that does something nobody would expect when it's clicked is the UX reviewer's. The frontend builder thinks about both while building and judges neither. When the two pull in different directions, such as a label that reads well and crowds its row, the head decides and says so in the report.

### When a job needs both halves

The join is the head's. Before either builder starts, settle what passes between them: the function's name, what it takes and what it gives back. Take it from the brief where the brief has it. For the tree it's this:

```cpp
// One line of the tree.
struct Row {
    Id id;
    std::string name;
    std::string icon;
    int depth = 0;
    bool holds = false;
    bool shut = false;
};


// The scene's rows in tree order, without what's under a shut one.
// Given text to find, it keeps the rows whose name holds it, in any case, and their parents.
std::vector<Row> rows(
    const World& world,
    const std::set<Id>& shut,
    std::string_view find
);
```

Put the same lines in both sets of notes, with who owns which files, and say what comes back when there's nothing to show. The two can then work at once. If one of them finds the join is wrong, both hear it from the head. That still means waiting for a builder to hand back, which is a good reason to spend ten minutes on the join first.

### What counts as used

The tester can drive a page in a real browser, with a pointer and keys. A native window they can only run by script and read in pictures. Until a person has sat down with it, the head reports a native window as not used by hand, near the top, whatever the script showed.

## The look we're after

Somebody opening the editor for the first time decides in a few seconds whether it was made with care. The bar is the taste of Apple's own pro apps, and of the tools made since that learned from them, such as Linear, Figma and Raycast. Put next to one of those, Orrery's editor ought to look as if it belonged.

That means rounded corners on a small set of radii that repeat. Panels are surfaces resting on a backdrop with space round them, at different heights, with soft shadows and a hairline of light on a top edge. One type family does everything in two or three sizes, and weight carries the hierarchy. Icons come from one set at one stroke weight. There's one accent colour, and a colour means something each time it appears. Dark comes first, with a light mode finished to the same standard.

It also moves. A hover eases in, a selection draws itself, a panel opens with a short spring. A screen where everything snaps reads as unfinished, however good a still picture of it looks.

The viewport is the reason the program exists and it gets the room. Everything else stays quiet until it's needed.

## Two ways to get it wrong

The first attempt at the editor's look was turned down for the older of the two. It had hard corners, panels ruled off by lines, grey on grey and rows of small controls, and the director said it looked like an editor from the early 2000s. Being tidy and consistent didn't save it. A design can follow every rule about restraint and still have no taste.

The other is the look of something generated: neon gradients, glow on everything, purple fading into blue, glass on every surface, an icon on every word. It has plenty of effects and nothing behind them.

The way between them is to look at real things first. Before drawing, find screenshots of the apps above and work out what they do with space, type and depth. Choosing between designs made from memory is choosing between guesses.

## What the editor has to hold

Section 10 of the design has a list the editor must pass: click to select with an outline, Q, W, E and R for the tools, F to focus, undo that names each action, a searchable add-component, scene and game views side by side, and a command palette that lists the same commands the agents use. A prototype doesn't have to work, but it has to leave room for all of these.

What makes Orrery's editor different from any other is the makers. Several agents may be changing the scene while a person watches, so who changed what, and when, is part of the screen and gets real space on it.

## Showing it before building it

A look gets shown as a whole frame with a real picture from a game in the viewport, real-looking names in the tree and real values in the inspector. A colour on a flat box tells nobody anything.

Make one design and finish it. A row of safe options to choose between was tried and wasn't wanted. If there's a real choice to offer, such as the accent colour, put a small control for it on the page.

Build it a piece at a time, and start with the piece that proves the direction. For the editor that's one corner of the frame done to the full standard, such as the inspector beside a strip of the viewport, with its type, its icons, its depth and its movement all in. That piece goes to the director before the rest of the frame is drawn. A whole frame built on a look nobody has agreed is a quarter of an hour somebody doesn't get back.

Whoever builds it looks at it in a browser before anybody else does, at more than one size, and uses everything on it. Then they ask whether it would hold its own beside the apps it's measured against. If the honest answer is no, it isn't finished.

## Where Dear ImGui's source is

A builder often has to read how Dear ImGui does something. Its source is in the main worktree and not in a job's own, in `C:\Orrery\build\shared`, in `imgui-src` under the folder with a long code for a name. The other libraries are beside it, and `cmake/deps.cmake` says how the folder gets its name.

## Lessons

### The right colours and a dull page

On 24 December 2026 the stage 1 plan page was redone in the editor's look, and the director called it "very bland and boring". Its greys, its panel edge and its blue were the prototype's own. The brief had asked for a comfortable page to read in the look's colours, and that's what it got, with nothing of what had won the director over.

The first prototype was turned down for being bland too, and for standing still. What was asked for then was depth, proper icons, strong hierarchy and movement. The second prototype was liked, and the request that followed was for an impression of "woah, that is amazing", with the movement carrying it. The finished one is approved, and the answer was one idea: the room lights the editor. New work is held to that impression as much as to the palette.

A piece now goes to the UI reviewer with the prototype beside it before it goes up, and the reviewer is asked outright whether it's bland.

### A window that only a script had used

The same day a native window drawn with Dear ImGui was reported as working. A script had driven it, everybody who judged the movement had done it from stills, and no person had touched it.

A piece now goes to the tester, and "used by hand" is kept for when a person has.
