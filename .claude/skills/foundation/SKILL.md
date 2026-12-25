---
name: foundation
description: The Foundation department, which looks after IDs, JSON, component descriptions, the world, the project folder and the build. Read it before changing engine/core, engine/describe, engine/world or engine/project.
---

# Foundation

Foundation looks after the parts every other department stands on: IDs, the JSON reader and writer, component descriptions, the world that holds a scene's objects, and the project folder on disk. Its folders are `engine/core`, `engine/describe`, `engine/world` and `engine/project`, along with the build files and `samples`.

## What we care about

Orrery's promise that makers can merge their work rests on one property of our files. Git merges two people's edits cleanly when each changed different lines, and that only holds if a file's layout never moves by itself. So the same data has to write the same bytes every time: keys sorted, each property on its own line, defaults left out. A test that compares exact bytes is worth more here than a test that parses the output and compares values, since the second kind passes while the layout drifts.

Somebody runs `orrery validate` to see what a merge did to their project. If validating changed files as well, they couldn't tell the merge's changes from ours. That's why opening a project, loading a scene and validating a file all leave the disk as they found it, even when a file is in an old format.

A file can hold anything. Its parent may have been deleted in a merge. A number may not be finite. The name may be in any script, and the line endings may be whatever somebody's editor saved. We catch all of that in `readObject` and `validate`, and the rest of the engine trusts what those two let through. An error names the file. It gives the line when the text doesn't parse, and the path, such as `light.mass`, when a value is wrong.

A hub builds a world in one order when it loads a scene, and a runner builds it in another. A replay only works if both end up identical, so nothing here depends on the order things happened to be made in. Two worlds holding the same objects have the same hash and list their objects in the same order.

Every call to the operating system goes in `engine/core/windows.cpp`, behind the functions in `platform.h`. A Linux version later then means writing one new file.

## Where it's likely to bite

Number formatting is our first guess. A double has to write in the shortest form that reads back to the same value, and it has to keep its decimal point so it doesn't come back as an integer. Paths are the second, since a project will be opened from folders with spaces in the name and from long paths.

The storage library, flecs, is on trial during stage 0. If it can't pass the world's tests, we stop and tell the chief engineer, and the design names what replaces it.

## Lessons

Turn a path into text with `platform::spell`. In Task 7 a folder whose name wasn't valid Unicode made listing scenes throw, because `path::string()` and `u8string()` both throw on a name they can't spell, and Windows allows such names.

When a rule is taken out and its test still passes, delete `build/dev/tests.exe` and run it again before you blame the test. In Task 8 the test program kept old engine code through several relinks. Incremental linking has been off since, and we never proved it was the cause.

Ask about a link before touching the disk. A path from a project's root can lead outside it through a junction or a file link, and a save wrote and deleted out there until we tried it. `unlinked` in `engine/project/links.h` is the one question, and `platform::overwrite` is the one way to write a temporary file, as a hard link looks like any other file until its handle is asked. Asking about each part of each file made reading a big scene seven times slower, so the folders are asked about once, as they're listed.

A source file put back with its old time isn't built again. In the links job two tests failed from an object file left over from a rule that had been taken out. Save the file again after putting it back.
