# Stage 1 See and Edit Implementation Plan

These are the builders' briefs for stage 1, with the detail each job needs.
The plan for reading and approving is the page at `reports/2026-12-25-stage-1-plan.html`.

> Drafted on 24 December 2026 for the director to approve, and changed twice the same evening, each time after somebody who hadn't written it read it cold. Nothing in it is built. Each job's section is its brief, and it goes to a department head the way `.claude/skills/how-we-work/SKILL.md` describes.

**Goal:** A person and an agent see the same change, in one shared level, while it's being made. Stage 1 builds the first graphics tier, glTF import, captures, presence, and an editor with a viewport, scene tree, inspector, content browser, gizmos and undo.

**Architecture:** The hub stays as stage 0 left it and gains five things: a scene given whole as of one seq, presence, undo steps with names, who last changed what, and models. A new library, `render`, draws a world with ray-traced shadows through NVRHI on Direct3D 12. The runner links it to take captures and to show a running game in a window. The editor is a third program. It attaches to the workspace's one hub, holds a copy of one scene kept in step through `changes`, and draws it with the same renderer. Its rules (what the tree shows, where a drag puts an object, where a followed maker takes the view) are plain functions with no toolkit in them, and the toolkit draws what they return.

**Tech Stack:** Everything stage 0 uses, and NVRHI, Slang with Microsoft's shader compiler, SDL3, fastgltf, and Dear ImGui if the check says yes. The table under Libraries has each one's release, source and licence.

**Spec:** `docs/2026-12-24-engine-vision-and-design.md`, revision 11. Read section 1's third aim, goal 8, rule 11 and sections 8, 9, 10 and 12 before any job, and the Graphics and Performance budgets parts of section 9 before a job that draws.

**Leans on stage 0.** Tasks 12 to 16 of stage 0 weren't built when this was written. Where a job here uses one of them, the interface is the one in `docs/superpowers/plans/2026-12-24-stage-0-foundation.md`, and the job says so. They are `Hub::outside` and the file watcher (Task 12), prefabs (Task 13), `Sim`, `Link` and `orrery-run` (Task 14), and `orrery bench` with `docs/budgets.md` (Task 16).

Task 14 will differ from its own page in three ways that this plan counts on. The chief engineer has decided all three, and they're in `.superpowers/sdd/2026-12-24-stage-0-foundation/task-14-notes.md`. `ask` and `Link` live in a folder of their own, `engine/link`, which includes `core` and `command` and never `hub`, and `sim` includes neither. `Link::take` gives each change whole, with its `seq` and its `scene`. This plan calls that entry a `Change`, with the fields the hub's `changes` gives: `seq`, `maker`, `method`, `params` and `scene`. And `Link` takes a maker's name, because the hub refuses a command with none. A runner has a name of its own, made from the name of whoever started it, such as `remy.run`, and the Runtime head settles its exact shape. If Task 14 lands with another name for any of these, the jobs here follow it.

## Before stage 1 starts

The director settled ten things on 24 December. Five came first: Microsoft's shader compiler, the three libraries pinned by commit or checksum, Windows calls in three named files, a Graphics department, and our own gizmos. The other five are these.

- Skeletons and clips are imported in stage 3, with the animation that plays them. Stage 1's importer says what it skipped, and a character comes in standing still until then. The design says so at revision 11.
- In stage 1 a material is whatever the model's file says, and changing a colour means exporting the model again. How a surface becomes a text file is decided before stage 3. The design has this too.
- The laptop is the only check on pictures for now. A fault in a picture can only be caught by the chief engineer running `tools/dev.ps1 test` there before each merge, with nothing else building. Job 46 finds out early whether GitHub's software renderer can take part.
- The six budgets are timed as Global Constraints says.
- Job 48 gets one private scratch repository under the director's account, with invented names in it, deleted afterwards. The signed-commit test is left out, so that nobody has to add a signing key.

One is still the director's, the toolkit for the editor. The check in `prototypes/imgui-check` is still running, and the evening's reports are good news so far. Dear ImGui carries the still look (text, shadows, glass, icons). Dragging, typing, Tab, the slider and the command palette all behave when a script drives them in a real window. Nobody has had a hand on it yet. Frame time, processor use and memory are the next piece and haven't been measured. I'd wait for those numbers and for somebody to use it, and if neither turns up a fault I'd say yes. Jobs 50, 36 and 37 wait for the answer, and through them every panel. The editor section says what changes if it's no.

One question can wait for its first picture. The first tier has no bounced light, and anything a lamp can't see is black. Job 49 shows that. A flat fill light until stage 5 would be a design change.

## Global Constraints

Everything in `AGENTS.md` still binds. These are added for stage 1.

- One shared level. The editor and `orrery` attach to the workspace's one hub, and nothing in this stage gives a maker a copy of the level to work in alone. A change is seen by everybody from its first command. A drag is sent while it's being made and never held until it's finished.
- A capture or a check started while a hub is running takes the level as it stood at one seq and follows nothing after it. Its report gives that seq, and a failure names the maker who last changed each object it failed on.
- The hub and the CLI link no graphics. `orrery-hub.exe` and `orrery.exe` import none of `slang.dll`, `d3d12.dll`, `dxgi.dll` or SDL. Job 1 has the test. They have to start on a machine with no graphics card, and CI is one.
- Each new folder in `engine` includes only these, and job 5 teaches CI the list.

| Folder | May include | For |
| --- | --- | --- |
| `link` | `core`, `command` | `Command`, and what a change is. Task 14 makes it. |
| `asset` | `core`, `project` | `Models` finds a model's file through `Project` |
| `window` | `core` | |
| `render` | `core`, `describe`, `world`, `asset`, `window` | `Models`, `World`, and `show`, which takes a `Window` |

- `sim` still includes neither `project`, `hub` nor `link`. The runner program joins a `Sim` to a `Link`. The `editor` library may use anything in `engine`, and nothing in `engine` includes it. Its rules, the files straight in `editor`, include nothing from `render`, `window` or `editor/ui`.
- NVRHI's types appear in `engine/render` and `editor/ui` and nowhere else. Windows headers appear only in `engine/core/windows.cpp`, `engine/render/direct3d.cpp` and `editor/ui/directwrite.cpp`. flecs stays in `world.cpp`.
- Nothing of ours is called `near` or `far`. Windows' own headers define both as empty macros, and a file that includes one before ours wouldn't compile.
- A world is still changed only by `Commands::apply`. The editor never changes its copy itself. It sends a command to the hub and the change comes back through `changes`.
- Presence is never written to a file, takes no seq, isn't in `changes`, isn't in a replay or a state hash, and has no undo.
- Every job that draws ends in a picture a person can look at, saved under `docs/pictures/stage-1/<job>/` in its pull request. The first picture of each kind goes to the director before more is built on it. The table of jobs marks those "eye".
- A test that needs a GPU lives in `tests/gpu` and is skipped on a machine with none that traces rays. Job 17 has the way to write it. A pull request says how many ran and how many were skipped.
- Tests that need a GPU run with `ORRERY_GRAPHICS_DEBUG=1`, which turns on Direct3D's debug layer and NVRHI's validation. A message from either fails the test.
- No test fails on a clock. The laptop has other jobs building on it, and the design keeps timing for benchmarks. A test counts something, or waits up to a generous limit for something to happen. Frame times belong to `orrery bench`.
- Distances are metres, Y is up, and a camera looks down its own -Z, as glTF has it. Angles in a file are degrees. A rotation is a quaternion written x, y, z, w.
- The picture a renderer makes is RGBA with 8 bits each, sRGB, rows from the top. Its target is never an sRGB format, as the check found text changes weight in one.
- Spec rule 10 budgets for this stage, measured on the laptop (RTX 4070, 8 GB) with nothing else running. They are guesses until jobs 15, 20 and 35 measure them. If a first measurement misses, stop and report the numbers to the director. Don't change a budget and don't restructure to chase one.

| Benchmark | Budget | How it's measured |
| --- | --- | --- |
| `editorFrame` | 8 ms of CPU time | A scene of 10,000 objects, each with a mesh. From the start of reading input to handing the frame to the GPU, with the wait for the GPU left out. Median of 300 frames while a script moves the pointer across the viewport. |
| `editorStart` | 2 seconds | From the process being created to the first frame that shows the scene's tree, with a hub already running and the cache filled. Median of 10. |
| `liveEdit` | 100 ms | From a client sending `object.set` to a linked runner with a window showing a frame drawn with it. Median of 100. |
| `firstCapture` | 1.5 seconds | From `orrery-run` being created to its PNG being whole on disk, for one 1920 by 1080 capture of `samples/room`, with the cache filled. Median of 10. |
| `laterCapture` | 50 ms | One run of 20 captures at 1920 by 1080. From the tick ending to the pixels being in the runner's memory, median of captures 2 to 20. |
| `shaderReload` | 1 second | From asking for a reload after one shader file changed to the first frame drawn with it. Median of 10. |

Reported beside them with no budget: `editorStart` with no hub running and with an empty cache, `liveEdit` to the tick that applied it in a headless runner, `firstCapture` with an empty cache, the time to write a capture's PNG, and the 99th percentile of `editorFrame`.

Two of these needed a reading of the design, and the director has confirmed both. The design says captures move through shared memory, which this stage doesn't build, so `laterCapture` stops when the runner holds the pixels and the PNG is timed apart. And "a usable window" for the editor is taken to mean the tree is showing, with models still arriving.

## How a job runs

Every job goes the same way, and the sections below don't repeat it. The table under "Which job waits on which" gives each job's department and what proves it.

1. Write the job's tests first and watch them fail for the reason you expect.
2. Build it until `tools/dev.ps1 test` passes. Take your change out once and see the new tests fail, then put it back.
3. Ask three questions of the job and add a test for each that applies: what happens with two makers at once, what happens with a file that's wrong, and what happens when the thing is closed halfway through. The sections name the cases I found. A head who finds another adds it.
4. Commit with the subject the section gives, push the branch and open the pull request as `CONTRIBUTING.md` says. Its body says what ran, how many `tests/gpu` cases ran and how many were skipped, and what wasn't run.

A job changes the files its section lists. If it needs another, tell the chief engineer first, since the table was drawn from those lists.

The engine's own code still goes through a branch and a pull request. The shared level is for the game.

## How drawing is checked

GitHub's runners have no graphics card. The table of jobs says which of these proves each one.

| Kind | What it is | Runs in CI |
| --- | --- | --- |
| Numbers | A test with exact values and no GPU: a rule, a file format, a hub method. | Yes |
| GPU | A test in `tests/gpu` that draws a small picture and reads exact pixels from it. | No, unless job 46 finds the runner's software renderer traces rays |
| Capture | `orrery capture.check` against a picture a person approved, within a tolerance. | No, the same |
| Eye | The director looks at the picture, beside the prototype where there is one. | No |

Microsoft's page on its software renderer says it runs ray tracing shaders, and tells callers to ask the device what it supports and not to go by the Windows version. Job 46 asks the runner. If the answer is yes, GPU and Capture checks run in CI on the software renderer at small sizes. If it's no, they run on the laptop only, which the director has accepted for now.

## Review Focus

Conditions a person would hit, most likely first, and what they ought to see. Each has a test in the job named.

1. An editor opens while agents are writing to the level. Its copy equals the hub's at one seq and stays equal after. (Jobs 6 and 31)
2. A capture check fails because a neighbour has a lamp half moved. The report says the level isn't as approved, and names the maker and the object. (Jobs 9 and 29)
3. The hub is closed while an editor and a runner are linked to it. Both keep what they hold, say the hub has gone, and pick up the next hub with no restart. (Jobs 14 and 31)
4. Two programs import the same model into the shared cache at once, or one is killed partway. The cache has one whole entry, and never part of one. (Job 11)
5. A model's file is wrong: it isn't glTF, it's cut short, it needs an extension we don't read, or it names a picture that isn't there. The error is `invalid` or `notFound` and names the file and what was wrong, a stand-in box shows in the viewport, and both the editor and `orrery capture` list the fault. (Jobs 12, 13, 19 and 21)
6. The machine has no GPU that traces rays. The runner and the editor say so in one sentence and exit with code 2. The hub and the CLI don't notice. (Jobs 1, 17, 19 and 50)
7. The GPU is taken away mid-run, as a driver update or a laptop changing cards does. The program says so and exits with code 2, and nothing is lost, as the hub has every change on disk. (Job 26)
8. A window is closed, minimised or dragged to nothing while a frame is being drawn. Nothing is drawn at size zero and nothing crashes. (Jobs 16 and 26)
9. Somebody drags a value while another maker sets it or deletes the object. The later value stands, the drag ends quietly, and undoing the drag is a `conflict`. (Jobs 8 and 38)
10. Two editors are opened at the same moment on a workspace with no hub. There's one hub, both are linked to it, and each goes by a name of its own. (Jobs 7 and 34)
11. A picture approved on one GPU is checked on the other. It passes inside the tolerance job 45 sets from both. (Jobs 29 and 45)

## Not in this plan

- The MCP endpoint. It still gets its own plan. In stage 1 an agent uses `orrery`.
- Checks. They're stage 2. This stage builds the two things the design says keep a check workable in a shared level: a runner that takes the level at one seq (job 14), and a report that names who last changed what (jobs 9 and 29). Drafts and claims stay in stage 6.
- The hub writing Git's history. Job 48 runs three of the four tests the design asks for. The build is stage 2, if they pass.
- Signed commits. The design's fourth test waits until something asks for them.
- The second and third graphics tiers: bounced light, fog, DLSS, denoising, soft shadows, reflections. No NVIDIA library is used in this stage apart from NVRHI.
- Skinned meshes and clips. They come in stage 3.
- Materials and textures as files of their own. That's decided before stage 3.
- Baked models mapped into memory. A runner reads them into vectors until a measurement asks for more.
- A board of captures, and captures through shared memory.
- Making a full-quality capture run alone, which the design wants for a game level's video memory. Job 20 measures two captures at once on a small room. A rule for large ones waits for a level that needs it.
- Coming back from a lost GPU without a restart. The design doesn't ask for it.
- The game view as a running game. In stage 1 it's the scene through its camera, and Play starts a runner in its own window. The live window onto an agent's run is stage 2.
- The timeline, the HUD designer and the state machine graph, and their tabs. A control that does nothing isn't drawn.
- Prefabs in the content browser. The design doesn't ask for them in this stage, and nothing says what dragging one does.
- Hiding and locking a row in the tree, which the prototype shows and the design doesn't mention.
- Editing several selected objects at once in the inspector. It shows the first.
- Glass and other see-through surfaces. A blended glTF surface is drawn solid, and a cut-out one casts a whole shadow.
- Clearing the cache. It only grows.

## Departments and folders

Graphics opens, and the chief engineer writes its head and its page before job 17. It owns `engine/render` and `shaders`. I'd keep the window with Runtime and model import with Foundation, since one is a program's edge and the other is a file format.

| Department | Adds in stage 1 |
| --- | --- |
| Foundation | `engine/core/maths.h`, `engine/core/picture.*`, `Program` in `engine/core/platform.h`, `engine/world/pose.*`, `engine/world/view.*`, `engine/world/overlay.h`, `engine/asset`, models in `engine/project`, `samples/room`, the build files |
| Hub | `engine/hub/presence.*`, `engine/command/title.*` and `words.*`, the hub's new methods, the capture commands in `apps/cli`, `prototypes/git-history` |
| Runtime | `engine/window`, `engine/link`, `apps/runner` |
| Graphics | `engine/render`, `shaders`, the renderer's tests in `tests/gpu` |
| Editor | `editor`, `apps/editor`, `tests/editor`, and a test file for each panel in `tests/gpu` |
| Quality | `.github`, `tests/together`, `tests/*.ps1`, `bench`, `docs/budgets.md`, the pass marks |

`engine/link` is Task 14's, and its brief gives it to Runtime.

## File Structure

```text
cmake/deps.cmake                the stage 1 pins (jobs 1 and 50)
engine/core/                    maths.h  picture.{h,cpp}  platform.h gains Program, front and animated
engine/world/                   pose.{h,cpp}  view.{h,cpp}  overlay.h
engine/asset/                   model.{h,cpp}  cache.{h,cpp}  gltf.{h,cpp}  models.{h,cpp}
engine/command/                 title.{h,cpp}  words.{h,cpp}
engine/hub/                     presence.{h,cpp}
engine/link/                    link.{h,cpp} gains start and reach
engine/window/                  window.{h,cpp}
engine/render/                  renderer.{h,cpp}  direct3d.{h,cpp}  device.h  shader.{h,cpp}  scene.{h,cpp}  trace.{h,cpp}
                                light.cpp  surface.cpp  post.cpp  temporal.cpp  overlay.cpp
shaders/                        surface.slang  light.slang  post.slang  temporal.slang  overlay.slang
                                panel.slang  shadow.slang  glass.slang (the editor's)
editor/                         rules: tree  fields  activity  session  orbit  follow  pick  gizmo  offers  frame  (each .h and .cpp)
editor/ui/                      the toolkit: draw  text  directwrite  icon  shadow  glass  look  script  sheet  controls  typing  motion  lists  colour
editor/panels/                  desk.h  bar  viewport  makers  tree  inspector  content  palette  console
apps/editor/main.cpp
tests/unit/                     one file per rule file, same name
tests/gpu/                      tests that need a GPU, one file for each part or panel, and models/ for the ones they draw
tests/editor/                   scripts that drive the editor
tests/together/                 tests that start a hub, a runner or an editor
samples/room/                   a room with a table, a crate, a lamp and a camera
prototypes/git-history/         the three tests of the hub writing Git's history
docs/pictures/stage-1/          the picture each drawing job ends in
```

CMake targets after job 1:

| Target | Built from | Links |
| --- | --- | --- |
| `engine` | `engine` without `render` and `window` | as today |
| `render` | `engine/render`, `engine/window` | `engine`, NVRHI, Slang, SDL3 |
| `editor` | `editor` | `render`, and Dear ImGui from job 50 |
| `orrery-run` | `apps/runner` | `render` |
| `orrery-editor` | `apps/editor` | `editor` |
| `tests` | `tests` | `editor`, doctest |

A project gains two folders:

```text
models/<name>.glb                 a source file, as it was exported
models/<name>.glb.json            {"id": "a_...", "v": 1}
captures/<name>.json              the scene, camera, size and tick of an approved capture
captures/<name>.png               the picture a person accepted
```

## Which job waits on which

A job's number is its name and nothing more. Jobs 46 to 56 were cut from others or added after the two reads, and the first 45 kept their numbers for the notes that point at them. The table is in the order of the sections.

"Waits on" lists the jobs whose files or types a job uses. A job that another one there already waits on is left out. A stage 0 task is named on each job that uses it itself. "After" is an order between two jobs that need nothing from each other and change one file. The last column is the end of the branch's name, after the issue's number.

| Job | Department | Waits on | After | Proved by | Branch |
| --- | --- | --- | --- | --- | --- |
| 5 CI's rules for stage 1 | Quality | nothing | | Numbers | `rules-for-stage-1` |
| 1 Libraries and targets | Foundation | 5, Task 14 | | Numbers | `libraries` |
| 2 Maths and poses | Foundation | stage 0 | | Numbers | `maths` |
| 3 Cameras, meshes and asset IDs | Foundation | 2 | | Numbers | `cameras-and-meshes` |
| 4 Pictures | Foundation | stage 0 | | Numbers | `pictures` |
| 55 Starting another program | Foundation | stage 0 | 4 | Numbers | `start-a-program` |
| 6 A scene as of one seq | Hub | Tasks 12 and 13 | | Numbers | `scene-read` |
| 7 Presence | Hub | 6 | | Numbers | `presence` |
| 8 Undo steps and names | Hub | 7 | | Numbers | `undo-steps` |
| 9 Who last changed what | Hub | 8, Task 12 | | Numbers | `who-changed-what` |
| 10 Models in the hub | Hub | 9, 47, Task 12 | | Numbers | `models-in-the-hub` |
| 53 Moving an object under another | Hub | 2, 8 | 10 | Numbers | `move-under` |
| 48 Three tests of Git's history | Hub | nothing | | a report | `git-history-tests` |
| 47 Models in the project | Foundation | 3 | | Numbers | `models-in-the-project` |
| 52 The room | Foundation | 47 | | Numbers | `room` |
| 11 Baked models and the cache | Foundation | 2, 4 | | Numbers | `baked-models` |
| 12 glTF import | Foundation | 1, 11, 47 | | Numbers | `gltf-import` |
| 13 A model's pictures | Foundation | 12, 52 | | Numbers | `model-pictures` |
| 14 A runner that starts in step | Runtime | 6, 55, Task 14 | | Numbers | `runner-in-step` |
| 15 Time a live edit | Quality | 14, Task 16 | | a benchmark | `time-a-live-edit` |
| 16 A window | Runtime | 1 | | Numbers | `window` |
| 17 A GPU and a blank capture | Graphics | 1, 4 | | GPU | `gpu` |
| 46 Ask the runner to draw | Quality | 17 | | a CI run | `ask-the-runner` |
| 18 Shaders | Graphics | 11, 17 | | GPU | `shaders` |
| 21 Meshes | Graphics | 12, 18, 52 | | GPU | `meshes` |
| 19 Captures from a runner | Runtime | 14, 21 | 8 | GPU | `runner-captures` |
| 20 Time a capture and a shader reload | Quality | 19, Task 16 | 15 | a benchmark | `time-a-capture` |
| 26 Drawing into a window | Graphics | 16, 21 | | GPU | `draw-in-a-window` |
| 22 A sun and traced shadows | Graphics | 21 | 26 | GPU, eye | `traced-shadows` |
| 49 Lamps and spots | Graphics | 20, 22 | | GPU, eye | `lamps` |
| 27 Outlines and lines | Graphics | 21 | 49 | GPU, eye | `outlines` |
| 23 Surfaces | Graphics | 13, 49 | | GPU, eye | `surfaces` |
| 24 Exposure, bloom and tone | Graphics | 23, 27 | | GPU, eye | `tone` |
| 25 Temporal anti-aliasing | Graphics | 24 | | GPU, eye | `anti-aliasing` |
| 54 A picture of one model | Graphics | 25 | | GPU | `model-portraits` |
| 28 A running game in a window | Runtime | 10, 15, 26, 49 | | GPU | `game-in-a-window` |
| 29 Approved captures | Hub | 9, 49 | 28 | Numbers, Capture | `approved-captures` |
| 30 Tree and inspector rows | Editor | 1, 3 | | Numbers | `rows` |
| 32 Orbit, frame and follow | Editor | 1, 3, 7 | | Numbers | `editor-camera` |
| 56 Activity | Editor | 1, 8, 14 | | Numbers | `activity` |
| 31 Session | Editor | 32, 56 | | Numbers | `session` |
| 33 Pick and gizmo | Editor | 12 | | Numbers | `pick-and-gizmo` |
| 50 The toolkit on our renderer | Editor | the toolkit's yes, 26 | 19 | GPU, eye | `toolkit` |
| 34 The frame | Editor | 31, 33, 50 | 19 | GPU, eye | `editor-frame` |
| 35 Time the editor | Quality | 34, 49, Task 16 | 28 | a benchmark | `time-the-editor` |
| 36 Fields, sliders and segments | Editor | 50 | 34 | GPU | `controls` |
| 37 Lists, popups and the colour picker | Editor | 36 | | GPU | `lists-and-picker` |
| 38 The viewport | Editor | 27, 35, 36 | | GPU, eye | `viewport` |
| 39 Makers, activity and following | Editor | 37, 38 | | GPU, eye | `makers` |
| 40 The scene tree | Editor | 30, 35, 37, 53 | | GPU | `scene-tree` |
| 41 The inspector | Editor | 30, 35, 37 | | GPU | `inspector` |
| 42 The content browser | Editor | 10, 38, 54 | 39, 41 | GPU | `content` |
| 43 The command palette and undo | Editor | 37, 38 | 29 | GPU | `command-palette` |
| 51 Play and the console | Editor | 28, 35, 37 | 43 | GPU | `play-and-console` |
| 44 The stage's pass marks | Quality | all above | | Capture | `stage-1-pass-marks` |
| 45 Budgets on both GPUs | Quality | 44 | | a benchmark | `stage-1-budgets` |

