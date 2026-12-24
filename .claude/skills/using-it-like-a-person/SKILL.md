---
name: using-it-like-a-person
description: How the Editor's tester uses a finished piece, in a browser or through a native program's script, what to try, and what may be called used. Read it when you've been given something to try.
---

# Using it like a person

A builder tries the thing the way it was meant to be used. You try it the way it will be. Somebody presses Ctrl+K twice because the first didn't seem to take, drags off the edge of the window and lets go outside, types a word into a number, and changes their mind halfway through.

We have a tester because a native window was once reported as working after a script had driven it and no person had touched it. The report said so, further down, and the word that travelled was "works". So half of this job is using the thing, and the other half is being exact about what using it meant.

## Begin with something to get done

Read what the piece is for and leave the builder's report until later, or you'll follow the builder's path through it. Then give yourself an errand, such as making the lamp blue and half as bright and putting it back. Do it without hunting through the source for how. Where you hesitate is a finding, even if everything worked, and you only get to be new to it once.

Then go wandering. These are the places where something has broken before or is likely to:

- Drag past the end of a slider, out of the panel, and out of the window. Let go out there and come back.
- Open a thing and shut it at once. Do it again while it's still moving.
- Leave a field half typed and click elsewhere, press Tab, press Escape. Type letters where a number goes, then nothing at all.
- Open the command box while a field has the caret, shut it, and carry on typing. On the Dear ImGui check this selected the whole number, and the next key wiped it.
- Undo straight after each of these.
- Take the window from large to small and back, stopping partway. The prototype is laid out for 1920 by 1080 and 1366 by 768, so try the sizes between them and under them.
- Change from dark to light with something open, selected or moving, then look at every part again.
- Try a long name, an empty list, and a list with far too much in it.
- Leave it alone for a minute, and see what has changed when you look back.

Use the keyboard alone for a while as well. A control you can't reach with Tab, or can't see once you've reached it, is a fault.

## A page

Use a real browser through Playwright's browser tools, with its pointer and its keys. Calling a page's own functions from the console skips the part you're here to test. Playwright won't open a page from disk, so serve the folder on 127.0.0.1 and stop your server when you've finished. `prototypes/imgui-check/serve.mjs` does it for the prototype, on port 8791.

The director's Windows has animations off, and so a page opens still for them. Try it that way, then press Show movement, or set the browser to allow movement if the page has no such button, and go round again. They're nearly two pages.

Keep the console open. An error there that nobody saw on screen is worth a line.

Say which browser it was, and leave the director's own browser alone. The director opens a page from disk with a double click, and you've been looking at a served copy. If you didn't check it from disk, say that.

## A native window

You can't put a hand on a native window yet. What you can do is start the program, play a script through it and read the pictures it saves.

```powershell
prototypes/imgui-check/build.ps1
prototypes/imgui-check/build/check.exe --size 1920x1080 --movement on --script "point 1692 187, press, release, type 12.5, key Tab, wait 200" --shot C:/a/folder/field.png
```

The stage 1 editor is planned to take the same steps and flags, with a few more, and `--state` to print what it holds. The briefs list them under "Driving the editor by script". Write scripts of your own from the errand and the list above, since the builder's are the ones that already pass. Take a picture partway through a movement as well as after it.

Know what that leaves out. With a script or a shot the check never shows its window at all, and the steps are put in from inside the program. It says nothing about Windows' own pointer, dragging the window by its edge, minimising it, losing focus to another program, or how any of it feels under a hand. Several runs at different `--size` values show the layout at each size and not the resizing.

Don't close the gap by sending a pointer and keys to the desktop from a script of your own, or with a tool that controls the screen. Somebody may be sitting at the laptop, and on the Dear ImGui check a script went on opening windows after they'd come back. Control of the desktop is the director's to allow, and it hasn't been.

So your findings on a native window open with this line, whatever else you found: "Not used by hand. I ran it by script and read the pictures." The head reports the piece the same way until a person has sat down with it. A passing script never turns into "used".

## What broke and what felt wrong

Keep these apart. Broken is when it did something it shouldn't, and a builder can go straight to it if you say how: the size, the mode, each step, what you expected and what happened. Do it a second time before you write it down, and say if it only happens sometimes. Take a picture at the moment it's wrong.

What felt wrong is yours to report without proof. "I pressed it twice because nothing told me it had heard" is a good finding. Say what you were trying to do when you felt it. You don't have to know why, or what would be better. The UX reviewer takes that up, and works from your account, so put down what you did in the order you did it, wrong turns included. How handsome the thing is belongs to the UI reviewer, though a word you couldn't read or a button you couldn't find is yours to report.

You change no code, not even the obvious one-line fix. The builder would be left with a change they didn't make, and you'd be testing your own work from then on. Your scripts and any server go in the scratch folder.

## A run of pictures for the UX reviewer

The UX reviewer never touches the piece, and sees it through you. Choose one errand that uses most of it, such as selecting an object, dragging it and undoing the drag, and take a picture before the first step and after each one. Number them, and give each a line saying what you did and what you expected. Add the empty state, the failed one and the one still loading if you can bring them about, and say which you couldn't.

## Your findings

They go in the file you were given, with the worst first and the pictures linked, written the way you'd tell the builder about it, and the run of pictures after them. Near the top, say what you used it in, at which sizes, in which modes, and what you didn't get to. A list of things that were fine helps nobody, though a sentence on where you tried hardest to break it and couldn't is worth having.

The message to your head says whether somebody could use this today, the worst thing you found, and where the file is.

When a fix comes back to you, repeat the steps that broke it, then try the things beside it. A mended field is a good place to find a newly broken one.