### How many can run at once

Plan on four, and expect the other three to stop for part of nearly every round. More than half the jobs, 30 of the 56, need the laptop quiet. 26 of those have GPU tests or captures, which run there before each merge with nothing else building, and the other four measure a budget. In the order I counted, every round from the third on has at least one. I'd do it once, at the end of each round: nobody builds, and everything waiting is measured and merged in one go. A branch has to take in `main` before it merges, so four merges are also four builds in CI, one after another. Nobody has measured how long such a stop takes, and it isn't in the count below.

Counting every job as one round of work, the stage takes sixteen rounds with four at once and twenty with three. It takes sixteen with no limit too, because it ends up waiting for a chain of fifteen jobs: 2, 3, 47, 12, 21, 19, 20, 49, 23, 24, 25, 54, 42, 44 and 45. That has Graphics at one job at a time, since its jobs keep changing the same renderer, and the Editor at two. With the Editor at one as well, four at once takes twenty-three. The count starts when stage 0 is finished. Jobs aren't all the same size, and I haven't turned rounds into days. It comes from a small script over the table, which also checked that no two jobs that can run together list the same file.

Five jobs can start on the first day by their files: 2 and 4 in Foundation, 5 in Quality, and 6 and 48 in Hub. Jobs 5 and 48 don't need stage 0 at all. The answer on the toolkit is needed by the seventh round, when job 50 could start, and fourteen jobs wait behind it, job 50 included. Seeing the team isn't left to the end. `orrery presence.list` answers once job 7 is in, the bar in the first frame the director sees (job 34) counts the makers in the level, and their panel is the first one filled after the viewport (job 39).

## Libraries

Looked up on 24 December 2026 with `git ls-remote` and each project's licence file and release page, and the tags and commits were looked up again that evening. The commit beside a tag is the one the tag points at. A builder confirms it the same way before pinning. I didn't use Context7, and I didn't build any of these.

| Library | Release | From | Licence | For |
| --- | --- | --- | --- | --- |
| NVRHI | no tags. `648f745142a929a1a61c91799a3be1f6969bbcf8`, the head of `main` | `github.com/NVIDIA-RTX/NVRHI` | MIT | drawing on Direct3D 12 |
| DirectX-Headers | `v1.721.2`, `6064ae312901a77e8700e84a2341470d050fcbca` | `github.com/microsoft/DirectX-Headers` | MIT | NVRHI needs them, and fetches `v1.717.0-preview` itself unless we give it ours |
| Slang | `v2026.24.2`, `slang-2026.24.2-windows-x86_64.zip` | `github.com/shader-slang/slang` releases | Apache-2.0 with the LLVM exception | compiling shaders |
| SDL | `release-3.4.22`, `4efb4a0d95e8187a77f2574d197e6843e483c5bf` | `github.com/libsdl-org/SDL` | zlib | the window and its input |
| fastgltf | `v1.0.3`, `9a4233aec7d4f275fe7d56c5ed91c57ff605a007` | `github.com/spnda/fastgltf` | MIT | reading glTF |
| simdjson | `v5.5.0`, `a4d43ea3620344f64e058a896ed9c9237f57d924` | `github.com/simdjson/simdjson` | Apache-2.0 | fastgltf downloads it unless we declare it |
| simdutf | `v9.6.0`, `63c6779587cefaf043442fb248c594b71557336c` | `github.com/simdutf/simdutf` | Apache-2.0 or MIT | the same |
| Dear ImGui | `v1.92.9b-docking`, `b48d1afbe8ee8b238e2961dc363a949dd7304e23` | `github.com/ocornut/imgui` | MIT | the editor's panels, if the toolkit decision is yes. Job 50 pins it |
| Phosphor | `v2.0.8`, `d42782b2abe747d904b971ccab48b182a1455f86` | `github.com/phosphor-icons/core` | MIT | icons, copied as drawings and already in the repository |

Dear ImGui is pinned to the release the check was built on, since its typing and letters lean on `imgui_internal.h`. `v1.93.1-docking` is out and untried. Slang's zip carries other projects' code, which its README lists as BSD, MIT and Apache-2.0, and it says a release may include LLVM. Whether fastgltf `v1.0.3` builds against these two newer versions of simdjson and simdutf I haven't checked. If it doesn't, pin the versions its own `cmake/dependencies.cmake` names, which are simdjson 5.3.0 and simdutf 9.3.3.

Parts of Windows are used and nothing is downloaded for them: Direct3D 12, DXGI, DirectWrite, Direct2D and the Windows Imaging Component, which reads PNG and JPEG and writes PNG. The editor's letters are Segoe UI and Cascadia Mono as Windows installs them. Neither font is shipped.

### Outside the licence rule

The director allowed this one on 24 December.

| Library | Release | Licence | What it's for | The alternative |
| --- | --- | --- | --- | --- |
| DirectX Shader Compiler | `v1.10.2611`, `dxc_2026_11_26.zip` from `github.com/microsoft/DirectXShaderCompiler` releases | University of Illinois/NCSA. It's a permissive licence close to BSD and it isn't one of the five named. The zip also holds `dxil.dll`, which Microsoft has shipped closed. | Slang hands it the shader and it writes the code Direct3D 12 runs. Nothing else makes that code. | Use the copy the Windows SDK installs, which downloads nothing and differs between machines. Or draw with Vulkan, which changes the design's "Direct3D 12 first". |

Microsoft said in July 2024 that it would open the part of `dxil.dll` that signs shaders (`devblogs.microsoft.com/directx/open-sourcing-dxil-validator-hash`). Whether `v1.10.2611` still needs the closed file I didn't find out. Job 1 does, and says so in its report.

### Not used in stage 1

The Direct3D 12 Agility SDK isn't needed as far as I can tell. Ray queries are in Windows 11's own Direct3D 12, and NVRHI only asks for the Agility SDK's preview for two options we leave off. I haven't proved that by building. NVIDIA's DLSS, denoiser and global illumination libraries are stage 5. Microsoft's software renderer as a NuGet package (version 1.0.23 is the first that may be shipped) comes up only if job 46 finds the runner's own can't trace rays, and it would come back to the director then. ImGuizmo and imgui-node-editor aren't used. stb has no release tags, which is why pictures go through Windows.

---

## Ground

### Job 5: CI's rules for stage 1

CI refuses any `engine` folder it hasn't been told about, and any library that isn't pinned to a release tag. Job 1 brings two new folders and three libraries that can't have a tag, and it can't go green until the rules know them. This job goes first for that reason and touches no engine code. The CI is on `main`, with a rule there that asks for `gate`, so nothing holds this job up. Parts 2 and 3 below were left for later on the CI's own issue, number 3, and the pull request says it takes them.

**Files:** changes `.github/scripts/rules.ps1`, `.github/workflows/ci-build.yml`, `.github/labeler.yml`, `tests/rules.ps1`, `docs/ci.md`, `CONTRIBUTING.md`, `AGENTS.md`.

What `rules` learns:

1. The folders under Global Constraints, each with the ones it may include. One order with a few exceptions no longer says it, as `asset` and `link` may each use some folders and not others, and I'd give each folder its own list. `link` is there already if Task 14 has merged. The check also reads `editor`, which it doesn't look at today, and refuses an include of anything in `editor` from `engine`.
2. Windows' headers appear only in the three files the director allowed. Today the check looks for `<windows.h>` alone, and `<winsock2.h>` or `<bcrypt.h>` in another file would pass. It refuses those two, `<d3d12.h>`, `<dxgi*.h>`, `<dwrite*.h>`, `<d2d1*.h>` and `<wincodec.h>` as well. `<nvrhi/...>` appears only under `engine/render` and `editor/ui`.
3. Pins are read from every `CMakeLists.txt` and `.cmake` file outside `build` and `prototypes`. Today it's `cmake/deps.cmake` alone. A library fetched by `URL` needs a `URL_HASH SHA256=` and its release named in a comment beside it. NVRHI is the one library allowed a commit with no tag, by name.

`ci-build.yml` keeps the libraries' sources under a key made from `cmake/deps.cmake`. If a pin can live in another file, the key has to be made from that file too, or a changed pin would build the old library. The build's summary already counts the cases marked `skip()`. doctest doesn't name them, so the summary can't tell a missing GPU from any other reason, and this job leaves it as it is. `AGENTS.md` gets the constraints above, word for word, and `labeler.yml` gets a line for each new folder.

Tests: `tools/dev.ps1 test rules` has a failing and a passing case for each folder's list and for every refusal above, among them `engine/render` including from `hub`, a rule file in `editor` including from `render`, a `URL` with no hash, and a second library with a commit and no tag.

Commit: `Teach CI the stage 1 folders, pins and Windows files`

### Job 1: Libraries and targets

Every graphics, window and editor job waits on this one. It adds no behaviour, and keeping it to that is what gets it merged quickly.

**Files:** changes `cmake/deps.cmake`, `CMakeLists.txt` and `.gitignore`. Creates `engine/render/renderer.h`, `engine/render/renderer.cpp`, `engine/window/window.h`, `engine/window/window.cpp`, `editor/session.h`, `editor/session.cpp`, `apps/editor/main.cpp` and `tests/links.ps1`.

The new sources hold nothing but a namespace, and `main` returns 0. Each header has a `.cpp` beside it because a static library made only of headers produces no `.lib`, and the programs that link it then fail. Task 1 of stage 0 met that.

Pin every library in the first table under Libraries except Dear ImGui, which waits for the toolkit decision and comes in with job 50, and Phosphor, which is copied in. Pin the shader compiler too. NVRHI is built with its Vulkan backend off and is given our DirectX-Headers. Slang and the shader compiler are fetched as zips with `URL` and `URL_HASH SHA256=`, and their DLLs are copied beside every program that links `render`. Those programs are linked to load `slang.dll`, `dxcompiler.dll`, `d3d12.dll` and `dxgi.dll` only when first used (`/DELAYLOAD`), and a headless runner that takes no capture then never loads them.

Add the targets in the table under File Structure. `orrery-run` is there already, from Task 14, and gains `render` to link. `engine`'s glob leaves out `engine/render` and `engine/window`. Every script straight in `tests` becomes a `ctest` test by a glob, apart from `rules.ps1`, and later jobs then add one without changing `CMakeLists.txt`.

Tests, in `tests/links.ps1`:

1. `dumpbin /dependents` on `orrery-hub.exe` and `orrery.exe` names none of `slang.dll`, `dxcompiler.dll`, `d3d12.dll`, `dxgi.dll` or `SDL3.dll`. To see it fail, link `render` to the hub once and call something in it.
2. Every DLL a program needs is beside it in `build/dev`.

That the runner loads those DLLs late can't be tested here. Nothing calls them yet, and the linker lists no import for a library nobody calls. The runner first draws in job 19 and the editor in job 50, and each of those adds the test for its own program.

The report gives the clean build's time in CI (its limit is 30 minutes), `tools/dev.ps1 bench rebuild` before and after, whether `dxil.dll` is still needed, and whether NVRHI builds against DirectX-Headers `v1.721.2`.

Commit: `Pin the stage 1 libraries and add the render and editor targets`

### Job 2: Maths and poses

Everything that draws, picks, drags or frames an object needs to know where that object is in the world, through all its parents. This job works that out once, with no graphics in it.

**Files:** creates `engine/core/maths.h`, `engine/world/pose.h`, `engine/world/pose.cpp`, `tests/unit/maths.cpp`, `tests/unit/pose.cpp`.

```cpp
struct Vec3 { double x = 0, y = 0, z = 0; };        // with + - * /, dot, cross, length and unit
struct Quat { double x = 0, y = 0, z = 0, w = 1; };
struct Mat4 { double cell[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; };   // column by column: cell[12] to cell[14] is where the origin goes
struct Ray { Vec3 from, along; };                   // along has length 1
struct Box { Vec3 least, most; };

Quat about(Vec3 axis, double degrees);
Quat unit(Quat rotation);                           // four zeros come back as no rotation
Vec3 rotate(Quat rotation, Vec3 point);
Vec3 angles(Quat rotation);                         // degrees about X, Y and Z
Quat rotation(Vec3 angles);                         // turned about Y first, then X, then Z
Mat4 operator*(const Mat4& outer, const Mat4& inner);
Vec3 operator*(const Mat4& matrix, Vec3 point);
Mat4 inverse(const Mat4& matrix);
Box moved(const Box& box, const Mat4& matrix);      // the box round the moved box's eight corners
std::optional<double> hit(const Ray& ray, const Box& box);            // how far along the ray
std::optional<double> hit(const Ray& ray, Vec3 a, Vec3 b, Vec3 c);    // a triangle, from either side

Mat4 local(const Transform& transform);
Mat4 pose(const World& world, Id id);               // the object in the world, through every parent
Transform under(const World& world, Id parent, const Mat4& pose);    // the transform that gives this pose under that parent
```

`pose` throws for an ID that isn't in the world, as `World::name` does. An object with no transform poses as its parent. `under` can't express the skew a parent with uneven scale gives a turned child, and drops it. GLM would do most of this. I'd write it ourselves, at a guess 200 lines, since each function can be tested against numbers worked out by hand and it's one library fewer to keep current.

Tests:

```cpp
TEST_CASE("a quarter turn about Y takes X to minus Z") { /* rotate(about({0,1,0}, 90), {1,0,0}) is {0,0,-1}, to 1e-12 */ }
TEST_CASE("angles survive being made into a rotation and read back") { /* {10, 20, 30}, to 1e-9 */ }
TEST_CASE("a rotation of four zeros is no rotation") { /* unit({0,0,0,0}) == Quat{} */ }
TEST_CASE("a matrix times its inverse changes nothing") { /* a pose with turn, uneven scale and a move, to 1e-9 */ }
TEST_CASE("a ray meets a box at its near face and misses one beside it") { /* from {0,0,5} along {0,0,-1}, unit box at the origin: 4.5 */ }
TEST_CASE("a ray along a triangle's plane misses it") {}
TEST_CASE("a child's pose goes through its parent's turn and move") {
    // parent at {0,0,5} turned 90 about Y, child at {1,0,0}: pose(child) * {0,0,0} is {0,0,4}
}
TEST_CASE("an object with no transform poses as its parent") {}
TEST_CASE("under undoes pose") { /* pose(world, child) given back to under(parent) is the child's own transform, to 1e-9 */ }
TEST_CASE("an object a hundred levels deep poses without running out of stack") {}
```

Commit: `Add vectors, rotations and an object's pose in the world`

### Job 3: Cameras, meshes and asset IDs

A scene can't be drawn until it can say what to draw and from where. This job describes the two components that say it, gives a model an ID to be named by, and settles two structs that several departments pass to each other, a `View` and an `Overlay`.

**Files:** changes `engine/core/id.h`, `engine/core/id.cpp`, `engine/describe/describe.h`, `engine/describe/describe.cpp`, `engine/describe/builtin.h`, `engine/describe/builtin.cpp`, `tests/unit/id.cpp`, `tests/unit/describe.cpp`. Creates `engine/world/view.h`, `engine/world/view.cpp`, `engine/world/overlay.h`, `tests/unit/view.cpp`.

```cpp
// Id::Kind gains asset, written a_ and twelve characters.
// Field gains:
Id::Kind target = Id::Kind::object;   // what a ref may point at
std::string unit;                     // for whoever shows the value. Empty for a value with none
template <class T> Field asset(std::string name, Id T::* member);   // a ref to an asset, beside choice, colour and quat

struct Camera { double angle = 60; double nearest = 0.1; double farthest = 1000; double exposure = 5; };
struct Mesh { Id model; };
// Light gains:  double cone = 45;     a spot's whole angle
//               double lux = 10000;   a sun's brightness. lumens is for a point and a spot

// engine/world/view.h
struct View { Vec3 position; Quat rotation; double angle = 60, nearest = 0.1, farthest = 1000, exposure = 5; };
Result<View> view(const World& world, Id camera);
Ray through(const View& view, double x, double y, double aspect);   // x and y from 0 to 1, from the top left

// engine/world/overlay.h: what is drawn over a finished picture
struct Colour { float red = 1, green = 1, blue = 1, alpha = 1; };
struct Overlay {
    struct Stroke { Vec3 from, to; Colour colour; double width = 1.5; bool through = true; };
    struct Outline { Id object; Colour colour; };
    std::vector<Stroke> strokes;
    std::vector<Outline> outlines;
};
```

| Field | Unit | Limits |
| --- | --- | --- |
| `camera.angle` | `degrees` | 1 to 179. The height of the view |
| `camera.nearest`, `camera.farthest` | `m` | at least 0.001, at least 0.01 |
| `camera.exposure` | `EV` | -10 to 24. It's EV100, and 5 is a room at night |
| `light.cone` | `degrees` | 1 to 179 |
| `light.lumens` | `lm` | as today |
| `light.lux` | `lux` | at least 0 |
| `transform.position` | `m` | as today |
| `transform.rotation` | `degrees` | as today. The unit is for the three angles it's shown as |

Every other field's unit is empty. `view` gives `notFound` for an ID that isn't there, `mismatch` for an object with no camera, and `range` when `farthest` isn't beyond `nearest`. `describe` shows a ref's `target` and a field's `unit` when it has one. `check` refuses an ID of the wrong kind as `mismatch`, wanting `an asset's ID`.

Tests:

```cpp
TEST_CASE("an asset ID reads as a, an underscore and twelve characters") {}
TEST_CASE("a mesh's model has to be an asset") { /* an object's ID: mismatch, want "an asset's ID" */ }
TEST_CASE("a spot's cone outside 1 to 179 degrees is refused") { /* range, want "at most 179.0" */ }
TEST_CASE("a file written before lights had a cone still loads") { /* stage 0's lamp, cone reads 45.0 */ }
TEST_CASE("the schema lists camera, light, mesh and transform") {}
TEST_CASE("each field in the table shows its unit") {}
TEST_CASE("a camera with no turn looks down minus Z") { /* through(view, 0.5, 0.5, 16.0 / 9).along is {0,0,-1} */ }
TEST_CASE("the top left ray of a square 90 degree view leans up and left") { /* {-1, 1, -1} / sqrt(3), to 1e-12 */ }
TEST_CASE("a camera under a turned parent looks where the parent turned it") {}
TEST_CASE("a camera whose farthest isn't beyond its nearest is refused") { /* range, path "camera.farthest" */ }
```

Commit: `Describe cameras and meshes, and give assets an ID`

### Job 4: Pictures

A capture is judged by comparing two pictures, and a model brings pictures in with it. Both need one type to hold a picture, a way to read and write PNG, and one agreed measure of how far apart two pictures are.

**Files:** creates `engine/core/picture.h`, `engine/core/picture.cpp`, `tests/unit/picture.cpp`. Changes `engine/core/platform.h` and `engine/core/windows.cpp`.

```cpp
struct Picture { int width = 0, height = 0; std::vector<uint8_t> pixels; };   // RGBA, sRGB, rows from the top

namespace platform {
Result<Picture> decode(std::span<const uint8_t> file);         // PNG or JPEG
Result<std::vector<uint8_t>> encode(const Picture& picture);   // PNG
}

struct Difference { double mean = 0; int worst = 0; double share = 0; };
Result<Difference> differ(const Picture& one, const Picture& other);
std::vector<bool> loud(const Picture& one, const Picture& other);   // for each pixel, whether it differs loudly
Picture marked(const Picture& one, const Picture& other);           // the first in grey, with red where they differ loudly
```

A pixel's difference is the largest of its red, green and blue differences, from 0 to 255. Alpha isn't compared. `mean` is the mean over all pixels, `worst` the largest, and `share` the part of the pixels whose difference is over `loudness`, which is 8. `differ` gives `mismatch` when the sizes differ. `decode` gives `invalid` for bytes that are neither format or are cut short, and `range` for a picture over 16,384 pixels a side. Windows reads and writes the files, so the calls go in `windows.cpp`.

Tests:

```cpp
TEST_CASE("a picture written as PNG reads back pixel for pixel") { /* 3 by 2, every pixel different, alpha included */ }
TEST_CASE("a PNG cut short is refused") { /* the first half of the bytes: invalid */ }
TEST_CASE("bytes that are no picture are refused") { /* "{ not a picture": invalid */ }
TEST_CASE("a JPEG reads at its own size") { /* an 8 by 8 grey one kept in the test as bytes: every channel within 2 of 128 */ }
TEST_CASE("two pictures that match differ by nothing") { /* mean 0, worst 0, share 0 */ }
TEST_CASE("one pixel of four changed by 20 gives a mean of 5") { /* share 0.25, worst 20 */ }
TEST_CASE("a change of 8 isn't loud and a change of 9 is") {}
TEST_CASE("pictures of different sizes can't be compared") { /* mismatch */ }
```

Commit: `Read, write and compare pictures`

### Job 55: Starting another program

The benchmarks start a hub and a runner, `orrery capture` starts a runner, the editor starts a hub when there's none, and Play starts the game. All of them need to read what the program prints while it runs and to know when it has ended. This gives them one way to do it.

**Files:** changes `engine/core/platform.h`, `engine/core/windows.cpp`, `tests/unit/platform.cpp`.

```cpp
class Program {                                // one this process started, with no console window. Ended when this goes
public:
    static Result<Program> start(const std::filesystem::path& file, const std::vector<std::string>& arguments);
    std::optional<std::string> line(double seconds);   // the next line it prints, or none when the time is up or it has ended
    std::optional<int> wait(double seconds);           // its exit code, or none while it still runs
    void stop();                                       // ends it at once
    void leave();                                      // it runs on after this goes
    uint32_t pid() const;
};
```

A program can still open a window of its own, as the game does under Play. Look up each Windows call in Microsoft's documentation.

Tests:

```cpp
TEST_CASE("a started program's lines arrive as it prints them") {}
TEST_CASE("a started program is gone once nobody holds it, unless it was left") {}
TEST_CASE("starting a program that isn't there is refused") { /* notFound, path is the file */ }
```

Commit: `Start another program and read what it prints`

---

## The hub

The hub's methods after this part. A reading method changes no file, no seq and no world, and a presence method is neither reading nor writing.

| Method | Kind | Params | Result | Job |
| --- | --- | --- | --- | --- |
| `scene.read` | reading | `scene` | `id`, `name`, `seq`, `hash`, `objects` | 6 |
| `presence.join` | presence | none | `maker`, `slot` | 7 |
| `presence.tell` | presence | optional `scene`, `camera`, `selection` | `makers`, without the asker | 7 |
| `presence.say` | presence | `text` | nothing | 7 |
| `presence.list` | presence | none | `makers` | 7 |
| `history` | reading | none | `undo`, `redo` | 8 |
| `scene.writers` | reading | `scene`, optional `objects` | `seq`, `recent`, `objects` | 9 |
| `asset.add` | writing | `file` | `id` | 10 |
| `asset.remove` | writing | `id` | nothing | 10 |
| `asset.list` | reading | none | `assets` | 10 |
| `object.move` | writing | `id`, `parent`, optional `transform` | nothing | 53 |

Every writing method also takes an optional `step`, from job 8.

### Job 6: A scene as of one seq

Stage 0's runner loads a scene from its files and then asks for `changes`, and nothing says from which seq. A change that lands between the two is applied twice or missed. In a level where somebody is always writing, that's the usual case. `scene.read` closes it. It gives the scene as the hub holds it and the seq that's true at, both taken under the hub's one lock. The design's "level as it stood at one point in the hub's order" is this.

**Files:** changes `engine/hub/hub.h`, `engine/hub/hub.cpp`, `engine/project/files.h`, `engine/project/files.cpp`, `tests/unit/hub.cpp`, `tests/unit/files.cpp`. Creates `tests/together/read.cpp`. The two in `project` are Foundation's.

```cpp
// engine/project/files.h. Puts what scene.read gives as objects into an empty world, parents first.
Result<Ok> fill(World& world, const Json& objects, const Migrations& migrations);
```

`objects` is a map from each object's ID to what `object.get` gives for it, without `id`. `hash` is `hex(hub.hash(scene))`. `scene` is an ID or a name, and a scene that isn't there is `notFound`.

An instance of a prefab is the case to be careful with. `put` refuses a record that has a prefab, and a client has no files to find the prefab in. `scene.read` gives every object of an instance as a plain record, its values as the world holds them, with no `prefab` and no `overrides`. A client's world then never knows what was an instance, and it doesn't need to: a later `object.set` on an inner object applies to it like any other. For the two worlds to hash the same, `hash(world)` has to leave out the link to the prefab and the overrides. Task 13's notes say it does, and ask for a test of it.

A change that makes an instance after the read is different. `object.create` with a `prefab`, and `prefab.create`, can't be applied without the prefab's file. A client that meets either one reads the scene again. Job 14 builds that. It costs every client one read each time somebody places a prefab, and the report's timing says whether that's too much.

`changes` gains two things a reader of it can't work out. Each entry has `at`, the hub's clock when it was applied, in seconds since 1970, UTC. And any entry that replaced a value its earlier maker was told about has `replaced`, the same as its own maker was given. For a set that's `by` and `value`. Task 12's first commit has a delete and a removed component tell the earlier maker as well, and a delete can take values from several makers at once. Its shape isn't settled yet. `replaced` follows whatever that job chose, and names every maker who was told.

An answer over 8 MiB can't be read, as `parse` stops there. By a rough count of what an object takes, that's a scene of somewhere between 20,000 and 35,000 objects. `scene.read` refuses a bigger one with `range`, path `scene`, and says so in words.

Tests:

```cpp
TEST_CASE("a scene read gives every object and the seq it's true at") { /* samples/minimal: three objects, seq 0 */ }
TEST_CASE("a world filled from a read hashes as the read says") {}
TEST_CASE("a read taken while eight makers write catches up to the hub") {
    // Eight threads, 200 object.set each. A ninth calls scene.read 50 times. For each read: fill a world, apply
    // changes since its seq through Commands::apply once the writers finish, and compare with hub->hash(scene).
}
TEST_CASE("a scene with a prefab's instance in it reads into the same world") { /* no record has prefab, and the hash matches */ }
TEST_CASE("a set on an instance's inner object applies to a world filled before it") { /* the hashes match after */ }
TEST_CASE("a change says when it was applied") { /* at is between the test's own clock before and after */ }
TEST_CASE("a set that replaced a value says whose it was") { /* by "wren", value 300.0 */ }
TEST_CASE("a delete that took two makers' values names them both") {}
TEST_CASE("a scene too large for one answer is refused") { /* range, path "scene" */ }
TEST_CASE("reading a scene changes no file and no seq") {}
TEST_CASE("a scene that isn't there is refused") { /* notFound, path "scene" */ }
```

The report gives the time to read 10,000 objects over HTTP and the size of the answer, since the editor's start budget spends the time.

Commit: `Give a scene whole, as of one seq`

### Job 7: Presence

Seeing where the others are is half of what a shared level is for, and an agent has no camera to show. The hub keeps a place for each maker, works out an agent's from what it reads and changes, and saves none of it.

**Files:** creates `engine/hub/presence.h`, `engine/hub/presence.cpp`, `tests/unit/presence.cpp`. Changes `engine/hub/hub.h`, `engine/hub/hub.cpp`, `apps/cli/main.cpp`, `tests/unit/hub.cpp`, `tests/cli.ps1`.

```cpp
struct Sighting {                       // where one maker is, as the others are shown it
    std::string maker;
    int slot = 0;                       // the order the hub met it in, which picks its colour
    Id scene;
    Json camera;                        // centre, distance, turn, tilt and angle. Null for a maker with no view
    std::vector<Id> selection;
    std::vector<Id> trail;              // the objects it last read or changed, newest first
    std::string saying;                 // what it says it's doing
    double age = 0;                     // seconds since it was heard from
};

class Presence {                        // nothing here locks, and it never reads a clock
public:
    std::string join(const std::string& maker, double now);   // the name an editor is to go by
    void tell(const std::string& maker, Id scene, Json camera, std::vector<Id> selection, double now);
    void say(const std::string& maker, std::string text, double now);
    void touched(const std::string& maker, Id scene, Id object, double now);
    std::vector<Sighting> list(double now) const;   // by name
};
```

The hub calls `touched` for every object a command names or makes, whether the command reads or writes. That's how an agent gets a place with no camera. A program that only follows `changes` names no object and never appears.

A `camera` says what the view turns round and from how far, as the editor's own `Orbit` does (job 32): `centre` in metres, `distance`, `turn` and `tilt` in degrees, and `angle`, the view's height. Somebody following can then take the same orbit. A camera's position can be worked out from these, and the centre can't be worked out from a position.

Two editors opened under one name would share a camera and an undo stack. An editor calls `presence.join` once when it opens. If an editor by that name has joined or told a camera in the last `cameraLife`, the hub hands out the name with a space and `2` after it, then a space and `3`. It decides under its lock, and two that open together get different names.

`list` leaves out a camera not told for `cameraLife` (3 seconds) and a maker not heard from at all for `markerLife` (30 seconds). The design says "a few seconds" for a client that stops sending. An agent thinks for longer than that between commands, so its marker gets the longer figure, and that's my guess to confirm. `trail` holds 8. A `saying` is at most 120 characters and a `selection` at most 256 objects, and more is `range`. A selection that names an object somebody deleted a moment ago is kept without it. `makers` in a result is a map keyed by the maker's name.

With no hub running, all four methods are `busy` with `needs a running hub`. The command line decides that from a list in `apps/cli/main.cpp`, and the four go on it.

Tests:

```cpp
TEST_CASE("telling where you are takes no seq and writes no file") { /* seq, the folder, changes and the scene's hash all as before */ }
TEST_CASE("an agent sits at what it last read or changed") { /* otis gets the lamp, sets the door: trail is door, lamp */ }
TEST_CASE("somebody who only follows changes isn't listed") {}
TEST_CASE("a camera not told for three seconds is gone") { /* Presence alone, now 0.0 then 3.1: camera null, maker still listed */ }
TEST_CASE("a maker not heard from for thirty seconds is gone") {}
TEST_CASE("each maker keeps the slot it was met in") { /* remy 0, otis 1, and remy still 0 after otis leaves */ }
TEST_CASE("two editors joining at once under one name get two names") { /* over HTTP from two threads: "alex" and "alex 2" */ }
TEST_CASE("a name is free again once its editor has been gone three seconds") {}
TEST_CASE("a selection naming a deleted object is kept without it") {}
TEST_CASE("a saying over 120 characters is refused") { /* range, path "text" */ }
TEST_CASE("a camera with a part missing is refused") { /* mismatch, path "camera" */ }
TEST_CASE("eight makers telling at once all show in each other's list") { /* over HTTP, 50 tells each */ }
```

`tests/cli.ps1` gains one case: with no hub, `orrery presence.list` exits 1 and prints `needs a running hub`.

Commit: `Show makers where the others are, and save none of it`

### Job 8: Undo steps and names

Everybody sees a drag while it's being made. A person dragging a gizmo or a slider sends up to thirty `object.set` a second, and one undo has to take the whole drag back.

**Files:** creates `engine/command/title.h`, `engine/command/title.cpp`, `tests/unit/title.cpp`. Changes `engine/hub/undo.h`, `engine/hub/undo.cpp`, `engine/hub/hub.h`, `engine/hub/hub.cpp`, `apps/cli/main.cpp`, `tests/unit/hub.cpp`.

```cpp
std::string title(const Command& command, const World& before);   // what an undo of it is called
```

A writing command may carry `step`, any text up to 64 characters. When the maker's newest undo entry was made under the same step, the command joins that entry. The hub takes `step` off before it applies the command, and it isn't in the log.

An entry that already reverses a path keeps its older value for that path and drops the new one, so a drag of 300 sets is reversed by one command. The rule for a conflict doesn't change: if another maker wrote any path the entry touched, undo is `conflict` and changes nothing.

| Command | Title |
| --- | --- |
| `object.set` on `transform.position`, `.rotation`, `.scale` | `Move Lamp`, `Rotate Lamp`, `Scale Lamp` |
| `object.set` on `name` | `Rename Lamp`, with the name it had |
| `object.set` on `parent` | `Move Lamp under Table`, or `Move Lamp to the top` |
| `object.set` on anything else | `Set Lamp light.lumens` |
| `object.create`, `object.delete` | `Create Lamp`, `Delete Lamp` |
| `object.add`, `object.remove` | `Add light to Lamp`, `Remove light from Lamp` |
| `prefab.create` | `Make a prefab of Lamp` |
| `asset.add`, `asset.remove` | `Add box.glb`, `Remove a model` |
| `scene.create` | `Create scene Hall` |

`asset.remove` carries only an ID, and a world holds no assets to find the file's name in. Neither asset command can be undone in this stage (job 10), and their titles are for the activity panel.

Every entry in `changes` gets its `title` too, beside job 6's `at`. The hub works it out before it applies the command, while the object still has the name it had. An editor that opens late has no earlier world to ask, and couldn't otherwise say what was done, or name an object that has since been deleted.

An entry is called after its first command. When a step reaches a second object, the object's name becomes a count: `Move 3 objects`. `history` gives the asking maker's next `undo` and `redo` as titles, each empty text when there's none. With no hub it's `busy`, as `undo` is.

Tests:

```cpp
TEST_CASE("each kind of command has its title") { /* the table above, row by row */ }
TEST_CASE("three hundred sets under one step undo as one") { /* lumens back to 800.0, and history's undo is the command before the drag */ }
TEST_CASE("redo after undoing a step puts the last value back") {}
TEST_CASE("a command with no step between two with the same step starts a new entry") {}
TEST_CASE("another maker's write during a step makes its undo a conflict") { /* and the value stays theirs */ }
TEST_CASE("a step that moves three objects is called by their count") { /* "Move 3 objects" */ }
TEST_CASE("history is empty text for a maker who has done nothing") {}
TEST_CASE("every change has its title, a delete's with the name the object had") {}
TEST_CASE("a step isn't in the log") { /* changes shows the set with no step in its params */ }
TEST_CASE("a step over 64 characters is refused") { /* range, path "step" */ }
```

Commit: `Fold a drag into one undo and name every step`

### Job 9: Who last changed what

A check in a shared level can fail on something a neighbour has half made, and the design says its report names the maker who last changed each object it failed on. The hub already records who wrote each value, for notices. `scene.writers` lets a client ask.

**Files:** changes `engine/hub/hub.h`, `engine/hub/hub.cpp`, `engine/hub/notices.h`, `engine/hub/notices.cpp`, `tests/unit/hub.cpp`.

`objects` is a map keyed by object ID, for the IDs asked for in `objects`, or every object when none are asked for. Each holds the `maker`, the `path` and the `seq` of the latest write to that object. An object nobody has written is left out. After an undo, a value belongs again to whoever had written it before, and `objects` names that maker.

`recent` lists the newest writes to the scene, newest first, up to `recentLimit`, 20. Each has its `maker`, `method`, `path` and `seq`, and the `object`'s ID and `name`. A run of writes by one maker to one path of one object counts once, or a single drag would fill the list. An undo is listed under the maker who undid.

The log holds a change's method, params and title, and a deleted object's name isn't there by itself. The hub has to keep these entries itself as changes go in, with each object's name as it was.

The hub keeps this in memory, so it goes back as far as the hub's start and no further. Before that, Git knows. `outside` is a maker here like any other. The result also carries the hub's `seq`.

Tests:

```cpp
TEST_CASE("the last maker to write an object is named with the path they wrote") { /* remy then otis on the lamp: otis, "light.lumens" */ }
TEST_CASE("an object nobody has written since the hub started is left out") {}
TEST_CASE("the newest writes are listed newest first, twenty at most") { /* three makers, thirty writes to different paths */ }
TEST_CASE("a drag of three hundred sets is one of the newest writes") { /* the lamp otis turned blue before it is still listed */ }
TEST_CASE("a delete is listed with the name the object had") { /* in recent */ }
TEST_CASE("a file edited by hand is listed under outside") { /* leans on Task 12 */ }
TEST_CASE("an undone value is its earlier maker's again, and the undo is listed under who undid") {
    // wren sets 300, otis sets 450, otis undoes: objects names wren, and recent's newest names otis.
}
TEST_CASE("asking who wrote changes no file and no seq") {}
TEST_CASE("asked while eight makers write, every answer names somebody who had written") { /* by the seq the answer carries */ }
```

Commit: `Say who last changed each object in a scene`

### Job 10: Models in the hub

A model has to reach every open editor and running game when somebody adds it, and again when its source is exported from Blender a second time. The design's evidence from Zombies2 is mostly about that second wait. Job 47 gave the project its models. This job gives them to the hub.

**Files:** changes `engine/hub/hub.h`, `engine/hub/hub.cpp`, `engine/hub/watch.h`, `engine/hub/watch.cpp`, `tests/unit/hub.cpp`, `tests/together/watch.cpp`. Leans on Task 12 for files changed outside.

`asset.add` gives a file in the project an ID, by `Project::addAsset`. Its `file` is a path from the project's root with forward slashes. The refusals are `addAsset`'s. `asset.list` gives a map from ID to `file` and `kind`, and `kind` is `model`. `asset.remove` takes the ID away and leaves the source. While a mesh still uses the model it's refused as `conflict`, and `detail` says how many objects do. A `mesh.model` set to an asset the project doesn't have is `notFound`.

Both writing methods take a seq and appear in `changes`, `asset.add` with the new ID filled in. Neither belongs to a scene, and their entry's `scene` is empty text. They aren't undone in this stage: an undo entry holds one scene and commands for its world, and an asset is in no world. Adding a model by mistake is put right with `asset.remove`.

When the source file of a model changes on disk, the hub logs one `asset.changed` with the `id`, from maker `outside`. Its title is `Change box.glb`, which the hub writes itself. It's an entry in `changes` and never a command, and sending it is `unknown`. A client that sees it asks `Models` to look at the source again. A small file that appears or goes outside the hub becomes `asset.add` or `asset.remove` from `outside`. Blender writes a file in several goes, and the watcher waits for it to go still, as it does for any other.

Tests:

```cpp
TEST_CASE("adding a model writes its ID beside it and shows in changes") { /* with an empty scene */ }
TEST_CASE("undo after adding a model takes back the command before it") {}
TEST_CASE("a mesh can't be given a model the project doesn't have") { /* notFound, path "mesh.model" */ }
TEST_CASE("a model that meshes still use can't be removed") { /* conflict, detail holds "3 objects" */ }
TEST_CASE("two makers adding one model at once get one ID between them") { /* one gets an ID, one is taken */ }
TEST_CASE("a model exported again is logged once as changed") { /* the source written in four goes, 20 ms apart */ }
TEST_CASE("asset.changed can't be sent") { /* unknown */ }
TEST_CASE("a model's small file added by a git pull is an add from outside") {}
```

Commit: `Tell every client when a model is added or exported again`

### Job 53: Moving an object under another

Dragging a row onto another in the tree has to leave the object standing where it was. With `object.set` that takes four commands, the parent and the three parts of the transform, and between them every maker and every running game sees the object in the wrong place. One command does it in one step.

**Files:** changes `engine/command/command.h`, `engine/command/command.cpp`, `engine/command/title.cpp`, `engine/hub/hub.cpp`, `engine/hub/undo.cpp`, `tests/unit/command.cpp`, `tests/unit/title.cpp`, `tests/unit/hub.cpp`.

`object.move` takes `id` and `parent`, an object's ID or null for the top. It sets the parent and works out the transform that keeps the object's pose, with `under` from job 2. The hub does it from the world as it stands at that moment, so a parent that somebody else is dragging is where the hub has it. With `transform`, a map with `position`, `rotation` and `scale`, it takes those values and works nothing out. That's what its undo sends, and the undo is then one command too.

It touches `parent` and whichever parts of the transform changed. The refusals are `object.set`'s on `parent`, such as `cycle`. An inner object of a prefab's instance is `invalid`. An object with no transform only changes parent. Its title is `Move Lamp under Table`, or `Move Lamp to the top`.

The hub has to know about the new command in three places.

The first is the log, which holds a command as it was sent. In a running game the systems move objects, so a runner that worked the transform out from its own world would get another answer than the hub's. `apply` gives the transform it used in its result, and the hub writes that into the command it logs, as it does the ID in `object.create`.

The second is undo. `Undo::allows` asks `under()` in `undo.cpp` what an entry would put something under, and that knows `object.create` and `object.set` on `parent` alone. It learns `object.move`, or an undo that ought to be a conflict would go through.

The third is telling the maker who lost a value. `Hub::object` looks for one on `object.set` alone. A move can replace the parent and three parts of the transform, each written by a different maker, and all of them are told. `replaced` names them in the shape job 6 follows.

Tests:

```cpp
TEST_CASE("an object moved under a turned parent stays where it stood") { /* its pose before and after, to 1e-9 */ }
TEST_CASE("moving an object is one change in the log") {}
TEST_CASE("undoing a move puts back the exact transform it had") { /* the same bytes in its file */ }
TEST_CASE("an object can't be moved under its own child") { /* cycle, and the world is as it was */ }
TEST_CASE("an inner object of an instance can't be moved out") { /* invalid */ }
TEST_CASE("an object with no transform moves and gains none") {}
TEST_CASE("the log holds the transform the hub worked out") { /* a second world whose table has moved by itself applies the change: the lamp's transform is the hub's */ }
TEST_CASE("undoing a move is a conflict once another maker has deleted the old parent") {}
TEST_CASE("a move that replaces Wren's position tells Wren") { /* one notice, and replaced names wren */ }
```

Commit: `Move an object under another without shifting it`

### Job 48: Three tests of Git's history

The design wants the hub to write Git's history in stage 2, and says nobody has built it. It asks for tests on a scratch repository before anything is built on the idea. They need nothing from stage 1, and an answer now is worth more than one later. This job builds no part of the engine.

**Files:** creates `prototypes/git-history` with a script for each test, and `reports/Three tests of the hub writing Git's history.md`.

Read section 8 of the design, History and review, and the last section of `reports/Version control in game engines.md` first. The scratch repository is a private one under the director's account, and it's deleted once the report is in. Nothing is pushed to Orrery's own. The makers in it are invented, and so are their email addresses, on a domain nobody owns such as `makers.invalid`. GitHub links a commit to an account by its email alone, and a made-up address on a real domain could be somebody's.

1. The way of committing. Two programs stand in for two makers and change objects at once for ten minutes, at the pace of two people dragging and typing. They write no files. Each hands every change, with its maker and the file's bytes, to a third program, which puts them in one order, writes the file and commits it, as the hub would. If that program read the files off the disk afterwards, one maker's commit could carry the other's newer line, and `git blame` would be wrong because of the script. It uses Git's low-level commands and an index of its own, never a scan of the folder, with the maker as author and the hub as committer. It pushes at most once every ten seconds, the pace GitHub's limits page recommends.

   The number of commits depends on when a run of changes ends. The research proposes a short pause, or another maker's change landing. With two people dragging at 30 changes a second each, that could cut a commit for almost every change. Do the ten minutes twice, once by that rule and once with a commit for each maker every few seconds. For each, count the commits and the loose objects, give the hour's figure worked out from them, and say what upkeep Git needs and when. Say whether `git blame` names the right maker for each line under both rules, and check that `git fsck` finds nothing wrong after a commit is killed partway.
2. Folder size. GitHub's page on repository limits gives 3,000 entries for one folder. Push a folder of 2,900 object files, then 3,100, then 10,000. Say whether each push is refused, warned about or taken, and what the site shows. A level is one folder of objects today, so the answer decides whether they need splitting.
3. Two snapshots promoted in a row. Do it once by squash and once by merge commit, on two pairs of branches, and say what the second pull request's list of changes shows each time.

The design has a fourth, a signed commit whose author isn't its committer. It's waiting for a reason to want signed commits, as it needs a signing key on the director's account.

Also find out whether a private repository on the director's plan can have the rule that lets only the hub push to a branch. The research didn't.

The report leads with whether stage 2 can build on the idea as the design has it. It gives each test's figures and says what each would change.

Commit: `Test how the hub would write Git's history`

---

## Models

### Job 47: Models in the project

glTF import has to turn a model's ID into a file, and every graphics job from the first mesh on waits for import. This is the part of that which needs no hub, and it's out on its own so that nothing graphical waits for the Hub department's jobs.

**Files:** changes `engine/project/project.h`, `engine/project/project.cpp`, `engine/project/validate.cpp`, `tests/unit/project.cpp`, `tests/unit/validate.cpp`.

```cpp
struct Asset { Id id; std::filesystem::path file; };   // the source file, from the root
// On Project:
std::vector<Asset> assets(const Migrations& migrations) const;   // by ID
Result<Ok> addAsset(const Asset& asset);                         // writes <file>.json beside the source
Result<Ok> eraseAsset(const std::filesystem::path& file);        // removes that file and leaves the source
```

A model in a project is a `.glb` or `.gltf` with a small file beside it that holds its ID. `addAsset` refuses a `file` as `invalid` when it has a drive, a leading slash or `..` in it, as `notFound` when no such file exists, as `mismatch` when it doesn't end in `.glb` or `.gltf`, and as `taken` when it has an ID already.

`validate` reports an object whose model is missing. It reports two files that carry one ID as `taken` on both, which is what copying a model with its small file gives. A new project's `.gitattributes` gains `*.glb binary`, `*.png binary` and `*.jpg binary`.

Tests:

```cpp
TEST_CASE("adding a model writes its ID beside it") { /* models/box.glb.json is {"id": "a_...", "v": 1}, byte for byte */ }
TEST_CASE("a path that climbs out of the project is refused") { /* "../box.glb", "C:/box.glb", "/box.glb": invalid */ }
TEST_CASE("a file that isn't a model is refused") { /* notes.txt: mismatch */ }
TEST_CASE("a model added twice is refused the second time") { /* taken */ }
TEST_CASE("erasing a model's ID leaves its source") {}
TEST_CASE("validate reports a mesh whose model has gone") { /* notFound, path "mesh.model" */ }
TEST_CASE("a model copied with its ID is reported on both files") { /* taken */ }
TEST_CASE("a small file that isn't JSON is reported and the other models still list") {}
```

Commit: `Give a model in the project an ID of its own`

### Job 52: The room

Every picture in this stage is of one small room, and so are the captures and the pass marks. It's data and no code, and having it early lets the jobs that draw share one scene.

**Files:** creates `samples/room` and `tests/unit/room.cpp`.

`samples/room` is a project with one scene, Room. Every mesh is `models/box.gltf`, a cube one metre a side centred on the origin, written as text with its data inside it. Its surface is coloured 0.8, 0.8, 0.8 with a metal of 0 and a roughness of 1. The metal has to be written out, because glTF takes a surface that doesn't say as fully metal.

| Name | Position | Scale | Component |
| --- | --- | --- | --- |
| Floor | 0, -0.05, 0 | 4, 0.1, 5 | mesh |
| Ceiling | 0, 3.05, 0 | 4, 0.1, 5 | mesh |
| Back wall | 0, 1.5, -2.55 | 4, 3, 0.1 | mesh |
| Left wall | -2.05, 1.5, 0 | 0.1, 3, 5 | mesh |
| Right wall | 2.05, 1.5, 0 | 0.1, 3, 5 | mesh |
| Table | 0, 0.75, -1 | 1.2, 0.05, 0.7 | mesh |
| Crate | 0.9, 0.25, 0.3 | 0.5, 0.5, 0.5 | mesh |
| Lamp | -0.3, 1.4, -1 | | light: point, colour 1, 0.72, 0.4, 800 lumens |
| Camera | 0, 1.6, 2.3 | | camera, as it comes |

Tests:

```cpp
TEST_CASE("samples/room has no problems") { /* validate is empty */ }
TEST_CASE("the room has nine objects, and seven of them are meshes of one model") {}
TEST_CASE("the room's files are as the engine writes them") { /* read and written back, the same bytes */ }
```

Commit: `Add a room to look at`

### Job 11: Baked models and the cache

Reading a model from its source is slow, and every runner and every editor needs the same ones. Each is baked once into a form that loads at a glance, in a cache every workspace on the machine shares. Shaders go in the same cache.

**Files:** creates `engine/asset/model.h`, `engine/asset/model.cpp`, `engine/asset/cache.h`, `engine/asset/cache.cpp`, `tests/unit/model.cpp`, `tests/unit/cache.cpp`.

```cpp
struct Vertex { float position[3], normal[3], tangent[4], uv[2]; };
struct Maps { int colour = -1, normal = -1, rough = -1, glow = -1; };   // which of the model's pictures, or none
struct Surface {
    float colour[4]{1, 1, 1, 1}, glow[3]{0, 0, 0};
    float metal = 0, rough = 1;
    Maps maps;
    bool cutout = false;
};
struct Part { uint32_t first = 0, count = 0; int surface = 0; };       // a run of indices drawn with one surface
struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Part> parts;
    std::vector<Surface> surfaces;
    std::vector<Picture> pictures;
    std::vector<std::string> skipped;   // what its file has and this stage leaves out, such as "2 skins"
    Box box;
};
std::vector<uint8_t> pack(const Model& model);
Result<Model> unpack(std::span<const uint8_t> bytes);

class Cache {                           // files every workspace on this machine shares. An entry is written once
public:
    explicit Cache(std::filesystem::path folder);
    Result<std::vector<uint8_t>> find(std::string_view key) const;
    Result<Ok> keep(std::string_view key, std::span<const uint8_t> bytes);
};
std::string key(std::string_view kind, std::string_view version, std::span<const uint8_t> source);
```

Whoever makes a `Cache` gives it a folder, and a test gives it one of its own. Job 19 finds the folder the programs share.

`key` is the kind, the version, the source's length and its `fnv`, as text a file can be named. The version is text because Slang's is. The engine has only FNV's 64 bits to hash with. Two different sources with the same key would show the wrong model with no error, and a stronger hash is a change to this one function.

`keep` writes beside the entry under a name with its process ID in it and swaps it in with `platform::replace`, so a reader finds the whole entry or none. Keeping a key that's there already is fine. Every entry ends in the `fnv` of its bytes. `find` gives `notFound` for an entry whose ending doesn't match, and the next `keep` replaces it. `unpack` gives `invalid` for bytes that aren't a whole model of today's version.

Tests:

```cpp
TEST_CASE("a model survives being packed and unpacked") { /* a box with two parts, two surfaces and a 2 by 2 picture, field by field */ }
TEST_CASE("a packed model cut short is refused") { /* every length from 0 to size - 1: invalid, and no crash */ }
TEST_CASE("a model packed by another version is refused") {}
TEST_CASE("an index past the last vertex is refused") { /* invalid */ }
TEST_CASE("what is kept is found") {}
TEST_CASE("an entry whose bytes were damaged isn't found") { /* flip one byte on disk: notFound */ }
TEST_CASE("two writers keeping one key at once leave one whole entry") { /* 16 threads, two Cache objects on one folder */ }
TEST_CASE("a writer killed partway leaves nothing to find") { /* a leftover temporary file: find is notFound, and keep then succeeds */ }
TEST_CASE("the same source gives the same key and one changed byte gives another") {}
```

Commit: `Bake models to a cache every workspace shares`

### Job 12: glTF import

A scene names a model by its ID, and something has to turn that into triangles without making the editor wait. This job reads glTF and keeps the models one program has open. Everything Graphics does after its first two jobs waits for it.

**Files:** creates `engine/asset/gltf.h`, `engine/asset/gltf.cpp`, `engine/asset/models.h`, `engine/asset/models.cpp`, `tests/unit/gltf.cpp`, `tests/unit/models.cpp`, and `tests/unit/models/` with the small files the tests read.

```cpp
Result<Model> import(const std::filesystem::path& file);   // a .glb, or a .gltf with the files it names

class Models {                          // the baked models one program has open
public:
    Models(const Project& project, const Migrations& migrations, Cache& cache);
    const Model* find(Id asset);        // null until it's ready. The first ask starts the import and returns
    Result<const Model*> wait(Id asset);
    void changed(Id asset);             // its source was exported again. find gives the old one until the new one is in
    std::vector<Error> faults() const;  // the models that wouldn't import or came in with something left out
};
```

`import` reads triangles only. Each node's transform is baked into its vertices, each primitive becomes a part, and each material a surface. Skins and clips are left out and named in `skipped`. A file that isn't glTF is `invalid` with the file's name in `path`. One that requires an extension we don't read (compressed meshes, compressed pictures) is `invalid` and names the extension. A source over `sourceLimit`, 1 GiB, is `range`. Pictures come in job 13, and until then a surface's maps stay at none.

`Models` bakes through the cache under the key `model`, version 1, and the bytes of the source with every file it names. It owns one thread that takes imports in the order they were asked for. `each` in `engine/core/jobs.h` shares work across the cores and waits for it, so the thread calls it for the work inside an import and nobody else waits. `find` never waits.

`faults` holds an `Error` for each model that wouldn't import, with its file in `path`. A model that came in without its skins is there too, as `unknown` with what was skipped in `detail`, and it draws as usual.

The programs call `changed` when `changes` brings an `asset.changed` from job 10: the runner in job 28 and the editor in job 42.

Look up each fastgltf call with Context7.

Tests:

```cpp
TEST_CASE("the box comes in as 24 vertices and 36 indices, half a metre each way") { /* box is {-0.5,-0.5,-0.5} to {0.5,0.5,0.5} */ }
TEST_CASE("a node's move is baked into its vertices") { /* a box moved 2 m along X in its file: box.least.x is 1.5 */ }
TEST_CASE("two primitives with two materials come in as two parts and two surfaces") {}
TEST_CASE("a material that doesn't say how metal it is comes in as fully metal") { /* glTF's own default, 1.0 */ }
TEST_CASE("a model with a skin and a clip says both were skipped") { /* skipped is "1 skin", "1 clip", and faults has one entry */ }
TEST_CASE("a file that isn't glTF is refused with its name") { /* invalid, path "models/notes.glb" */ }
TEST_CASE("a model that needs an extension we don't read says which") { /* detail holds "KHR_draco_mesh_compression" */ }
TEST_CASE("a glTF naming a buffer that isn't there is refused") { /* notFound, detail holds the buffer's name */ }
TEST_CASE("asking for a model returns at once and the model arrives") { /* find is null, then in time it isn't */ }
TEST_CASE("a second workspace finds the first one's bake") { /* the cache folder holds one entry after both */ }
TEST_CASE("a model exported again keeps drawing the old one until the new one is in") {}
TEST_CASE("a model that won't import is listed once and asked for no more") {}
TEST_CASE("closing with an import half done ends without waiting for the rest") {}
```

Commit: `Import a glTF model without making anybody wait`

### Job 13: A model's pictures

Without its pictures a model is one flat colour. This job brings them in, and the surfaces job after it draws them.

**Files:** changes `engine/asset/gltf.cpp`, `engine/asset/models.cpp`, `tests/unit/gltf.cpp`, `tests/unit/room.cpp`, `samples/room`.

`import` reads each picture a material names through `platform::decode` and fills the four maps. The pictures of one model are decoded across the cores with `each`. A picture wider or taller than `pictureLimit`, 4,096, is halved until it fits. A glTF's metal and rough picture goes in `maps.rough` as it is. A material's alpha mode `MASK` sets `cutout`. A picture that isn't there is `notFound` with its name, and one that won't decode is `invalid` with its name. The version in the model's cache key goes to 2.

`samples/room` gains `models/crate.gltf`, the box with a picture on it and a metal of 0, and the Crate points at it. `crate.png` is 4 by 4 pixels of white and mid grey squares, made with `platform::encode` and committed. Job 52's test of the room changes with it, to six meshes of one model and the Crate with its own.

Tests:

```cpp
TEST_CASE("the crate's surface points at its picture") { /* maps.colour 0, pictures[0] is 4 by 4, its first pixel 255, 255, 255, 255 */ }
TEST_CASE("a picture inside a .glb comes in the same as one beside a .gltf") {}
TEST_CASE("a model naming a picture that isn't there is refused with the picture's name") { /* notFound */ }
TEST_CASE("a picture that won't decode is refused with its name") { /* invalid */ }
TEST_CASE("a picture 8192 wide comes in 4096 wide") {}
TEST_CASE("one picture used by two surfaces is kept once") {}
```

Commit: `Bring a model's pictures in with it`

---

## The link and the window

### Job 14: A runner that starts in step

A runner started while others are writing has to begin from one agreed moment and miss nothing after it. The capture jobs, the editor's session and stage 2's checks all stand on this.

**Files:** changes `engine/link/link.h`, `engine/link/link.cpp`, `engine/sim/replay.h`, `engine/sim/replay.cpp`, `apps/runner/main.cpp`, `tests/unit/sim.cpp`, `tests/together/runner.cpp`. Leans on Task 14 for `Link`, `Sim::edit`, the runner's flags and its name.

```cpp
// engine/link/link.h
struct Start { Id scene; uint64_t seq = 0; std::string hash; Json objects; };   // objects as scene.read gives them, for fill
Result<Start> start(int port, std::string_view token, const std::string& maker, std::string_view scene);

enum class Reach { world, elsewhere, restart };
Reach reach(const Change& change, Id scene);   // what a change means to somebody holding that scene
```

`start` gives JSON and no records because `engine/link` includes only `core` and `command`. The runner and the editor each hand `objects` to `fill`, from job 6.

`reach` is `world` for a change to pass to `Commands::apply`. It's `elsewhere` for another scene's changes and for `asset.add`, `asset.remove`, `asset.changed` and `scene.create`, which no world holds. It's `restart` for `prefab.create`, and for `object.create` with a `prefab`, in this scene. After one of those a client calls `start` again. `Change` gains `at` and `replaced`, the two that job 6 adds.

With `hub`, the runner builds its world from `start` and makes its `Link` from `start.seq`. It reads no scene files. Both go out under the name Task 14 gives the runner. Its output gains `seq`, the seq it started from, and `world`, the hex of its world's hash. Task 14's `hash` is another number, as it has the tick and the random state in it.

Two new flags go with `hub`. `frozen` takes the level at that one seq and follows nothing after it, which is what a capture and, in stage 2, a check run in. `echo` prints one line the moment a tick has applied an edit: `{"edit": <seq>, "tick": <n>}`.

Task 14 already has a linked runner notice that its hub was restarted, read `.orrery/hub.json` again and begin from a full load of the files. Here that load becomes `start`, as it is when the runner opens. While there's no hub the runner keeps its world and keeps ticking, and it prints `{"hub": "gone"}` once.

A runner that is recording can't put a fresh start into a replay. When it meets a hub that has gone, or a `restart`, it ends with exit code 3 and its recording whole up to that tick. There's a second trap in recording from a live level. A replay starts from the scene's files as they are when it's played, and they have moved on. `Replay` gains `start`, the hash of the world it began from, and playing one over a world with another hash is `stale` and says the level has changed since. Before this, it would have ended in a wrong hash with no reason given. Keeping the level in the recording is left for stage 2, under "What the design left open".

Tests:

```cpp
TEST_CASE("a runner linked while eight makers write ends with the hub's scene") {
    // 200 sets from each of eight makers, the runner started partway through with pace=real. world in its output is hex(hub->hash(scene)).
}
TEST_CASE("a frozen runner holds the level as it stood at its seq") {
    // Started while eight makers write. Nobody can ask for a read at a seq that has gone by, so the test reads the scene before
    // it starts the runner, fills a world, applies changes up to the runner's seq and hashes that. world in the output matches.
}
TEST_CASE("a linked runner reads no scene files") { /* an object file broken on disk after the hub loaded it: no problems */ }
TEST_CASE("a prefab placed while a runner is linked shows in its world") { /* it starts again, and world matches the hub's */ }
TEST_CASE("a runner whose hub stops keeps ticking and starts again from the next hub's scene") { /* it reads no files, and a set made in the second hub is echoed */ }
TEST_CASE("a recording runner whose hub stops ends with code 3 and a whole replay") {}
TEST_CASE("a replay over a level that has changed since is refused") { /* stale, path "start" */ }
TEST_CASE("every edit is echoed once with the tick that applied it") { /* 50 sets, 50 lines, seq rising */ }
```

Commit: `Start a linked runner from the hub's own scene`

### Job 15: Time a live edit

An agent's change has 100 ms to show in a running game. This measures the first half of that, from the command to the tick, long before there's a window to show the rest.

**Files:** changes `bench/bench.cpp`, `docs/budgets.md`. Leans on Task 16 for `orrery bench` and `docs/budgets.md`.

`orrery bench liveEdit` starts a hub on `samples/minimal`, which has a lamp, and a runner with `hub pace=real echo`. It sends 100 `object.set` on the Lamp's lumens, 50 ms apart, and times each from sending to reading the runner's line for that seq. It reports the median and the 99th percentile. Until job 28 there's no window, and this first figure is the headless one, to the tick. Job 28 runs it again with a window, and that figure is the one the 100 ms budget judges.

Record the figure in `docs/budgets.md` whether or not it passes. If the headless figure is already over 100 ms, stop and report it with where the time goes.

Commit: `Measure a live edit reaching a running game`

### Job 16: A window

Two programs need a window: the running game and the editor. Both read the same input from it, and it's written once, by Runtime, for Editor to use as it stands.

**Files:** changes `engine/window/window.h`, `engine/window/window.cpp`. Creates `tests/unit/window.cpp`.

```cpp
struct Input {
    enum class Kind { key, text, pointer, button, wheel, size, scale, front, drop, close };
    Kind kind;
    std::string name;       // key: "K", "Escape", "Left". text: what was typed. drop: the file's path, as UTF-8
    bool down = false;      // key and button: pressed or let go. front: whether the window is the one in front now
    bool again = false;     // key: Windows repeated it, because it's being held
    bool ctrl = false, shift = false, alt = false;   // key, button and wheel
    int button = 0;         // 1 left, 2 middle, 3 right
    int clicks = 0;         // button: 2 for a double click
    double x = 0, y = 0;    // pointer, button, wheel and drop: pixels from the window's top left
    double notches = 0;     // wheel: over 0 is away from the person
};

enum class Pointer { arrow, text, across, updown, hand };

class Window {
public:
    static Result<std::unique_ptr<Window>> open(std::string title, int width, int height);   // in pixels, as width() gives
    std::vector<Input> poll();                  // what has happened since the last call. Never waits
    std::vector<Input> wait(double seconds);    // sleeps until something happens or the time is up
    int width() const;                          // in pixels, and 0 while minimised
    int height() const;
    double scale() const;                       // 1.0 at 100%
    void show(Pointer pointer);
    std::string pasted() const;                 // the text on the clipboard
    void copy(const std::string& text);
    void* handle() const;                       // the system's own window, for the device
};
```

`open` takes pixels at any screen scale. The laptop is at 150%, and a test that asks for 640 by 360 gets that many pixels there too. `size` and `scale` carry nothing, and whoever gets one asks the window. A pointer held down keeps reporting after it leaves the window, or a drag would end at the edge.

SDL3 is behind this header and appears in no other file. Look up each SDL call with Context7. `wait` is what lets an editor with nothing moving draw no frames.

Tests. Each is skipped on a machine where SDL can't open a window, by a `doctest::skip` on the case, and the report says whether CI is one.

```cpp
TEST_CASE("a window opened 640 by 360 is that many pixels") {}
TEST_CASE("closing a window gives one close") {}
TEST_CASE("a window made smaller gives its new size") { /* one size input, and width() agrees */ }
TEST_CASE("a window gives front when it comes forward and when it goes back") {}
TEST_CASE("waiting on a quiet window returns nothing") { /* 0.05 s, and it comes back */ }
TEST_CASE("a hundred windows opened and closed leave the process no bigger") { /* platform::memory() within 8 MB of the start */ }
```

Commit: `Open a window and say what happened in it`

---

## Graphics

The renderer's whole face, as it stands after its last job. The number after each line is the job that adds it, and two numbers mean the second changes it. Nobody outside Graphics calls the renderer until job 21 has settled these, so jobs 17 and 18 can use shorter ones.

```cpp
namespace orrery::render {

struct Gpu { std::string name; uint64_t memory = 0; bool traces = false, software = false; };
std::vector<Gpu> gpus();                                // every one here, the software one included                  17

// What a picture shows. light is lit as it was before bloom, the tone curve and anti-aliasing.
enum class Layer { lit, light, colour, normal };
class Eye;                                              // one view's buffers, and what it remembers of the last frame

class Renderer {
public:
    // 17 takes software alone, 18 adds the cache and 21 the models.
    static Result<std::unique_ptr<Renderer>> open(Models& models, Cache& cache, bool software = false);   // 17, 18, 21
    const Gpu& gpu() const;                                                                               // 17
    Result<bool> reload();                          // whether any shader had changed                        18
    void refresh(const World& world);                                                                     // 21
    void changed(const World& world, std::span<const Id> objects);                                        // 21
    std::unique_ptr<Eye> eye(int width, int height);                                                      // 21
    Result<Ok> draw(Eye& eye, const View& view, const Overlay& overlay = {}, Layer layer = Layer::lit);   // 21, 27
    Result<Picture> read(Eye& eye);                                                                       // 21
    Result<std::vector<Id>> ids(Eye& eye);          // the object at each pixel, row by row                  21
    Result<Picture> capture(const View& view, int width, int height, Layer layer = Layer::lit);           // 17, 21
    std::vector<Error> faults() const;                                                                    // 21
    Result<Ok> show(Window& window, Eye& eye);                                                            // 26
    Result<Picture> portrait(Id model, int size);                                                         // 54
};

}
```

`changed` takes the objects' IDs. A `Touch` says which field as well, and the renderer has no use for that and no business including `command`.

A second header is for `editor/ui` alone, which draws its panels with NVRHI on the same device. Job 26 writes it.

```cpp
// engine/render/device.h
namespace orrery::render {

nvrhi::IDevice& device(Renderer& renderer);
nvrhi::ITexture* picture(Eye& eye);                     // its finished picture, good until the eye is made again
struct Frame { nvrhi::ICommandList* list = nullptr; nvrhi::IFramebuffer* target = nullptr; int width = 0, height = 0; };
Result<Frame> begin(Renderer& renderer, Window& window);   // the window's next frame. busy for a window of no size
Result<Ok> present(Renderer& renderer, Window& window);    // and wait for the screen

}
```

Graphics jobs are cut small on purpose, since a renderer can pass every test and look wrong. All but one of them change the renderer's own files, and they go one after another.

### Job 17: A GPU and a blank capture

Everything that draws starts from a device that works and a picture read back from it. This job proves those two and draws nothing.

**Files:** changes `engine/render/renderer.h`, `engine/render/renderer.cpp`. Creates `engine/render/direct3d.h`, `engine/render/direct3d.cpp`, `tests/gpu/gpu.h`, `tests/gpu/renderer.cpp`.

`open` picks the GPU with the most memory that traces rays. With `software` set, or `ORRERY_SOFTWARE=1`, the system's software renderer counts. When none will do, it gives `notFound` with path `gpu` and detail `No graphics card here traces rays. Orrery needs an RTX 20-series, RX 6000, Arc or newer.` None of the ten error codes says "this machine can't", and `notFound` is the nearest.

In this job `capture` takes a width and a height, clears the target to 13, 13, 15 and gives it back. A size outside 16 to 8,192 a side is `range`. That colour stays for good as what shows where nothing is drawn, and the blank test lives on in job 21 as a scene with nothing in it.

Every later test that needs a GPU is written the way this job's are:

```cpp
TEST_CASE("a blank capture is the size asked for and one colour" * doctest::skip(!gpu())) {}
```

`gpu()` is in `tests/gpu/gpu.h`, asks once and remembers. doctest works out what to skip before `main` starts, and a test skipped this way is counted as skipped. One that looked for a GPU inside itself and returned early would be counted as passed.

Direct3D's debug layer is part of a Windows feature called Graphics Tools, and the laptop has it. On a machine without it, opening with `ORRERY_GRAPHICS_DEBUG=1` is `notFound` with path `debug` and says to add Graphics Tools under Windows' optional features. Look up each NVRHI call with Context7.

Tests:

```cpp
TEST_CASE("every GPU here is listed with whether it traces rays") { /* runs in CI. At least the software one, printed with MESSAGE */ }
TEST_CASE("with no GPU that traces rays, opening says so") { /* runs only where there's none: notFound, path "gpu" */ }
TEST_CASE("a blank capture is the size asked for and one colour") { /* 64 by 36, every pixel 13, 13, 15, 255 */ }
TEST_CASE("a capture 8 pixels wide is refused") { /* range */ }
TEST_CASE("opening and closing a renderer twenty times leaves no message from the debug layer") {}
```

Picture: `blank.png`, for the chief engineer.

Commit: `Find a GPU that traces rays and take a blank capture`

### Job 46: Ask the runner to draw

Whether CI can check a picture decides how much rests on the laptop. This asks GitHub's Windows runner directly, as soon as there's code that can ask.

**Files:** changes `docs/ci.md`, `.github/workflows/ci-build.yml`.

Job 17's first test prints every GPU the runner has and whether it traces rays. Read that from a CI run and write the answer into `docs/ci.md`. If the software renderer traces rays, set `ORRERY_SOFTWARE=1` in `ci-build.yml` for `tests/gpu` to run on it, and report how long the build takes with it. If it doesn't, say so to the chief engineer. The software renderer also comes as a NuGet package, and that's the director's to allow.

Commit: `Say whether CI's machine can draw`

### Job 18: Shaders

Compiling a shader takes long enough to notice, and somebody working on the look changes one all day. A shader is compiled once for the whole machine, and a changed one is drawn with no restart.

**Files:** creates `engine/render/shader.h`, `engine/render/shader.cpp`, `tests/gpu/shader.cpp`, `tests/gpu/shaders/triangle.slang`, `tests/unit/shader.cpp`. Changes `engine/render/renderer.h`, `engine/render/renderer.cpp`, and `CMakeLists.txt` to copy `shaders` beside the programs.

```cpp
class Shaders {
public:
    Shaders(std::filesystem::path folder, Cache& cache);
    Result<std::vector<uint8_t>> find(std::string_view file, std::string_view entry);   // compiled once and kept in the cache
    std::vector<std::string> stale() const;                                             // files changed on disk since they were compiled
};
```

A shader is compiled the first time it's asked for and kept in the cache under the key `shader`, Slang's version, and the bytes of the file with every file it includes. A second program, or a second start, compiles nothing. A shader that doesn't compile is `invalid`, with the file in `path` and the compiler's message and line in `detail`. `Renderer::reload` compiles what's stale. If one fails, the old one keeps drawing and the error comes back, and it isn't tried again until its file changes. No program calls `reload` in this job. Job 20 gives the runner a word for it. `ORRERY_SHADERS` names the folder to read, and a builder edits the files in the repository.

`capture` draws one triangle over the blank: corners at the top middle, bottom left and bottom right of the picture, coloured 255, 0, 0. The triangle is scaffolding. Its shader sits with the tests, and job 21 takes both out and moves the two reload tests to a red box. Look up each Slang call with Context7.

The first two tests run in CI, in `tests/unit/shader.cpp`. The rest are in `tests/gpu/shader.cpp`.

Tests:

```cpp
TEST_CASE("the triangle's shader compiles") { /* runs in CI: find gives bytes, and no GPU is opened */ }
TEST_CASE("a shader with a mistake says the file and the line") { /* runs in CI: invalid, detail holds "line 3" */ }
TEST_CASE("the triangle is red in the middle and blank in the top corners") { /* 64 by 36: (32, 24) is 255, 0, 0 and (2, 2) is 13, 13, 15 */ }
TEST_CASE("a second start compiles nothing") { /* the cache folder's entries are the same files with the same times */ }
TEST_CASE("a changed shader draws after a reload") { /* the triangle's colour edited to green, reload, (32, 24) is 0, 255, 0 */ }
TEST_CASE("a reload that fails keeps the old shader drawing") { /* reload is invalid and (32, 24) is still red */ }
TEST_CASE("two programs compiling one shader at once both get it") {}
```

Picture: `triangle.png`, for the chief engineer.

Commit: `Compile shaders from Slang once and reload them when they change`

### Job 21: Meshes

This is where the renderer first draws a level, and where its face settles for the runner and the editor to use. There's no light yet, on purpose. If a mesh is in the wrong place, it shows here.

**Files:** creates `engine/render/scene.h`, `engine/render/scene.cpp`, `engine/render/surface.cpp`, `shaders/surface.slang`, `tests/gpu/meshes.cpp`, `tests/gpu/models/red.gltf`. Changes `engine/render/renderer.h`, `engine/render/renderer.cpp`, `tests/gpu/renderer.cpp`, `tests/gpu/shader.cpp`, `tests/unit/shader.cpp`. Removes `tests/gpu/shaders/triangle.slang`.

`refresh` reads every object with a mesh and every light out of a world. `changed` reads only the objects it's given and whatever sits under them. A model that's still importing draws nothing and is asked for again on the next `refresh` or `changed`. One that won't import draws as a stand-in, a one metre box in a warning colour. `faults` gives everything `Models::faults` does.

`draw` fills an eye's buffers with each surface's colour, its normal, its depth and which object it belongs to. `Layer::colour` and `Layer::normal` put one of them in the picture, and `ids` gives the object at each pixel, with an empty ID where there's none. `Layer::lit` and `Layer::light` are the same as `colour` until job 22. `capture` becomes a fresh eye, drawn and read. `red.gltf` is the box with a surface coloured 1, 0, 0 and a metal of 0. The CI test that compiled the triangle's shader now compiles `shaders/surface.slang`.

Tests:

```cpp
TEST_CASE("a red box in front of the camera is red in the middle") { /* Layer::colour, 64 by 36: (32, 18) is 255, 0, 0 */ }
TEST_CASE("the face that looks at the camera has a normal toward it") { /* Layer::normal: (32, 18) within 1 of 128, 128, 255 */ }
TEST_CASE("the object at the middle pixel is the box, and at a corner there's none") {}
TEST_CASE("the nearer of two boxes is the one drawn") {}
TEST_CASE("a scene with nothing in it is blank") { /* every pixel 13, 13, 15, 255 */ }
TEST_CASE("a box moved by a command is drawn where it went") { /* after changed: its old place is blank */ }
TEST_CASE("a box under a moved parent goes with it") {}
TEST_CASE("an object whose model is still importing draws nothing and then draws") {}
TEST_CASE("a model that won't import draws a stand-in and is listed") { /* faults has one entry with its file */ }
TEST_CASE("a deleted object is gone from the next picture") {}
TEST_CASE("every mesh in the room draws") { /* wait for each, then ids holds the seven that the camera can see part of */ }
TEST_CASE("a changed surface shader draws after a reload, and a broken one leaves the old") {}
```

The room's camera may not see all seven meshes. Work out which it does from their positions, and write those into the test.

The report gives the time `refresh` takes on 10,000 boxes and `changed` takes for one. The editor's frame budget spends the second, and a running game spends the first on every frame (job 28).

Pictures: `room-colour.png` and `room-normal.png` of `samples/room` at 1280 by 720, for the chief engineer.

Commit: `Draw a scene's meshes`

### Job 19: Captures from a runner

An agent checks its work by looking at a picture of it, from the command line, while everybody else carries on. This gives it that picture, taken at one point in the hub's order, and tells it when a model it added won't import.

**Files:** changes `apps/runner/main.cpp`, `apps/cli/main.cpp`, `engine/core/platform.h`, `engine/core/windows.cpp`, `tests/links.ps1`. Creates `tests/together/capture.cpp`. The command line is Hub's, and the two in `core` are Foundation's.

`platform::cache()` gives the folder the programs share for baked models and shaders. It's the one `ORRERY_CACHE` names, or `Orrery\cache` under the local application data folder.

`orrery-run` gains `capture=<file.png> camera=<name or ID> size=<width>x<height>` and an optional `at=<tick>[,<tick>...]`. With no `at` it takes one capture after the last tick. With several ticks, each file's name gets the tick before `.png`. It waits for the scene's models before the first capture. The output gains `gpu`, `captures`, each with its `file`, `tick` and `ms`, and `faults`, the renderer's list with each one's `code`, `path` and `detail`. The runner opens no GPU until the first capture is due, and a run with no `capture` never opens one.

`orrery capture scene=<...> camera=<...> size=<...> out=<file> [tick=<n>]` starts a runner with those and passes its answer on. When a hub is running, the runner is started with `hub frozen`, so the capture is of the level at one seq, and the answer gives that seq. With no hub it reads the files. Exit code 2 means no GPU.

A capture is written beside its file and swapped in, and a reader finds a whole PNG or the one before. Refused before a GPU is opened: a `size` outside 16 to 8,192 (`range`), a camera that isn't in the scene (`notFound`), an object with no camera (`mismatch`), a folder for `out` that doesn't exist (`notFound`).

This is the first job in which the runner calls the renderer. `tests/links.ps1` gains the check job 1 couldn't make for it: `orrery-run.exe` lists `slang.dll` and `d3d12.dll` only under delay-loaded imports.

Tests:

```cpp
TEST_CASE("a capture is a PNG of the size asked for") { /* 320 by 180 of samples/room, decoded */ }
TEST_CASE("a run with no capture opens no GPU") { /* runs in CI: the output has no gpu */ }
TEST_CASE("a capture with a size of nothing is refused before a GPU is opened") { /* runs in CI: range, exit 1 */ }
TEST_CASE("a capture from a camera that isn't there is refused") { /* runs in CI: notFound */ }
TEST_CASE("ten captures in one run are each whole") { /* at=1,2,...,10: ten files, each decodes */ }
TEST_CASE("a capture taken while eight makers write is of the level at the seq it names") {
    // Worked out as job 14's frozen test does: an earlier read, and changes up to the seq in the answer.
}
TEST_CASE("two runners capturing at once both get a whole picture") { /* the same picture, as the level is the same */ }
TEST_CASE("a capture of a level with a broken model says which") { /* faults has the file, and the exit code is 0 */ }
TEST_CASE("a capture over an old one leaves no half file") { /* a reader looping on decode while 20 captures replace it never fails */ }
TEST_CASE("on a machine with no GPU the runner exits with code 2 and one sentence") { /* runs only where there's none */ }
```

Commit: `Take captures from a runner`

### Job 20: Time a capture and a shader reload

Three of the stage's six budgets are about captures and shaders. Measuring them while a capture is only flat meshes says how much room is left for the light.

**Files:** changes `bench/bench.cpp`, `docs/budgets.md`, `apps/runner/main.cpp`, `tests/together/capture.cpp`. The runner is Runtime's.

`orrery bench` is part of `orrery.exe`, which links no renderer, and until now no program calls `Renderer::reload`. This job gives `orrery-run` a word for it. With `reload`, and `camera=` and `size=` as for a capture, the runner opens the renderer on its first tick and calls `reload` four times a second. When a shader has changed it draws a frame with it and prints `{"reload": true, "ms": <n>}`, the time from calling `reload` to that frame being finished on the GPU. A shader that doesn't compile is printed once, with its file and the compiler's message. Somebody working on the look uses the same word, and once job 28 is in they watch the change in a window.

`shaderReload` copies `shaders` to a folder of its own, names it in `ORRERY_SHADERS`, and starts `orrery-run` on `samples/room` with `reload pace=real` through `Program`. Ten times it changes a number in a comment in `surface.slang`, so that the cache has never seen those bytes, and reads `ms` from the line. The time from saving the file to reading the line goes beside it with no budget, as that's what a person waits.

Add `firstCapture`, `laterCapture` and `shaderReload` to `orrery bench`, measured as the table under Global Constraints says on the laptop while it's quiet, and run stage 0's `runnerStart` again now that the runner links `render`. At this point a capture has no light in it, and these are floors. If a floor already misses, the budget can't be met and the director hears now. Jobs 49, 23 and 25 each run `tools/dev.ps1 bench laterCapture` and `firstCapture` and give the figures in their reports, and a miss there is reported the same way.

Report `laterCapture` with two runners capturing at once as well, with no budget. The design marks several runners sharing one GPU as not measured.

Record them all in `docs/budgets.md` with the GPU's name.

Tests, in `tests/together/capture.cpp`. Both need a GPU:

```cpp
TEST_CASE("a shader saved while a runner has reload on is drawn with no restart") { /* one line, with its ms */ }
TEST_CASE("a broken shader is named once and the runner keeps ticking") { /* mended, it gives a reload line */ }
```

Commit: `Measure a capture and a shader reload`

### Job 26: Drawing into a window

A running game and the editor both show the renderer's picture in a window, and the editor draws its panels over it on the same device. The whole editor waits on this job, which is why it comes ahead of the light.

**Files:** changes `engine/render/direct3d.h`, `engine/render/direct3d.cpp`, `engine/render/renderer.h`, `engine/render/renderer.cpp`. Creates `engine/render/device.h`, `tests/gpu/window.cpp`.

`show` puts an eye's picture in a window and waits for the screen. It's made of the four things in `device.h`: a window's next frame, the eye's picture, a copy and `present`. The window's buffers follow its size. A window of no size is shown nothing.

A GPU can be taken away while a program runs, by a driver update or a laptop changing cards. Direct3D calls it device removed. From then on every call gives `notFound` with path `gpu` and detail `The graphics card was reset or taken away. Start this again.` The runner prints that and exits with code 2. The editor shows it and does the same, and nobody's work is lost, since the hub wrote every change as it was made. Carrying on with a new device is left until somebody meets this often enough to mind.

A test can't include Direct3D's headers, by job 5's rules, so `direct3d.h` gains the way to try this:

```cpp
void lose(Renderer& renderer);   // takes its GPU away, for a test. No Windows type in it
```

Tests:

```cpp
TEST_CASE("a window shows what a capture shows") { /* read the eye after show: the same as capture, within 1 */ }
TEST_CASE("a window made smaller is drawn at its new size the next frame") {}
TEST_CASE("a window of no size is shown nothing, and draws again when it has one") {}
TEST_CASE("a window closed between draw and show is no error") {}
TEST_CASE("a renderer whose GPU has gone says so on every call") { /* taken away with lose, which uses Direct3D's own call for testing this. Look it up */ }
```

Commit: `Draw into a window`

### Job 22: A sun and traced shadows

The design's largest graphics choice is to trace every shadow and draw no shadow maps. A sun alone is the least that proves it, with one light, one ray a pixel and a shadow whose length can be worked out on paper.

**Files:** creates `engine/render/trace.h`, `engine/render/trace.cpp`, `engine/render/light.cpp`, `shaders/light.slang`, `tests/gpu/lights.cpp`. Changes `engine/render/renderer.cpp`, `engine/render/scene.h`, `engine/render/scene.cpp`.

Every mesh goes into one ray tracing scene. A model's own structure (its bottom-level acceleration structure) is built once. The list of where each one sits (the top-level one) is rebuilt every frame. `Layer::light` lights each pixel and traces one ray toward the light, with a ray query, to find out whether the light can see it. `Layer::lit` is the same until job 24.

- A sun gives `lux` along its own -Z.
- A surface reflects a light as the glTF specification's own lighting sums say, with `rough` 1 and `metal` 0 until job 23.
- A shadow ray starts `bias`, 1 mm, off the surface along its normal.
- The picture is the light times `1 / (1.2 * 2^exposure)`, as sRGB.

A test works out what it expects from these published sums, written out in the test. It doesn't call the renderer's own code to get them, and it reads `Layer::light`, which no later job changes.

Tests:

```cpp
TEST_CASE("a floor under a sun is as bright as the sums say") { /* 45 degrees up, exposure 14, within 2 */ }
TEST_CASE("a sun's shadow is as long as its angle says") { /* a 1 m box under a sun 45 degrees up: the shadow ends 1 m out, within 2 pixels */ }
TEST_CASE("the floor inside a box's shadow is black") { /* 0, 0, 0 */ }
TEST_CASE("turning the sun turns the shadow") {}
TEST_CASE("a mesh added after the first frame casts a shadow in the next") {}
TEST_CASE("a scene with no light is black") {}
```

Picture: `sun.png`, a table and a crate on a floor under a low sun at 1280 by 720, for the director. It's the first traced shadow.

Commit: `Light the scene with a sun and trace its shadow`

### Job 49: Lamps and spots

Zombies2's rooms are lit by candles and lamps, and the stage's pass mark is a lamp changing colour. This job adds the lights a room has.

**Files:** changes `engine/render/light.cpp`, `engine/render/scene.cpp`, `engine/render/renderer.cpp`, `shaders/light.slang`, `tests/gpu/lights.cpp`.

- A point light of `lumens` shines `lumens / (4 * pi)` candela every way. A spot shines `lumens / (2 * pi * (1 - cos(cone / 2)))` inside its cone and nothing outside, easing off over the last tenth of the angle. Both fall off with the square of the distance.
- Every light gets its own shadow ray at each pixel it can reach.
- A frame lights from at most `lightLimit`, 64, lights. Past that it takes the nearest to the camera and lists a fault. The number is my guess.

Tests, on `Layer::light`:

```cpp
TEST_CASE("a floor a lamp can see is as bright as the sums say") { /* the room's floor at {-1.2, 0, -1.5}, within 2 */ }
TEST_CASE("the floor under the table is black") { /* the room's floor at {0, 0, -1}: 0, 0, 0 */ }
TEST_CASE("moving the lamp moves the shadow") { /* lamp to {1.5, 1.4, -1}: the floor at {0, 0, -1} is lit */ }
TEST_CASE("a lamp turned blue lights the floor blue") { /* colour {0, 0, 1}: red and green are 0 where it's lit */ }
TEST_CASE("a spot lights nothing outside its cone") {}
TEST_CASE("two lamps light a floor with the sum of both") { /* within 2 */ }
TEST_CASE("with sixty-five lights the nearest sixty-four are used and a fault says so") {}
```

Run `tools/dev.ps1 bench laterCapture` and `firstCapture`.

Picture: `room-lit.png` at 1280 by 720, for the director. The first tier has no bounced light, and the picture is black wherever the lamp can't see. Say that when you show it.

Commit: `Light a room with lamps and spots`

### Job 27: Outlines and lines

The viewport shows a selection as an outline, and a gizmo, a grid and a colleague's camera as lines. They're drawn by the renderer, and so they show in captures.

**Files:** creates `engine/render/overlay.cpp`, `shaders/overlay.slang`, `tests/gpu/overlay.cpp`. Changes `engine/render/renderer.h`, `engine/render/renderer.cpp`.

`draw` takes an `Overlay` and puts it over the finished picture. Whatever later jobs add to the picture goes in before it, and an outline is never bloomed or smeared. A stroke's `width` is in pixels. A stroke drawn `through` shows at a third of its strength where something is in front of it. An outline is a line 2 pixels wide round an object's shape on screen, with everything under it in the tree. An outline for an object that isn't in the scene draws nothing.

Tests:

```cpp
TEST_CASE("an outlined box has the outline's colour outside its edge") { /* 1 pixel out is the colour, 5 pixels out is the wall */ }
TEST_CASE("an outline goes round a parent and its children as one shape") {}
TEST_CASE("a stroke behind a wall shows faintly when drawn through and not at all otherwise") {}
TEST_CASE("a stroke three pixels wide covers three pixels") {}
TEST_CASE("an outline of an object that has gone draws nothing") {}
TEST_CASE("an empty overlay changes no pixel") {}
```

Picture: `room-outline.png`, the table outlined in the accent with three axis lines at its middle. The director sees it with job 38's.

Commit: `Draw outlines and lines over the picture`

### Job 23: Surfaces

Until now everything is matt grey. This is where wood, metal and glowing things start to look like themselves.

**Files:** changes `engine/render/surface.cpp`, `engine/render/scene.h`, `engine/render/scene.cpp`, `engine/render/light.cpp`, `shaders/surface.slang`, `shaders/light.slang`. Creates `tests/gpu/surfaces.cpp`, and files under `tests/gpu/models/` for a picture, a relief and a glow.

A surface now draws with its four maps and its `metal`, `rough` and `glow`. Pictures get their smaller copies (mipmaps) when they're sent to the GPU, and are read with anisotropic filtering, which stays sharp on a floor seen at a slant. A surface with no tangents works its relief (its normal map) out from the picture's own slope. A cut-out surface leaves out what its colour's alpha puts under a half, and still casts a whole shadow.

Tests:

```cpp
TEST_CASE("a pictured face shows its picture") { /* Layer::colour: a white square of the crate is 255, 255, 255 and a grey one 128, 128, 128, within 1 */ }
TEST_CASE("a relief that leans toward +X turns the normal toward +X") { /* Layer::normal: red over 128 there, and under 128 where it leans away */ }
TEST_CASE("a relief that leans up turns the normal up") { /* green over 128. A flipped green fails here */ }
TEST_CASE("a glowing surface shows with no light in the scene") {}
TEST_CASE("a shiny face's highlight is brighter than a rough one's") { /* Layer::light, the brightest pixel of each */ }
TEST_CASE("a cut-out surface shows what is behind its holes") {}
TEST_CASE("a picture seen from far away doesn't sparkle") { /* a 256 square checker 40 m off: no pixel is pure white or pure black */ }
```

Job 49's numbers on `Layer::light` still pass, since the box's metal is 0 and its roughness 1. Run `tools/dev.ps1 bench laterCapture` and `firstCapture`.

Picture: `room-surfaces.png`, for the director, with the crate close enough to read.

Commit: `Draw surfaces with their colour, relief and shine`

### Job 24: Exposure, bloom and tone

A lamp is thousands of times brighter than the shadow beside it, and a screen isn't. How the picture fits one into the other sets the look more than any other job here.

**Files:** creates `engine/render/post.cpp`, `shaders/post.slang`, `tests/gpu/tone.cpp`. Changes `engine/render/renderer.cpp`, `engine/render/light.cpp`, `shaders/light.slang`.

The light is now kept in a target that holds values over 1. After lighting comes bloom, then the camera's exposure, then a tone curve, then sRGB. Bloom is a chain of smaller copies of the picture added back with no threshold, and how many and how strongly is the builder's to choose. The tone curve is AgX, taken from its author's published transform with the source named in a comment. I chose it over ACES because ACES turns a bright candle yellow, and Zombies2's rooms are lit by candles. I haven't checked its constants, and the builder does. Where nothing was drawn the picture stays 13, 13, 15. `Layer::light` goes round all of this and keeps the picture as job 23 left it.

Tests, on `Layer::lit`:

```cpp
TEST_CASE("black stays black") {}
TEST_CASE("eight patches each twice as bright come out in rising order, none clipped") { /* the brightest under 255 */ }
TEST_CASE("one stop more exposure makes every lit pixel brighter") {}
TEST_CASE("light spills past a bright edge and fades") { /* 8 pixels outside a glowing square is brighter than 64 outside, and both are over 0 */ }
TEST_CASE("with nothing bright, bloom changes no pixel by more than 1") {}
TEST_CASE("a saturated orange light stays orange when it's bright") { /* red over green over blue at four exposures */ }
TEST_CASE("an outline keeps its colour over a bright wall") {}
```

Picture: `room-toned.png`, beside `room-surfaces.png`, for the director.

Commit: `Expose, bloom and tone the picture`

### Job 25: Temporal anti-aliasing

Edges drawn one sample to a pixel are jagged, and they crawl when the view moves. Temporal anti-aliasing (TAA) smooths them by spreading the samples over several frames.

**Files:** creates `engine/render/temporal.cpp`, `shaders/temporal.slang`, `tests/gpu/smoothing.cpp`. Changes `engine/render/renderer.cpp`, `engine/render/scene.h`, `engine/render/scene.cpp`.

Each frame is drawn a part of a pixel off and mixed into what the eye remembers. The pattern of offsets and the share a new frame gets are the builder's to choose. What the eye remembers is held to the colours round the pixel now, and is found by where each object was last frame. An eye made fresh remembers nothing. `capture` of `Layer::lit` draws `settle`, 8, frames before it reads, and a capture is smooth and the same every time. The other layers are drawn once with no offset.

Tests:

```cpp
TEST_CASE("a slanted edge has shades between its two sides") { /* at least four different greys along a black and white edge */ }
TEST_CASE("a still picture stops changing") { /* frames 8 and 16 of one eye differ by a mean under 0.5 */ }
TEST_CASE("the same capture twice is the same bytes") {}
TEST_CASE("a box that jumps leaves no trail") { /* four frames after it moves, where it was is within 2 of the wall behind */ }
TEST_CASE("a resized eye doesn't mix in the old size's picture") {}
TEST_CASE("an outline round a moving box isn't smeared") { /* 5 pixels out is the wall in every frame */ }
```

Run `tools/dev.ps1 bench laterCapture` and `firstCapture`. A capture is now eight frames, and if the figure misses, that goes to the director with the frame's own time. `settle` isn't lowered to pass.

Picture: `room-smooth.png`, and a strip of one edge at eight times size, before and after, for the director.

Commit: `Smooth edges over time`

### Job 54: A picture of one model

The content browser shows each model as a small picture, and a renderer holds one scene, the level. This gives it a way to draw a model by itself without disturbing that scene.

**Files:** changes `engine/render/renderer.h`, `engine/render/renderer.cpp`, `engine/render/scene.h`, `engine/render/scene.cpp`. Creates `tests/gpu/portrait.cpp`.

`portrait` draws one model under a fixed lamp in a small scene of its own, on the same device, and gives a square picture. The camera stands where the model's box fills 0.8 of the height, turned 30 degrees and looking down by 20. It waits for the GPU and for nothing else: a model still importing is `busy`, and one that won't import is the fault itself.

Tests:

```cpp
TEST_CASE("a model's portrait is that model alone, in the middle") { /* 64 by 64 of red.gltf: red in the middle, blank at the corners */ }
TEST_CASE("a model a hundred metres tall fills its portrait as a small one does") {}
TEST_CASE("taking a portrait changes nothing in the level's next picture") { /* the same bytes before and after */ }
TEST_CASE("a model still importing has no portrait yet") { /* busy */ }
```

Picture: `portraits.png`, the box and the crate, for the chief engineer.

Commit: `Draw one model by itself`

### Job 28: A running game in a window

The stage passes when an agent changes a lamp and it shows in a running game. This is that game: a window on the level, linked to the hub.

**Files:** changes `apps/runner/main.cpp`, `tests/together/runner.cpp`, `bench/bench.cpp`, `docs/budgets.md`. The last two are Quality's.

`orrery-run ... window` opens a window, holds the tick rate as `pace=real` does, and shows the scene through `camera=`, or its first camera by name. With a window, `ticks` can be left out, and the game runs until it's closed. With `hub` it's linked, and with `echo` each edit's line is printed after the frame drawn with it has been shown, with `"shown": true` in it. Escape or closing the window ends the run with its output printed and exit code 0. An `asset.changed` goes to `Models::changed`. With job 20's `reload`, the window shows each changed shader as it's saved.

`at=` also takes `edit`, which captures the first frame drawn with each edit. The edit's seq goes before `.png` in the file's name, and its echo line is printed once the file is whole. A test can then wait for a change to be drawn and look at it, with no guess at which tick that will be.

A system can move any object on any tick, and nothing in a `Sim` says which. The runner calls the renderer's `refresh` with the whole world on every frame. Give its time on the room and on 10,000 boxes in the report. If it's a large part of the frame, that's a decision for stage 2, when systems arrive in earnest.

Point `orrery bench liveEdit` at `samples/room`, which has a camera, and run it with the window. This is the figure the 100 ms budget judges, and it goes in `docs/budgets.md`.

Tests:

```cpp
TEST_CASE("a lamp's colour set through the hub shows in the running game") {
    // window hub echo capture=lamp.png at=30,edit. Once the capture at 30 is on disk, the colour is set to {0, 0, 1}, and the
    // test waits for that edit's line. Where the floor is lit, red is over blue at 30 and blue is over red in the edit's capture.
}
TEST_CASE("closing the window ends the run with its output") { /* exit 0, and ticks is under what was asked for */ }
TEST_CASE("a game in a window with no ticks given runs until it's closed") {}
TEST_CASE("a minimised game keeps ticking and echoing") {}
TEST_CASE("an object deleted through the hub is gone from that edit's capture") {}
TEST_CASE("a model exported again shows in the running game") { /* box.gltf rewritten twice as tall. A set is sent and its capture read until the box is taller, up to 10 seconds */ }
```

Commit: `Show a running game in a window, linked to the hub`

### Job 29: Approved captures

A capture somebody approved is how a later change to the look gets caught. In a shared level the picture also changes because a neighbour moved something, and the check has to say which of the two happened and whose change it was.

**Files:** changes `apps/cli/main.cpp`, `apps/runner/main.cpp`, `engine/project/project.h`, `engine/project/project.cpp`, `engine/project/validate.cpp`, `tests/unit/project.cpp`, `tests/unit/validate.cpp`. Creates `tests/approve.ps1`. The files in `project` are Foundation's and the runner is Runtime's.

An approved capture is two files in the project: `captures/<name>.png`, the picture a person accepted, and `captures/<name>.json`, which says how to take it again and what the scene was.

```json
{
  "camera": "e_...",
  "hash": "0123456789abcdef",
  "height": 720,
  "scene": "s_...",
  "tick": 0,
  "v": 1,
  "width": 1280
}
```

```cpp
struct Approved {
    std::string name;
    Id scene, camera;
    int width = 0, height = 0;
    uint64_t tick = 0;
    std::string hash;                      // the scene's, when the picture was approved
    double mean = 1.0, share = 0.005;      // the tolerance
};
// On Project:
std::vector<Approved> captures(const Migrations& migrations) const;            // by name. One that can't be read is left to validate
Result<Ok> approve(const Approved& capture, std::span<const uint8_t> png);     // both files, over any by that name
static std::filesystem::path pictureFile(std::string_view name);               // from the root
```

`tolerance`, a map with `mean` and `share`, is left out of the file when it's the default. Both numbers are guesses until job 45 has pictures from two GPUs. A name is lower-case letters, digits and hyphens, at most 64, and anything else is `invalid`. `approve` writes the picture first and the JSON last. A program killed between the two leaves an old JSON with a new picture, and the next check says so by failing.

- `orrery capture.approve name=<n> scene=<...> camera=<...> size=<...> [tick=<n>]` takes the capture and stores both files. Over an existing name it replaces them, since approving is a person's choice.
- `orrery capture.check [name=<n>]` takes each approved capture again and compares it.
- `orrery capture.list` lists them.

`orrery-run` gains `against=<file.png>`. It compares its capture with that picture itself and adds `mean`, `worst`, `share` and `under` to the capture's entry. `under` is the five objects with the most loudly differing pixels on them, from `ids`, each with its `pixels`.

`capture.check` prints one JSON object for each capture:

| Field | What it holds |
| --- | --- |
| `name`, `seq`, `mean`, `worst`, `share`, `pass` | As above. `seq` is the level's when the capture was taken. |
| `level` | On a failure. `as approved` when the scene's hash is the one in the file, and the difference is then in the drawing. `changed` when it isn't. |
| `under` | On a failure. Each object from the runner's list with its `name`, its `pixels`, and `by` and `path` from `scene.writers`. `by` is empty text for an object nobody has written since the hub started. |
| `recent` | On a failure with `changed`. The newest writes to the scene, from `scene.writers`. A lamp's colour changes the floor's pixels and not the lamp's, and this is the list that catches it. |

It exits 1 if any fails, and writes `<name>.got.png` and `<name>.marked.png` under `.orrery/captures` for each failure. With no hub running, `by` and `recent` are left out and `hub` is false. `validate` reports a capture whose scene or camera has gone, or whose picture is missing.

Tests, in `tests/approve.ps1`, on a copy of `samples/room` with a hub running:

1. `capture.approve name=room ...` writes both files, and the JSON is as the engine writes it.
2. `capture.check` exits 0 and prints `"pass": true`.
3. After `orrery object.set` moves the Crate 10 cm as maker `otis`, `capture.check` exits 1. Its report has `"level": "changed"`, the Crate somewhere in `under` with `"by": "otis"` and `"path": "transform.position"`, and the same change in `recent`. Both pictures are under `.orrery/captures`. The Floor may come ahead of the Crate, as its shadow moves too.
4. After `otis` turns the Lamp blue and then puts the Crate back, `recent` has both of his changes, the Lamp's among them, and the Lamp isn't in `under`.
5. With the level as approved and `room.png` swapped for another picture, the report has `"level": "as approved"` and no `recent`.
6. While `otis` sets the Lamp's lumens ten times a second, each `capture.check` gives one `seq`. That the picture is of the level at that seq is job 19's test.
7. `capture.approve name="Front Room"` exits 1 with `invalid`.
8. With `room.png` deleted, `orrery validate` names it.
9. With no GPU, `capture.check` exits 2 and writes nothing. This one runs only where there's none.

Commit: `Approve a capture, and say whose change failed a later one`

---

## The editor

### The toolkit is one decision

Everything a person sees is drawn through `editor/ui`. Everything the editor decides lives in `editor` as rules that include no toolkit and no renderer, and those are tested in CI. A panel in `editor/panels` asks the rules what to show and draws it with `editor/ui`.

If the check's answer is yes, `editor/ui` is Dear ImGui with our own letters, shadows, glass and controls brought over from `prototypes/imgui-check/source`, drawn with NVRHI. Dear ImGui's own Direct3D backend isn't used. The check drew with Direct3D 11. Its movement report says the typing, movement, layout, letters and shader code carry over, and that the shaders' plumbing, the window, the glass's textures and saving a picture are written again.

If the answer is no, these change:

- Jobs 50, 36 and 37 are planned again on whatever replaces it. The design says the editor "is drawn another way" and doesn't say which, and that comes to the director as a proposal of its own before any of the three starts.
- Job 34 and jobs 38 to 43 and 51 keep their rules, their scripts, their tests and their pictures. The drawing in `editor/panels` is written against the new `editor/ui`.
- Jobs 30 to 33 and 56, and everything outside the editor, don't change at all. They can all be finished while the proposal is made.

### Driving the editor by script

Eleven jobs test the editor with a script and job 44 uses one, and they need one format from the start. It's the check's, from `prototypes/imgui-check/source/script.h`, with what a live level adds. A script is a file of steps, with a comma or a new line between them, and it runs on a clock of its own.

| Step | What it does |
| --- | --- |
| `point 1700 187` | Moves the pointer there, in pixels at 100% |
| `press`, `release`, `press middle`, `press right` | The left button unless it names another |
| `wheel -1` | Notches |
| `hold Alt`, `let Alt` | Keeps a key down across other steps |
| `key Shift+Home`, `type 12.5` | A key, or text |
| `rush 7 Tab 8 Enter` | Keys and letters with no time between them |
| `wait 80` | Milliseconds of the script's own time, drawn at 60 frames a second |
| `drop models/box.glb` | A file dropped from Windows where the pointer is |
| `settle` | In real time, until everything sent has been answered and has come back through `changes` |
| `await otis` | In real time, until there's a change by that maker newer than the seq the session opened at |

`settle` and `await` give up after 10 seconds, and the program exits with 1 and says which step it was. Copying and pasting stay inside the program while a script runs, and the person's own clipboard is left alone.

`orrery-editor --script <file>` plays one and closes. `--shot <file.png>` saves the window as the script ends. `--count` prints a line for each frame drawn, with its CPU time and how many rows its lists drew. Three more fix what a picture depends on: `--size 1920x1080` in pixels, `--scale 1.5` whatever the screen has, and `--light`. With a script or a shot the editor reads none of the person's saved settings and saves none, and without those three it's 1920 by 1080 at 100% in dark. Job 36 adds `--movement on` and `--movement off`, in place of what Windows says. `--state` prints what the editor holds as it ends:

```json
{
  "following": "",
  "linked": true,
  "makers": { "otis": { "slot": 1, "trail": ["e_..."] } },
  "maker": "alex",
  "orbit": { "centre": [0.0, 1.0, 0.0], "distance": 5.0, "tilt": -20.0, "turn": 0.0 },
  "panels": { "tree": { "box": [8, 52, 256, 828] } },
  "redo": "",
  "refusals": [],
  "scene": "s_...",
  "selection": ["e_..."],
  "seq": 41,
  "undo": "Move Crate"
}
```

Each panel adds what it holds under its own name in `panels`, such as the tree's rows or the text in the field being typed in. `refusals` is the errors the hub gave this editor.

### Job 30: Tree and inspector rows

What the tree and the inspector show can be worked out from a world with no window open. Doing it as rules means CI tests it, and it can start as soon as a camera and a mesh are described.

**Files:** creates `editor/tree.h`, `editor/tree.cpp`, `editor/fields.h`, `editor/fields.cpp`, `tests/unit/tree.cpp`, `tests/unit/fields.cpp`.

```cpp
namespace orrery::editor {

struct Row { Id id; std::string name, icon; int depth = 0; bool holds = false, shut = false; };
std::vector<Row> rows(const World& world, const std::set<Id>& shut, std::string_view find);

struct Entry { std::string component, field, label, unit; Field::Kind kind; Json value; bool set = false; };
std::vector<Entry> entries(const World& world, Id object);
std::vector<std::string> addable(const World& world, Id object, std::string_view find);

}
```

`rows` lists a scene in tree order. Siblings are sorted by name and then by ID. The design gives objects no order of their own, and a list that reshuffles when somebody adds an object can't be read. With `find`, it keeps the rows whose name holds the text in any case, and their parents. A row's `icon` is a Phosphor name: `lightbulb` for a light and `sun` for a sun, `video-camera`, `cube` for a mesh, `folder-simple` for an object that only holds others.

`entries` gives the inspector's rows for one object from its components' descriptions, transform first and the rest by name. A rotation shows as three angles. `set` is true when the value differs from the default. `addable` lists the components the object doesn't have, the ones that start with the text first.

Tests:

```cpp
TEST_CASE("a scene's rows come parents first and by name") { /* the room: Back wall, Camera, Ceiling, Crate, Floor, Lamp, ... */ }
TEST_CASE("two objects of one name keep the same order every time") {}
TEST_CASE("a shut row hides what is under it and says it holds something") {}
TEST_CASE("finding lam keeps the Lamp and what it sits under") {}
TEST_CASE("ten thousand rows are listed") { /* the report gives the time */ }
TEST_CASE("a lamp's entries are its transform then its light") { /* position, rotation, scale, colour, cone, kind, lumens, lux */ }
TEST_CASE("a quarter turn shows as 90 degrees about Y") {}
TEST_CASE("lumens carries its unit and says whether it has been set") { /* unit "lm", set false at 800 */ }
TEST_CASE("an object with a light can't be offered another") { /* addable has camera and mesh */ }
```

The first test builds the room's names in the test itself, as this job doesn't wait for job 52.

Commit: `Work out what the tree and the inspector show`

### Job 32: Orbit, frame and follow

A person moves round the level with this camera, and following a colleague means flying it to where they are. All of it is arithmetic, and a wrong sign is easier to find in a test than on a screen.

**Files:** creates `editor/orbit.h`, `editor/orbit.cpp`, `editor/follow.h`, `editor/follow.cpp`, `tests/unit/orbit.cpp`, `tests/unit/follow.cpp`.

```cpp
struct Orbit { Vec3 centre; double distance = 5, turn = 0, tilt = -20; };   // degrees. The view looks at centre
View view(const Orbit& orbit, double angle);
Orbit turned(Orbit orbit, double x, double y);              // a drag of that many pixels
Orbit slid(Orbit orbit, double x, double y, double height); // a pan, in a view that many pixels high
Orbit pushed(Orbit orbit, double notches);                  // the wheel
Orbit framed(Orbit orbit, const Box& box, double angle);    // F
Orbit eased(const Orbit& from, const Orbit& to, double seconds);

// Where a view following this maker heads for, or nothing when there's nowhere to go.
std::optional<Orbit> followed(const Sighting& maker, const Orbit& mine, const std::optional<Box>& newest, double angle);
```

A drag turns a quarter of a degree a pixel, and `tilt` is held between -89 and 89. Each notch of the wheel takes a tenth off the distance, which never goes under 5 cm. `framed` moves the centre to the box's middle and sets the distance so the box fills 0.6 of the view's height. `eased` gets nine tenths of the way in 0.3 seconds, and goes the short way round when it turns.

`followed` gives a person's own orbit, as their camera tells it. An agent has none, and it gets my orbit framed on `newest`, the box of the newest object in the agent's trail that still exists. With no camera and nothing in the trail it gives nothing, and the view stays where it is.

Tests:

```cpp
TEST_CASE("a drag of 360 pixels turns the view a quarter turn") {}
TEST_CASE("the view can't be tilted over the top") { /* tilt stops at 89 */ }
TEST_CASE("ten notches in leave about a third of the distance") { /* 5 * 0.9^10, to 1e-9 */ }
TEST_CASE("the wheel never brings the view closer than 5 cm") {}
TEST_CASE("framing a 1 m box at 60 degrees stands 1.44 m back") { /* 0.5 / (0.6 * tan(30)), to 1e-9 */ }
TEST_CASE("easing gets nine tenths of the way in 0.3 seconds and never overshoots") {}
TEST_CASE("easing from 350 degrees to 10 turns 20 degrees") {}
TEST_CASE("following a person gives their orbit") {}
TEST_CASE("following an agent frames the object it last touched") { /* the Lamp's box projects to the middle of the view, within 1% */ }
TEST_CASE("following an agent that has touched nothing gives nowhere to go") {}
```

Commit: `Turn, frame and follow with the editor's camera`

### Job 56: Activity

What the activity panel says about a change can be worked out from the change itself, with no hub and no window. It's a job of its own so that the session's stays small enough to read.

**Files:** creates `editor/activity.h`, `editor/activity.cpp`, `tests/unit/activity.cpp`. Changes `engine/link/link.h`, `engine/link/link.cpp`. The two in `link` are Runtime's.

```cpp
struct Activity {                                   // one change as the activity panel shows it
    std::string maker, title, path;
    Id object;
    Json was, now;
    std::vector<std::string> replaced;              // the makers whose values it replaced and who were told
    uint64_t seq = 0;
    double at = 0;                                  // seconds since 1970, by the hub's clock
};
Activity activity(const Change& change, const World* before);
```

`title`, `at` and `replaced` come from the entry in `changes`, where jobs 8 and 6 put them. `Change` has the last two from job 14 and gains `title` here. The value before comes from the world as it was. It's null when there's no world to ask, as for a change made before this editor opened.

Tests:

```cpp
TEST_CASE("a set becomes an activity with the value before and after") { /* otis, "Set Lamp light.lumens", 300.0, 450.0, at from the entry */ }
TEST_CASE("a change from before the editor opened has its title and no value before") {}
TEST_CASE("a change to an object that has since been deleted still has its title") {}
TEST_CASE("a replaced value says whose it was") { /* replaced holds "wren" */ }
```

Commit: `Say what a change did, for the activity panel`

### Job 31: Session

The session is the editor's whole tie to the level: its copy of the scene, what it sends, who else is there and what they've done. It has to keep up with a busy level without ever holding up a frame.

**Files:** changes `editor/session.h`, `editor/session.cpp`. Creates `tests/together/session.cpp`.

```cpp
struct Step { std::vector<Touch> touched; std::vector<Id> models; bool fresh = false; };

class Session {                                     // one scene of the workspace's hub, as this editor holds it
public:
    static Result<std::unique_ptr<Session>> open(const std::filesystem::path& workspace, std::string scene, std::string maker,
                                                 const Schema& schema, const Migrations& migrations);
    const std::string& maker() const;               // the name the hub gave, which may have a number after it
    Step step(double now);                          // applies what has arrived. Never waits
    const World& world() const;
    // Queues a command and returns. answered is called from step with what the hub said.
    void send(std::string method, Json params, std::function<void(const Result<Json>&)> answered = {});
    void select(std::vector<Id> objects);
    const std::vector<Id>& selection() const;
    void look(const Orbit& orbit, double angle);
    const std::vector<Sighting>& makers() const;    // the others, as of the hub's last answer
    const std::vector<Activity>& recent() const;    // the newest 200, newest last
    const std::vector<Json>& notices() const;       // this person's values that somebody replaced
    const std::vector<Error>& refusals() const;     // the newest 100 errors the hub gave us
    const std::string& undo() const;                // the next undo's title, or empty
    const std::string& redo() const;
    bool linked() const;
};
```

`open` reads the hub's address, joins under its maker's name with `presence.join`, builds the world from `start` and `fill`, and follows `changes` with a `Link` under the name it was given. It also asks for the 200 changes before `start.seq`, and somebody joining the level sees what the team has been doing.

Every call to the hub is made on the session's own two threads, one that waits in `changes` and one that sends. The frame's thread never talks to the hub. An early reading of a round trip was 10 ms, which is more than a frame's whole budget. `send` keeps commands in order, and one with no answer after `sendLimit`, 2 seconds, comes back as `busy`. The world doesn't change until the change comes back through `step`, and the editor and everybody else see one order.

`step` gives what changed since the last call. `touched` is for the renderer and the panels. `models` is every model added, removed or exported again. Those changes come from job 10, which this job doesn't wait for, and job 42's tests are what prove `models`. `fresh` is true when the world was built again from `start`, after a prefab was placed or a new hub was found, and whoever draws has to read all of it.

The session tells the hub the camera and the selection when either has changed, at most 5 times a second, and once a second when nothing has, or we'd drop off the others' lists. Somebody else's write updates that maker's trail here at once, without waiting for the hub's next list. An object another maker deletes leaves the selection. When the hub stops, `linked` is false, the world stays, and the session starts again from `start` when a hub is back.

A maker's notices ride on the next answer the hub gives them, whatever it was they asked. The session collects them from every answer, including its own polling, and keeps them until the activity panel has shown them.

Tests:

```cpp
TEST_CASE("a session opened while eight makers write holds the hub's world") { /* hash(world) == hub->hash(scene) once they stop */ }
TEST_CASE("a session opened on a busy level has the last changes in its list") { /* 250 made before it opened: 200, newest last */ }
TEST_CASE("what a session sends comes back as a touch") {}
TEST_CASE("sending to a hub that doesn't answer never holds up a step") { /* the hub's lock held by the test: steps go on, then busy */ }
TEST_CASE("a send the hub refuses gives the hub's error") { /* lumens -1: range, path "light.lumens", the world as it was, one refusal */ }
TEST_CASE("thirty sends arrive in the order they were made") {}
TEST_CASE("a value of mine that somebody replaced is in my notices") { /* 300 by wren, 450 by otis */ }
TEST_CASE("an object another maker deletes leaves the selection") {}
TEST_CASE("a session's camera shows in another session") {}
TEST_CASE("a session that closes drops off the others' lists") {}
TEST_CASE("with the hub stopped a session keeps its world and says so") {}
TEST_CASE("a session picks up the next hub with what changed while it was away") { /* fresh is true once */ }
TEST_CASE("a prefab placed by another maker shows in the session's world") { /* fresh is true once, and the hashes match */ }
TEST_CASE("two sessions opened at once under one name undo only their own work") {}
TEST_CASE("another maker's write moves their trail before the hub's next list") {}
```

Commit: `Hold one scene of a hub in the editor`

### Job 33: Pick and gizmo

Clicking an object and dragging it with a gizmo are the two things a person does most in a viewport. The director chose our own gizmos so that this could be tested with exact numbers, and this is the job that tests it.

**Files:** creates `editor/pick.h`, `editor/pick.cpp`, `editor/gizmo.h`, `editor/gizmo.cpp`, `tests/unit/pick.cpp`, `tests/unit/gizmo.cpp`.

```cpp
std::optional<Id> pick(const World& world, Models& models, const Ray& ray);
Box bounds(const World& world, Models& models, Id object);   // in the world, with everything under it

struct Grip { enum class Kind { none, move, slide, rotate, scale, scaleAll }; Kind kind = Kind::none; int axis = 0; };
struct Snap { double move = 0.25, rotate = 15, scale = 0.1; bool on = false; };   // metres, degrees, a share

Grip over(const Mat4& pose, const View& view, double height, const Ray& ray, Grip::Kind tool);
Mat4 dragged(const Mat4& start, Grip grip, const Ray& from, const Ray& to, const Snap& snap, bool own);
Overlay drawn(const Mat4& pose, const View& view, double height, Grip::Kind tool, Grip hot);
```

`pick` gives the nearest object a ray meets. A mesh is met by its triangles. While its model is still importing nothing is drawn, and it can't be picked. A light, a camera and an empty object are met by a ball 0.25 m across. `bounds` uses the same: a mesh's box, or the ball, and everything under the object in the tree. F, following and the activity panel all frame with it.

A gizmo is 90 pixels long on screen whatever the distance. `over` says which grip a ray is on, within 6 pixels. `move` is along one axis, `slide` across the plane that axis stands on, `rotate` about it. `dragged` gives the object's new pose in the world from where the drag began and where the pointer is now, along the world's axes or, with `own`, the object's. With `snap.on`, a move lands on a quarter metre, a rotation on 15 degrees and a scale on a tenth, counted from where the drag began. A scale never goes under 0.001. The panel turns the pose into a transform with `under`. `drawn` gives the strokes to draw, with the hot grip brighter.

Tests:

```cpp
TEST_CASE("a ray at a box picks it and a ray beside it picks nothing") {}
TEST_CASE("of two boxes in line the nearer is picked") {}
TEST_CASE("a ray through a table's legs picks what is behind") { /* triangles, where the box alone would have said the table */ }
TEST_CASE("a lamp with no mesh is picked by its ball") {}
TEST_CASE("an object's bounds hold everything under it") { /* a table with a lamp on it, through a turned parent */ }
TEST_CASE("the pointer on the X arrow is over move 0") {}
TEST_CASE("the pointer 7 pixels off every grip is over none") {}
TEST_CASE("dragging the X arrow one metre moves the pose one metre along X") { /* to 1e-9 */ }
TEST_CASE("with snapping a drag of 0.6 m moves half a metre") {}
TEST_CASE("a rotation of 37 degrees with snapping is 30") {}
TEST_CASE("a turned object dragged along its own X goes where its X points") {}
TEST_CASE("a child of a turned parent ends where the drag put it") { /* pose of under(parent, dragged) is the dragged pose, to 1e-9 */ }
TEST_CASE("scaling toward nothing stops at a thousandth") {}
```

Commit: `Pick objects and drag them with a gizmo`

### Job 50: The toolkit on our renderer

The check proved the look on a device of its own. This job moves what it built onto the renderer's, and gives every later editor job the script that tests it. It waits on the toolkit decision.

**Files:** creates `editor/ui/draw.*`, `editor/ui/text.*`, `editor/ui/directwrite.*`, `editor/ui/icon.*`, `editor/ui/shadow.*`, `editor/ui/glass.*`, `editor/ui/look.h`, `editor/ui/script.*`, `editor/ui/sheet.*`, `shaders/panel.slang`, `shaders/shadow.slang`, `shaders/glass.slang`, `tests/editor/sheet.script`, `tests/gpu/toolkit.cpp`. Changes `apps/editor/main.cpp`, `cmake/deps.cmake`, `CMakeLists.txt`, `tests/links.ps1`, `engine/window/window.h`, `engine/window/window.cpp`. The window is Runtime's.

Dear ImGui is pinned here, on the release the check used. The letters, shadows, glass and icons come over from the check's `loader`, `text`, `shadow`, `glass` and `icon`. Input comes from job 16's `Window`. `look.h` holds the colours of `prototypes/editor/look.css` in dark and light.

Two things the check's reports say change here. The glass only blurred again when the draw list changed, and over a live view it blurs every frame the view draws. And the view is a texture of ours, and the glass reads that and copies nothing.

`orrery-editor --sheet` opens a window with a sample of everything in `editor/ui` and no hub. Here that's text in every size, the icons, a panel with its shadow, and a sheet of glass over a moving picture. Jobs 36 and 37 add their controls to it. The script's steps and flags are above, and this job builds all of them but `settle` and `await`, which need a session and come in job 34, and `--movement`.

With no GPU that traces rays, the editor shows the renderer's sentence in a message box and exits with code 2. With `--script` it prints the sentence, since a box with nobody to close it would hold a test for ever. With nothing moving, no frames are drawn.

The box is one more function beside `Window`. SDL has a call for it that works before any window is open, so it needs no Windows call of ours.

```cpp
void alert(const std::string& title, const std::string& text);   // a message box. Returns when somebody closes it
```

This is the first job in which the editor calls the renderer, and `tests/links.ps1` gains the same check for `orrery-editor.exe` that job 19 added for the runner.

Tests, by script:

```cpp
TEST_CASE("the sheet opens and closes with nothing said by the debug layer") {}
TEST_CASE("a script's steps arrive in order") { /* --state on the sheet lists what it was given */ }
TEST_CASE("a script with a step nobody knows stops and says which") { /* runs in CI: exit 1 */ }
TEST_CASE("with nothing moving the sheet draws no frames") { /* --count prints none in 2000 ms of waiting */ }
TEST_CASE("the glass follows what moves under it") { /* two shots 200 ms apart differ under the glass */ }
TEST_CASE("a window at 150% draws its letters at 150%") { /* --scale 1.5 */ }
```

Pictures: `sheet-dark.png` and `sheet-light.png` at 100% and 150%, with the text weights the check's `compare.ps1` prints beside the page's. For the director, since a flaw in the letters here would be in every panel after.

Commit: `Draw the approved look with our own renderer`

### Job 34: The frame

This is the first time the editor opens on the shared level. It's the frame of `prototypes/editor` with nothing in its panels, and the director judges the whole of it before any panel is filled.

**Files:** creates `editor/frame.h`, `editor/frame.cpp`, `editor/panels/desk.h`, `editor/panels/bar.*`, a header and a source in `editor/panels` for each panel to come (`viewport`, `makers`, `tree`, `inspector`, `content`, `palette`, `console`), `tests/unit/frame.cpp`, `tests/editor/frame.script`, `tests/gpu/frame.cpp`. Changes `apps/editor/main.cpp`, `editor/ui/script.cpp`, `engine/core/platform.h`, `engine/core/windows.cpp`. The last two are Foundation's.

The frame is the bar along the top, the scene tree, the view, the side column and the shelf, in dark and in light, at 100% and 150%. The sizes come from `prototypes/editor/frame.css` as they stand. `frame.cpp` is a rule: given a window's size and which panels are put away, it gives each panel's box. The view shows the session's scene through the renderer, from an `Orbit` that doesn't yet answer. The bar's makers pill already shows how many makers are in the level, from the session.

`desk.h` holds what more than one panel uses: the session, the models, the renderer, the orbit, who's being followed, the tool and the snap (job 33's `Grip::Kind` and `Snap`), whether the axes are the object's own, and whether the view is paused. Each panel's header has two functions, one that draws it in a box and one that gives its part of `--state`, and `main.cpp` calls them all. Later jobs fill their own panel's files and don't meet in `main.cpp`.

`orrery-editor [workspace] [--scene <name>] [--maker <name>]` opens onto the shared level.

- The workspace is found by walking up to `project.json`, as `orrery` does, and failing that it's the one open last.
- With no `--scene` it's the one last open in that workspace, and failing that the first by name.
- With no `--maker` it's `ORRERY_MAKER`, then the name used last, then the Windows account's name. The hub may put a number after it.

It attaches to that workspace's hub. When `.orrery/hub.json` names no live hub it starts `orrery-hub` with `Program`, leaves it, and waits for it. It never stops a hub, its own included, since agents may be working in the level whether or not anybody is watching. The theme, the accent, the last workspace, scene and maker, and the window's place are kept in `editor.json` under `platform::preferences()`, which is `Orrery` under the roaming application data folder.

`step`'s `touched` goes to the renderer's `changed`, and `fresh` to its `refresh`.

Tests:

```cpp
TEST_CASE("the panels sit where the prototype has them at 1920 by 1080") { /* numbers, in CI: frame's boxes against the page's, within 1 pixel */ }
TEST_CASE("the panels give up width evenly down to 1366 by 768") { /* numbers, in CI */ }
TEST_CASE("the editor opens on the room and closes with nothing changed on disk") {}
TEST_CASE("an editor opened on a level with a hub attaches to that hub") { /* one orrery-hub before and after, and the bar counts the makers already there */ }
TEST_CASE("two editors opened at once on a workspace with no hub share one") { /* one orrery-hub, both --state say linked, and two names */ }
TEST_CASE("an editor that started the hub leaves it answering when it closes") { /* the test stops the hub itself afterwards */ }
TEST_CASE("an editor killed partway leaves the hub answering") { /* and it drops off presence.list */ }
TEST_CASE("with nothing moving and nothing arriving the editor draws no frames") { /* --count prints none */ }
TEST_CASE("a script waits for another maker's change") { /* await otis, then --state has it */ }
TEST_CASE("a prefab placed by another maker shows in the view") {}
```

Pictures: `frame-dark.png` and `frame-light.png` at 1920 by 1080, each beside the prototype's. For the director before any panel is filled.

Commit: `Open the editor's frame on the shared level`

### Job 35: Time the editor

The editor has 8 ms of processor time for a frame on 10,000 objects. Measuring it with the light in and the panels still empty says how much each panel may spend.

**Files:** changes `bench/bench.cpp`, `docs/budgets.md`.

Add `editorStart` and `editorFrame`, measured as Global Constraints says on the laptop while it's quiet, on a generated scene of 10,000 boxes and 8 lamps. The panels are empty at this point, and both figures are floors: the session's step, the renderer's `changed`, the ray tracing scene's 10,000 instances and the frame itself. If a floor already misses, the director hears now. Jobs 38 to 43 and 51 each run both and give the figures in their reports. The one that takes a figure past its budget stops and reports it.

`orrery bench editorFrame script=<file>` runs a script of the caller's in place of the pointer's sweep, and reports the median, the 99th percentile and the longest frame. The panels' jobs use it to time what each of them worries about, and none has to change `bench.cpp`.

A shared level is a busy one, and `editorFrame` is also reported, with no budget, while eight makers each send ten `object.set` a second. The report gives the frame's CPU time with the pointer still as well, and what share of a core the editor uses while the pointer crosses it, since the check's first report saw a third of a core go there.

Commit: `Measure the editor's start and its frame`

### Job 36: Fields, sliders and segments

Most of an inspector is number fields, and a person notices at once when one doesn't behave. The check built these and they worked. This brings them over with the tests they never had.

**Files:** creates `editor/ui/controls.*`, `editor/ui/typing.*`, `editor/ui/motion.*`, `tests/editor/controls.script`, `tests/gpu/controls.cpp`. Changes `editor/ui/sheet.cpp`, `apps/editor/main.cpp`, `engine/core/platform.h`, `engine/core/windows.cpp`. The last two are Foundation's.

They are a number field that drags and takes typing, a slider, a row of segments with a thumb that slides, a switch and a text field. They behave as `prototypes/editor/inspector.js` has them and move as its style sheets do, and the numbers are there to copy. The tests lean on three. A press that moves less than 3 pixels is a click, which puts the caret in with everything selected. A drag changes a number by 0.01 a pixel unless the field's unit has a step of its own. The thumb slides in 200 ms. Enter keeps the value, Escape puts the old one back, and so does text that isn't a number. Tab goes to the next field. Copy, paste, Home, End and a double click do what a person expects.

When Windows has animations turned off, everything goes straight to where it's going, and a small bar offers Show movement and Keep still, as the page does. The check asked Windows itself. Here the question goes through `platform`:

```cpp
bool animated();   // whether Windows has its animations turned on
```

A control tells its panel what changed and holds no value of its own. The panel sends the command, and the value shown is the world's.

Read the table of what `typing.cpp` leans on in the check's `report-movement.md`. Several of those can break without a build error when Dear ImGui is updated, and the last two tests are there to catch it.

Tests, by script, on the sheet:

```cpp
TEST_CASE("dragging a number 40 pixels adds 0.4") {}
TEST_CASE("a press that moves 2 pixels is a click that selects the whole number") {}
TEST_CASE("typing a number and pressing Enter keeps it") {}
TEST_CASE("Escape puts the old number back") {}
TEST_CASE("text that isn't a number puts the old one back") {}
TEST_CASE("the slider and its field show one value between them") {}
TEST_CASE("with movement off a thumb is at its new place the next frame") {}
TEST_CASE("frames stop once the last movement has ended") { /* --count: none after the frame the thumb arrives in, on the script's clock */ }
TEST_CASE("keys typed straight after Tab all reach the next field") { /* rush 3 Tab 45 */ }
TEST_CASE("a field keeps its caret when a popup opens and shuts over it") {}
```

Picture: `controls.png`, the sheet at rest, under the pointer, dragged and focused, beside the page's. For the chief engineer, since the director has seen these in the check.

Commit: `Add fields, sliders and segments that move`

### Job 37: Lists, popups and the colour picker

The tree, the command palette, Add component and the console are all lists, and the level can have ten thousand objects in it. One list that draws only what's on screen serves all of them.

**Files:** creates `editor/ui/lists.*`, `editor/ui/colour.*`, `tests/editor/lists.script`, `tests/gpu/lists.cpp`. Changes `editor/ui/sheet.cpp`.

A list of rows that draws only the rows on screen, with a highlight that slides from row to row under the arrow keys and the pointer. A popup that grows out of the control that opened it, on the glass, and closes on Escape or a press outside. A search field over a list, which is what Add component and the command palette are both made of. A swatch that opens the prototype's colour picker, and a hex field beside it.

Tests, by script, on the sheet:

```cpp
TEST_CASE("a list of ten thousand rows draws only the rows on screen") { /* --count: no more rows than fit, and two */ }
TEST_CASE("the arrow keys move the highlight and Enter chooses") {}
TEST_CASE("typing in a search field keeps the rows that match") {}
TEST_CASE("Escape closes a popup and gives the keys back to what opened it") {}
TEST_CASE("a press outside a popup closes it and does nothing else") {}
TEST_CASE("a popup opened and closed twice quickly ends up closed") {}
TEST_CASE("a hex of FFB866 sets the swatch to 255, 184, 102") {}
TEST_CASE("a hex that isn't a colour puts the old one back") {}
```

Picture: `lists.png`, a list, an open popup and the picker, beside the page's. For the chief engineer.

Commit: `Add lists, popups and the colour picker`

### Job 38: The viewport

The view becomes the place a person works: looking round, choosing things and moving them, with everybody else in the level watching it happen.

**Files:** changes `editor/panels/viewport.*`, `editor/panels/bar.*`. Creates `tests/editor/viewport.script`, `tests/gpu/viewport.cpp`.

Game, Scene and Side by side sit at its top left, as the prototype has them. Scene is the orbit's own view with the overlay on. Game is the scene through the selected camera, or its first camera by name, with no overlay, and the pill at the bottom left names it with its angle. Side by side is both, each with an eye of its own. It isn't a running game yet, and the bar's Play (job 51) is what starts one.

- A click picks, and Ctrl adds to the selection or takes away from it. A click on nothing clears it.
- Q, W, E and R choose select, move, rotate and scale. F frames the selection's `bounds`. Alt and a drag turn the view, Alt and the middle button slide it, the wheel pushes.
- A drag on a grip sends `object.set` for each selected object, at most 30 times a second, all under one `step`. Everybody else in the level sees the object move while it's dragged. Holding Ctrl snaps, and so does the magnet in the bar. World and the object's own axes switch beside it.
- The selection is outlined in the accent. A grid lies on the floor, a line a metre, fading out at 50.
- While the window is minimised, or `desk.h` says the view is paused, the view draws nothing. Job 51 is what pauses it.

What a drag sends first decides what its undo is called. The move tool sends `transform.position`, rotate sends `transform.rotation` and scale sends `transform.scale`. Each sends its own path first, and after it any other part of the transform that `under` changed, as a child of an unevenly scaled parent can need.

A drag sends and waits for the change to come back, as everything does. If the hub refuses a set, or the object is deleted under the pointer, the drag ends, no error box is shown, and the refusal is in the session's list.

Tests, by script:

```cpp
TEST_CASE("a click on the Crate selects it") { /* --state: selection is the Crate */ }
TEST_CASE("a click past every object clears the selection") {}
TEST_CASE("Ctrl and a click add a second object") {}
TEST_CASE("W and a drag on the X arrow move the Crate along X") { /* by what through() says the pixels come to, within 1 mm */ }
TEST_CASE("a second session sees the Crate partway through the drag") { /* its world has a position between the start and the end */ }
TEST_CASE("one drag is one undo called Move Crate") { /* history's undo, and one undo puts it back */ }
TEST_CASE("a drag with the rotate tool is called Rotate Crate") {}
TEST_CASE("holding Ctrl lands the Crate on a quarter metre") {}
TEST_CASE("F puts the orbit's centre on the selection") {}
TEST_CASE("a drag with Alt held turns the view") { /* and the selection is as it was */ }
TEST_CASE("an object deleted by another maker mid-drag ends the drag quietly") { /* selection empty, one refusal, no box shown */ }
TEST_CASE("side by side shows the same Lamp in both halves") { /* the shot's two halves both have lit floor */ }
```

Run `orrery bench editorFrame` and `editorStart`.

Picture: `viewport.png`, the Crate selected with the move gizmo, beside the prototype's view. For the director, with job 27's outline.

Commit: `Show the scene in the viewport and move things in it`

### Job 39: Makers, activity and following

Seeing the team is what the shared level is for, and this is the first panel filled after the viewport.

**Files:** changes `editor/panels/makers.*`, `editor/panels/viewport.*`. Creates `tests/editor/makers.script`, `tests/gpu/makers.cpp`.

The makers' panel lists everybody in the level from `Session::makers`, each in the colour of their slot, with what they have in hand and what they say they're doing. Under it is the activity: who changed what and when, with the value before and after, newest first, starting from the changes made before this editor opened. Where a maker replaced a value somebody hadn't seen replaced, the line says so: "Replaced Wren's 300, and Wren was told." When the value was mine, it comes from `Session::notices`, stands at the top in the accent and stays until I press it. A press on any line selects its object and frames it.

In the view, a person shows as a camera drawn in lines in their colour with their name beside it, and what they've selected is outlined in it. An agent shows as a small dot at the newest object in its trail, with its name and what it says only under the pointer or while it's followed, since twenty of them at once would hide the scene. A maker with a camera is drawn as a person and one without as an agent. Nothing else tells the two apart, and that's my pick.

A click on a maker, in the panel or in the view, follows them. The view eases to what `followed` gives, each frame, and a pill says who. Any camera move of my own stops it. Following someone who leaves stops it too, with the view left where it is.

Tests, by script, with a second session and `orrery` standing in for the others:

```cpp
TEST_CASE("another editor's camera is drawn where it says it is") { /* the shot has their colour at the place their position projects to */ }
TEST_CASE("an agent's dot sits on the object it last set") {}
TEST_CASE("following an agent that sets the Lamp's colour takes the view to the Lamp") {
    // await otis, wait 1000. --state: the orbit's centre is the middle of the Lamp's bounds within 1 cm.
}
TEST_CASE("following a person moves the view as they move theirs") { /* the orbit's centre and distance are theirs */ }
TEST_CASE("turning the view myself stops following") {}
TEST_CASE("the followed maker leaving stops following and moves nothing") {}
TEST_CASE("a replaced value shows with whose it was") { /* "Replaced Wren's 300, and Wren was told." */ }
TEST_CASE("a value of mine that otis replaced stands at the top until I press it") {}
TEST_CASE("a press on an activity line selects and frames its object") {}
TEST_CASE("an editor opened late shows what was done before it opened") { /* its oldest line is from before it started */ }
TEST_CASE("twenty agents show as twenty dots and no names") {}
```

Run both editor benchmarks, and `editorFrame` with this job's script while eight makers write ten times a second.

Picture: `makers.png`, two people and an agent in the room with one followed, for the director.

Commit: `Show the makers, what they did, and follow one`

### Job 40: The scene tree

The tree is how a person finds an object they can't see, and where they put things under one another.

**Files:** changes `editor/panels/tree.*`. Creates `tests/editor/tree.script`, `tests/gpu/tree.cpp`.

It lists `rows`. A click selects, Ctrl adds, Shift takes the run between. The arrow keys walk the rows and open and shut them. F2 or a double click renames (`object.set` on `name`). Dragging a row onto another puts it under that one, and onto the gap at the top makes it a top object, both with `object.move` from job 53, which leaves it standing where it was. Delete removes the selection. The plus adds an empty object under the selection, or at the top. The search field filters. A row carries a dot in a maker's colour while that maker has it selected or newest in their trail.

A refusal from the hub, such as putting an object under its own child, shakes the row once, and the reason is in the session's list for the console to show. Nothing in the tree changes until the change comes back.

Tests, by script:

```cpp
TEST_CASE("a click on a row selects the object") {}
TEST_CASE("renaming a row sends one set and is undone as Rename Crate") {}
TEST_CASE("dragging the Crate onto the Table puts it under the Table where it stood") { /* its pose in the world is unchanged, to 1e-6 */ }
TEST_CASE("a second session never sees a dragged row's object out of place") { /* its pose at every seq */ }
TEST_CASE("dragging a row onto its own child changes nothing") { /* one refusal, cycle, and the tree is as it was */ }
TEST_CASE("Delete removes a row and everything under it in one undo") {}
TEST_CASE("the plus adds an object under the selected row") {}
TEST_CASE("a row another maker renames changes name and stays selected") {}
TEST_CASE("an object another maker adds appears as a row without a click") {}
TEST_CASE("another maker's selection shows as a dot in their colour") {}
```

Run both editor benchmarks.

Picture: `tree.png`, beside the prototype's, for the chief engineer.

Commit: `List the scene in a tree`

### Job 41: The inspector

Every value a component has can be changed here, and the inspector never knows a component by name. It draws what the descriptions give, and a game's own components get the same.

**Files:** changes `editor/panels/inspector.*`. Creates `tests/editor/inspector.script`, `tests/gpu/inspector.cpp`.

It shows the first selected object, from `entries`: its picture, name and ID, then a section for each component with a control for each field by its kind. A number and each part of a vector get a field, a choice gets segments, a colour gets the swatch and hex, a boolean a switch, text a text field, and a ref to a model shows the model's name. A model dropped on it comes with the shelf, in job 42. Lumens also gets the slider. Add component opens a searched list from `addable`. A section's menu removes the component.

Every drag sends under one `step`. Under a value that another maker set, a line says who, when and what it was, from the session's activity: "Otis set this at 14:32:07. It was 300." The time is the entry's `at` in the laptop's own time zone. For a change made before this editor opened there's no value before, and the line stops after the time. A value arriving from somebody else counts up to its new number, as the page does. With several objects selected, the head says how many and shows the first.

Tests, by script:

```cpp
TEST_CASE("dragging Lumens sends sets that undo as one") { /* history's undo is "Set Lamp light.lumens" */ }
TEST_CASE("typing 900 into Lumens sets it to 900.0 in the hub") {}
TEST_CASE("a value the hub refuses goes back to what the world holds") { /* -1 typed: the field shows 800 again, and one refusal, range */ }
TEST_CASE("choosing Spot sets the light's kind") {}
TEST_CASE("Add component with li typed offers nothing a lamp already has") {}
TEST_CASE("adding a mesh and undoing it leaves the object as it was") {}
TEST_CASE("a value another maker sets shows under it who did and when") {}
TEST_CASE("a field being typed in isn't written over by another maker's set") { /* the typing stays, and Enter then sends it */ }
TEST_CASE("the object deleted while its inspector is open leaves an empty inspector") {}
```

Run both editor benchmarks.

Picture: `inspector.png`, the Lamp's, beside the prototype's, for the chief engineer.

Commit: `Edit the selected object in the inspector`

### Job 42: The content browser

A model gets into a level here: dropped in from Windows, seen as a card, dragged into the view. When its source is exported again, everybody's view shows the new one with nobody restarting.

**Files:** changes `editor/panels/content.*`, `editor/panels/viewport.*`, `editor/panels/inspector.*`. Creates `tests/editor/content.script`, `tests/gpu/content.cpp`.

The shelf's Content tab lists `asset.list`. Models are the one kind stage 1 has. A card's picture is the renderer's `portrait` at 256 by 256, kept in the cache under the key `thumb` and the bytes of the model's source. The portraits are taken one a frame at most. A card whose model is still importing shows a quiet placeholder, and the editor's frame doesn't wait for it. One that won't import says why.

The list follows `Session::step`'s `models`, and this job's tests are the ones that prove it. For each, the panel asks for `asset.list` again and calls `Models::changed`, and a model that another maker added, or exported again from Blender, shows by itself.

- A `.glb` dropped on the shelf from Windows is copied into `models/` and added with `asset.add`. A name that's taken there is refused and says so. A `.gltf` is refused, and the shelf says to export a `.glb`, because the files a `.gltf` names would be left behind.
- A card dragged into the view makes an object where the pointer's ray meets the scene: `object.create`, `object.add` of a mesh and `object.set` of its model and position, under one `step`. The object is named after the model's file.
- A card dropped on a model field in the inspector sets it.
- A press on a card shows its file and which objects use it.

Tests, by script:

```cpp
TEST_CASE("the shelf shows the room's two models") {}
TEST_CASE("a model dropped on the shelf appears as a card") { /* and its ID is in a file beside it */ }
TEST_CASE("dropping a file whose name is taken adds nothing and says why") {}
TEST_CASE("dropping a .gltf copies nothing and says to export a .glb") {}
TEST_CASE("dragging the box into the view makes one object on the floor under the pointer") {}
TEST_CASE("that object is undone in one step called Create box") {}
TEST_CASE("a card dropped on the Crate's model field changes its model") {}
TEST_CASE("a model added by another maker appears without a restart") {}
TEST_CASE("a model exported again shows its new shape in the view and on its card") {}
TEST_CASE("a model that won't import shows as a card with its fault") {}
TEST_CASE("frames are drawn while a large model imports") { /* --count: frames go on between the drop and the card's picture */ }
```

Run both editor benchmarks, and `editorFrame` with a script that drops a 200,000 triangle model, and give the longest frame.

Picture: `content.png`, beside the prototype's shelf, for the chief engineer.

Commit: `Browse the project's models and drag them into the level`

### Job 43: The command palette and undo

A person and an agent use the same commands, and the palette is where that shows. It lists what the hub offers and runs any of it on the selection.

**Files:** creates `editor/offers.h`, `editor/offers.cpp`, `engine/command/words.h`, `engine/command/words.cpp`, `tests/unit/offers.cpp`, `tests/unit/words.cpp`, `tests/editor/palette.script`, `tests/gpu/palette.cpp`. Changes `editor/panels/palette.*`, `editor/panels/bar.*`, `apps/cli/main.cpp`. The files in `command` and the command line are Hub's.

```cpp
Result<Json> words(std::span<const std::string> given);   // key=value words as a command's params, as the CLI reads them

struct Offer { std::string title, method, icon; Id object; };
std::vector<Offer> offers(const Json& described, const World& world, std::string_view typed);
```

Ctrl+K opens the palette out of its pill. It lists the hub's methods from `describe` and the scene's objects by name. Choosing an object selects and frames it. Choosing a method shows its params, and `id` is filled in from the selection. What's typed after the method is read as the CLI reads it, which is why that reading moves out of `apps/cli/main.cpp` into `words`. An error from the hub shows under the field with its `detail`.

The bar's undo pill shows `Session::undo`, as "Undo Move Lamp", and Ctrl+Z and Ctrl+Y send `undo` and `redo`. A `conflict` says who wrote since.

Tests:

```cpp
TEST_CASE("words reads key=value the way the CLI did") { /* numbers: value=450 is 450, value=[2,0,0] a list, name=Lamp text */ }
TEST_CASE("typing lam offers the Lamp before any method") { /* numbers */ }
TEST_CASE("every method the hub describes is offered") { /* numbers */ }
TEST_CASE("Ctrl+K, object.set, path and value, Enter changes the selected Lamp") { /* script */ }
TEST_CASE("a refused command shows the hub's reason under the field") {}
TEST_CASE("the pill names the next undo, and Ctrl+Z does it") {}
TEST_CASE("an undo another maker has written over says who") {}
TEST_CASE("Ctrl+K pressed twice quickly leaves the palette shut") {}
```

Run both editor benchmarks.

Picture: `palette.png`, open over the room, beside the page's, for the chief engineer.

Commit: `Run the agents' commands from a palette, and name each undo`

### Job 51: Play and the console

Play puts a running game beside the editor, linked to the same hub, and a change made in one shows in the other. The console is where a person finds out what went wrong.

**Files:** changes `editor/panels/console.*`, `editor/panels/bar.*`, `engine/core/platform.h`, `engine/core/windows.cpp`. Creates `tests/editor/play.script`, `tests/gpu/play.cpp`. The two in `core` are Foundation's.

Play starts `orrery-run <workspace> scene=<id> window hub` with `Program`, and gives no `ticks`, as the game runs until somebody stops it. While the game's window is in front the bar pauses the view, by comparing `Program::pid` with a new call in `platform`:

```cpp
uint32_t front();   // the process whose window is in front, or 0 when there's none
```

Play becomes Stop while it runs, and the game ends with the editor that started it. If it exits by itself with an error, what it printed goes to the console.

The Console tab on the shelf lists the hub's `problems`, the renderer's `faults` and the session's `refusals`, newest first, with a dot on the tab while there's one unread. A problem that's been mended goes from the list by itself.

Tests, by script:

```cpp
TEST_CASE("Play opens a running game and Stop closes it") { /* one orrery-run while playing, none after */ }
TEST_CASE("closing the game's own window turns Stop back into Play") {}
TEST_CASE("the view draws nothing while the game's window is in front") { /* and draws again when the editor's is */ }
TEST_CASE("closing the editor closes the game it started") {}
TEST_CASE("a change made in the editor shows in the game it started") { /* the runner's output counts one edit */ }
TEST_CASE("a broken object file shows in the console and goes when it's mended") {}
TEST_CASE("a refused command is in the console with the hub's reason") {}
TEST_CASE("a model that won't import is in the console with its file") {}
```

Run both editor benchmarks.

Picture: `play.png`, the editor with a game running beside it, for the chief engineer.

Commit: `Press Play, and list what went wrong`

---

## The pass marks

### Job 44: The stage's pass marks

These are the design's sentences for stage 1, and goal 8, each as a test. They add no engine code. If one fails, the fault is in an earlier job.

**Files:** creates `tests/together/seen.cpp`, `tests/follow.ps1`. Changes `samples/room` by adding `captures/room.json` and `captures/room.png`.

```cpp
TEST_CASE("an agent changes a lamp's colour and it shows in a running game") {
    // A hub on samples/room, and orrery-run with window hub echo capture=<file> at=30,edit.
    // Once the capture at 30 is on disk: orrery object.set id=<Lamp> path=light.colour value=[0,0,1] --maker otis.
    // Then the test waits for that edit's line. In the capture at 30 the lit floor at {-1.2, 0, -1.5} has red over blue.
    // In the edit's capture it has blue over red.
}
TEST_CASE("a person following an agent is taken to the lamp as it changes") {
    // Runs in CI. A session as alex follows otis. otis sets the Lamp's colour through ask.
    // Once the change has arrived, followed() frames the Lamp: its middle projects within 2% of the view's middle.
}
TEST_CASE("three makers in one level each see the others' work while it's half made") {
    // Runs in CI. Sessions as alex, wren and halden on one hub. wren drags the Crate in thirty sets under one step,
    // and stops halfway until both the others hold a position between the start and the end.
    // Then their activity has wren's change, and wren's trail has the Crate in both.
}
```

`tests/follow.ps1` does the second one through the real editor: otis says what he's doing with `presence.say`, so that he's there to follow, and it opens `orrery-editor` with a script that follows him. It waits until `presence.list` gives the editor a camera, which the editor only tells once its session is open. Then it sets the colour with `orrery`, and reads `--state` for an orbit centred on the Lamp within 1 cm. It then runs `orrery capture.check name=room` on a copy of `samples/room` and expects exit 0. Last, it moves the Crate as `otis`, runs the check again, and expects exit 1 with `otis` named against the Crate.

`room.png` is taken with `capture.approve` at 1280 by 720, and the director approves it. It's taken again, and shown again, if a later job changes a pixel of it.

The director does each by hand once: sets the Lamp's colour from a terminal while a game runs, follows an agent in the editor, and watches two agents and a second editor work in the room at once.

Commit: `Prove a person and an agent see the same change`

### Job 45: Budgets on both GPUs

A figure from one laptop says little about the look on a card from another maker, and the capture tolerance is a guess until two cards have drawn the same room.

**Files:** changes `bench/bench.cpp`, `docs/budgets.md`, and `samples/room` if the tolerance moves.

Run `tools/dev.ps1 bench all` on the laptop while it's quiet. `docs/budgets.md` gets a row for each of the six stage 1 budgets and stage 0's four again, with the figure, the date, the machine, the GPU and the commit, and the figures with no budget under them.

When the desktop with the Radeon RX 9070 is there, run `tools/dev.ps1 test` on it, then the benchmarks, then `orrery capture.check` against the picture approved on the laptop. Put the two machines' pictures side by side with `marked` between them and give the director the `mean`, `worst` and `share`. The tolerance in `captures/room.json` is set from those, and the director sees the pair before it's widened.

If a budget is missed, stop. Report the figures and where the time goes to the director. Don't change a budget, and don't restructure the renderer or the editor to chase one before there's an answer.

Commit: `Measure the stage 1 budgets on both GPUs`

---

## Stage 1 is done when

- `tools/dev.ps1 test` passes on the laptop with no `tests/gpu` case skipped, apart from the two that run only where there's no GPU, and `gate` is green.
- `tests/together/seen.cpp` and `tests/follow.ps1` pass, and the director has done all three by hand.
- `orrery capture.check` passes on `samples/room` against the picture the director approved, and a check that fails names the maker whose change it failed on.
- `docs/budgets.md` holds a measured figure for each of the six budgets, and each one either passes or has been reported to the director.
- The three tests of the hub writing Git's history have an answer in `reports`, and the director has read it.
- The editor passes section 10's list as far as stage 1 reaches: click to select with an outline, Q, W, E and R, F, Alt to orbit, snapping with Ctrl, every undo named, add component with search, scene and game views side by side, and a command palette listing the commands agents use. Script values in the inspector come with scripts, in stage 2.

## What the design left open

Things I had to decide to write a job, each of which the director or the chief engineer may want decided another way.

- Where the shared workspace is. The design says there's one and doesn't say how a program finds it. On one machine I've taken it to be the workspace a program is started in, and for the editor the last one it had open. An agent started inside a worktree of the game gets a hub of its own that way, without being told.
- How long the hub remembers who changed what. It's the hub's memory, so it starts again when the hub does, and a check run after a restart names nobody. Writing it to the files would change the file format.
- Who stops a hub. The editor never does, and a hub runs until somebody stops it. `orrery-hub` stops on Ctrl+C alone, and one the editor started has no window to press it in. Today that means ending the process. I'd add a `hub.stop` command in stage 2.
- How long an agent's marker stays. The design's "a few seconds" fits an editor that sends five times a second. I gave an agent 30.
- How a person is told from an agent. A maker with a camera is a person.
- What a recording of a live level plays against. A replay starts from the files as they are later, and stage 1 refuses it when they've changed. I'd have a recording carry its own level from stage 2, when a check needs to be played again a week later. That makes the file much larger.
- How large a scene can be. A client reads it in one answer of at most 8 MiB, which I count as over 20,000 objects. The budgets are for 10,000.
- A sun's brightness, which `lumens` doesn't describe. A new field, `lux`.
- Exposure. Set on the camera by hand. Finding it from the picture would make a capture depend on the frames before it.

## What I checked and what I didn't

The first draft was checked against the design at revision 8, stage 0's plan, the skills, the ledger and the engine's headers on `stage-0-foundation`. The second was checked against the design at revision 10, the first cold read, the headers again, Tasks 12 to 16 with the notes for 12 to 14, the research report's last section and the toolkit check's movement report. For this version I read the second cold read, the design at revision 11, the notes for Tasks 12 to 14 as they stand now, the hub, undo and command code, the command line's source, and the CI's scripts, build workflow and pages on `main`. The toolkit check still has no report on frame time or memory.

The interfaces this plan takes from stage 0 are in the headers, or come from Tasks 12 to 16, which aren't built. `Link::take` and `engine/link` are as the chief engineer's notes for Task 14 have them. Nobody has written that code, and `Change` is my name for what `take` gives. The shape of the notice a delete gives is Task 12's to settle, and `replaced` in jobs 6, 53 and 56 follows it.

Every tag and commit in the Libraries table matched `git ls-remote` on the evening of 24 December. The two zips are on their release pages under the names given. I read these on their own pages or in their own files: NVRHI's options and the four type names in `device.h`, the versions fastgltf fetches for itself, glTF's default for metal, how doctest works out what to skip, Microsoft's page on the Graphics Tools feature, and GitHub's limit on a folder. `near` and `far` are empty macros in the Windows SDK on this laptop, and Direct3D's debug layer is installed on it.

I went through every job again for the files and types it uses, and mended the table from that. A script then found no two jobs that can run together with a file in common, and counted the rounds. It only knows the files a section lists. A job that turns out to need another would change the answer, and so would two jobs whose panels need something in `desk.h` I didn't think of. The script always hands out the job with the longest chain behind it first, and another order might do a little better. At four it could save one round at most, since the longest chain is fifteen.

I built nothing and ran nothing of the engine. I looked up one library call, SDL's message box, which its own pages say works before SDL is started. I looked up none in Slang, fastgltf or Dear ImGui, and each job that uses one says to. I didn't look up the tags and commits again for this version. I didn't look at the licences again. I don't know whether NVRHI builds against DirectX-Headers `v1.721.2`, whether fastgltf builds against the newer simdjson and simdutf, whether `dxil.dll` is still needed, whether GitHub's runner can open a window, or whether its software renderer traces rays. That the linker lists no import for a library nobody calls is from memory, and so is `.invalid` being a domain ending nobody can own.

These numbers are guesses, and each is named once where it's used: the capture tolerance, `cameraLife`, `markerLife`, `recentLimit`, `lightLimit`, `settle`, the default exposure, and the size at which a scene no longer fits in one answer. AgX's constants aren't checked.

I searched the page for the words `how-we-write` lists. Nobody else has read this version. The parts that are new since the second read are the ones to look at first: `reload` in job 20, `at=edit` in job 28, the hub's three places in job 53, the two ways of cutting commits in job 48, and jobs 55 and 56.
