# Orrery: engine vision and design

Author: Alejandro Vicente Vasquez
Date: 24 December 2026
Revision: 12
Status: approved by the owner. Stage 0 is being built.

## Tags and terms

Tags used on claims:

- **[notes]** From Zombies2's own files.
- **[measured]** Counted in the Zombies2 folder on 24 December.
- **[source n]** Linked at the end.
- **[summary]** Reported by a research pass on 24 December. The original wasn't opened.
- **[call]** A design choice in this proposal.
- **[guess]** A figure nobody has measured.
- **[not checked]** A library named with no research behind it.

Terms:

- **Maker.** An agent or a person doing work on the game, as in Zombies2's notes.
- **Workspace.** A git worktree with its own hub.
- **Hub.** The process that holds a workspace's project state.
- **Runner.** A process that runs the game. A headless runner has no window.
- **Command.** Anything a client asks the hub or a runner to do.
- **Check.** A file naming a scenario and what must be true at the end of it. A runner executes it.
- **Capture.** An image taken from a runner. An approved capture is one a person accepted, stored for later comparison.
- **Benchmark.** A timed measurement the CLI runs on an idle machine. A check can't do this job, since a check has to give the same result on a loaded machine.

## 1. What this is

A C++ game engine for first-person, third-person, top-down and 2D games, made for a team where most makers are agents. Zombies2 is the first game it has to carry.

Its main feature is that many makers change one game at the same time, and each can run the game to check their own change. No engine found in the research does this [summary]. Unreal's and Unity's MCP servers, and the community ones for Godot, each connect to one editor process [source 1, 15, 13].

The owner set two further aims on 24 December: high-quality graphics, and speed in the game, the editor and the makers' runners. Section 9 turns both into targets.

The owner added a third aim the same day: nobody waits to see a colleague's work. The level is a shared board, the way a Miro board is for a team. Every maker is on it at once, each sees where the others are, and each sees what the others are making while it's still half made. The wait this removes is the one where a colleague's work can't be seen until they've finished it and handed it over.

## 2. Evidence from Zombies2

Each row is recorded in the project's files or counted in its folder.

| Finding | Where | Requirement |
| --- | --- | --- |
| Kit, Otis and Juno queued about three and a half hours for the one Unreal on 23 December. A turn announced as 12 minutes ran past 25. | `docs/research/speed.md` [notes] | Each maker starts their own runner. |
| Two editors on one project share `Saved/` and can corrupt each other's state. | `docs/research/04-ai-tools-and-pipeline.md`, citing an Epic skill file [notes] | Runners share only the project files and a write-once cache. |
| The code was built four times in an hour, mostly to change three numbers. A build takes 3 to 4 minutes, and 6 to 8 from a change to a picture. | `speed.md` [notes] | Tuning values are data and can change in a running game. Gameplay scripts reload when their file is saved. |
| Each change to a lamp meant restarting play, about 90 seconds. | `speed.md` [notes] | A command reaches a running game with no restart. |
| Rules hung on Unreal's animation notifies can be dropped at low blend weight, and can't be tested without a level. The project built its own marks instead. | `docs/log/2026-12-23-reload-build.md`, `docs/reloading.md` [notes] | Marks belong to the timeline asset and are fired by the simulation. A check can run them with no level loaded. |
| A script works out for itself when a zombie's blow lands, with the comment "The game doesn't tell a script when a blow lands". | `Tools/house/watch.py` [notes] | Every gameplay event is written to a stream that scripts, checks and makers can read. |
| The HUD is painted in C++ (`HudView.cpp`, 13 KB). An HTML mockup of it sits in the art source. | `Source/Zombies2/Hud`, `ArtSource/Hud/mockup.html` [measured] | A HUD is authored as text and previews against a scripted scenario with no game running. |
| Screenshots come from the editor, and `Saved/Gun/crop.py` cuts the panels off. | `reload-build.md` [notes] | One command takes a capture from any camera at any size. |
| The climbing test "needs a good frame rate" and waits until no Blender is running. | `reload-build.md` [notes] | The simulation uses a fixed step. A check gives the same result on a loaded machine. |
| 993 `.uasset` files, 575 MB, all binary. | `Content` [measured] | Everything a maker authors is a text file. Models, textures and audio stay as source files beside it. |
| Models, animation and sounds already come from scripts in `Tools/` and `ArtSource/`. | [measured] | A script that makes an asset uses the same commands and validation as the editor. |
| The lowest free memory in the day's records was 3.9 GB of 32. | `speed.md` [notes] | The hub and a headless runner have memory budgets (section 9). |
| The settings recommended for the game's look in Unreal use hardware ray tracing for global illumination and for shadows from every local light, with upscaling from 58 to 67% of 1440p. The target is 60 frames a second with the game under 6.5 GB of video memory. The figures are estimates and none has been profiled. | `docs/research/03-realism-unreal.md` [notes] | The renderer aims for the same look at 60 frames a second on this laptop, inside the budgets in section 9. |
| A maker ran out of context twice in one evening and re-read four handbooks. | `speed.md` [notes] | A maker can list the commands and read one description at a time. |

What the engine won't change. Makers waited about 17 of their 49 hours on 23 December, and `speed.md` gives the length of Blender runs as the reason, 35 to 41 minutes each on the hands [notes]. The engine doesn't shorten a Blender run. It can make the game the quicker place to judge movement, which is change 2 in that study.

## 3. Lessons from Unreal, Unity and Godot

| Engine | Keep | Avoid |
| --- | --- | --- |
| Unreal | Depth of tooling in every discipline. In 5.9 its MCP tools reach Blueprints, widgets, MetaSounds and Niagara [source 1]. | Binary assets, with file locking as the answer to merging [source 2]. Reported MCP bugs where a read call changed a Blueprint and returned success [source 3]. Live Coding that doesn't update objects that already exist [source 4]. Widget animation authored only in the visual designer [source 5]. |
| Unity | Prefab variants that store their overrides on a base prefab [source 6]. A merge tool that understands IDs [source 7]. | A merge that can write a wrong value with no conflict marker [source 7]. Two runtime UI systems [source 8] and several render pipelines [source 9]. |
| Godot | Text scenes that omit defaults and give each node a permanent ID [source 10]. One timeline that animates any property, calls functions and plays audio [source 11]. Code and scene reload in a running game [summary]. | A headless mode that can't render [source 12]. Merge breakage when a node stores a large value on one line [source 14]. |

Zombies2's lighting notes report that Creative Assembly built its own lighting for Alien: Isolation 2 and called Lumen better suited to brighter scenes [notes]. That's a rival engine team's view and it hasn't been tested here.

## 4. What exists already

- **MCP servers from Epic, Unity and Roblox.** Each attaches to a single editor [source 1, 15, 16].
- **Small engines described as AI-native.** The ones found are 2D or early, and none covers several agents on one project [summary].
- **An AI writing an engine.** The Cherno's October video showed it [source 19]. His later code review reportedly found the result solid and not groundbreaking [summary].
- **Agents marking unfinished work as complete.** One study reports that 70% of failed attempts ended that way. Another found that checks which run the game judged results better than a model watching video [summary].
- **Live editing by many people.** Figma orders every change on a server, and the last writer wins per property [source 17]. Unreal's Multi-User Editing syncs level edits live and most other assets on save [summary].

The gap is an engine where many makers write to one project and each proves a change by running it [call].

## 5. Goals, non-goals, anti-goals

**Goals**

1. Eight makers edit one scene at once with no queue. Edits to different properties never collide. When two makers set the same property, the later value stands and the earlier maker is told.
2. Any maker can start a headless runner, send it input, read its events and take a capture, inside the budgets in section 9.
3. A changed value shows in a running game inside the live-edit budget, and a changed script inside the script-reload budget.
4. The graphics reach the look Zombies2's Unreal settings aim for, using ray-traced shadows, global illumination, volumetric fog and upscaling, at 60 frames a second at 1440p output on this laptop.
5. The editor stays inside its frame budget on the largest scene and never waits on an import or a build. It also passes the list in section 10.
6. Zombies2's reload, HUD, audio and zombies can be built to the standard its design asks for.
7. First-person, third-person, top-down and 2D games use the same engine, with the camera as a component.
8. Every maker sees every other maker's work in the level as it's made, finished or not. Nobody waits for a hand-over to see it.
9. A game built on the engine holds its worst frame as well as its average. The causes of hitches that are built into Unreal are designed out, by the promises under Steady frames in section 9.

**Non-goals** (not now)

- Matching Unreal feature for feature. Virtual geometry like Nanite and large open worlds are out.
- Consoles, mobile and macOS. Windows comes first, with platform code in one layer.
- Networking and co-op. Zombies2's roadmap recommends solo [notes].
- General visual scripting. State machines and timelines get graph editors first.

**Anti-goals** (failure even if it runs)

- An MCP server added to a single editor.
- A second system for something the engine already has.
- An editor with the default debug-UI look.
- A feature a maker can't drive and check from the command line.

## 6. Design rules

1. **Text with permanent IDs.** One small file per object. Defaults are omitted. Keys are sorted, one property per line. A collection inside a file is a map keyed by ID and never a list. Two makers adding to it then don't collide.
2. **One validation for every change.** The editor, the CLI, scripts, agents and undo send the same commands through the same validation. A hand-edited file or a git pull passes through it too (section 8).
3. **Project state and the running game are separate processes.** The hub never runs the game and never waits on it.
4. **Fixed-step simulation.** The game advances in fixed ticks, separate from drawing. The same build with the same seed and inputs gives the same result.
5. **One description per component.** It generates the inspector, the file format, the script interface, the command schema and the reference page.
6. **Observable.** A capture can be taken of anything drawn. Every gameplay event is recorded with its tick.
7. **Live edits.** Values change in a running game. Scripts reload when saved.
8. **Reads change nothing, and a failure is a structured error.** Loading an old file doesn't rewrite it.
9. **No duplicate systems.** One game UI system, one lighting path, one object model, one timeline. Interchangeable back ends behind one interface, such as an upscaler per GPU vendor, don't count.
10. **Budgets are measured.** Each performance budget in section 9 has a benchmark, and a change that breaks a budget fails. The figures are guesses until first measured. After that only the owner changes one.
11. **One shared level by default.** Makers work in the same live level and see each other's unfinished work. A workspace of one's own is the exception (section 8).
12. **Nothing a frame can't afford.** Work that could take longer than a frame is done before play, or as jobs off the frame, or in capped pieces across frames. Gameplay code is given no way to stop the game and wait. The promises are under Steady frames in section 9.

The engine's own source follows `.claude/skills/how-we-write-code/SKILL.md`: short whole-word names, one topic per file, and a function or class only where it has earned its place.

## 7. Approaches considered

| | Approach | For | Against |
| --- | --- | --- | --- |
| A | Stay on Unreal and add tooling: one editor per agent on its own port, git worktrees, scripts as the source of truth. | Cheapest. Keeps Unreal's graphics and tools. Zombies2 partly works this way already. | Assets stay binary. Builds stay at minutes. Each editor needs gigabytes of memory, and the queue is shorter but still there [guess]. |
| B | Build on Godot: text scenes, MIT licence, an editor that exists. | The quickest route to a usable editor. | The limits in section 3 apply. Its editor assumes one process owns the scene [call]. |
| C | A new C++ engine built to the section 6 rules. | The rules hold from the first commit. | The most work by a wide margin [guess]. |

**Selected: C,** by the owner on 24 December 2026. A would ship Zombies2 soonest, and decision 3 in section 14 covers running the two side by side.

## 8. Architecture

### Processes

| Process | What it does | Window | Count |
| --- | --- | --- | --- |
| **Hub** | Holds the project in memory, validates commands, writes the text files, picks up edits made outside it, and serves clients. | None | One per workspace |
| **Editor** | A client of the hub with a 3D viewport and panels. | Yes | Any number |
| **Runner** | Runs the game. Stays linked to the hub for live edits, or runs alone as an exported game. | Optional | Any number |
| **CLI** | Sends commands, starts runners, runs checks and takes captures. Works on the files directly when no hub is running. | None | Any number |

Agents reach the hub through MCP over HTTP, where one process serves many clients. A stdio proxy covers clients that only use stdio [source 18].

### Files

A scene is a folder with one file per object. A sketch of the format, not final:

```json
{
  "id": "e_7f3k2m9q",
  "name": "Lamp",
  "parent": "e_2b8d1x0c",
  "light": { "colour": [1.0, 0.72, 0.4], "kind": "point" },
  "transform": { "position": [1.2, 0.0, 2.1] },
  "v": 1
}
```

- **Format.** JSON under strict layout rules [call]. Agents and existing tools already read it. The clean merges come from the layout rules.
- **References** are by ID, with a readable name stored beside the ID.
- **Prefabs** are one file each, holding their objects in a map keyed by ID. An instance stores the prefab's ID and its overrides.
- **Source assets** (`.glb`, `.png`, `.wav`) stay in the project. A small text file beside each holds its ID and import settings. Imported data goes to a cache keyed by content hash and kept outside every workspace. A second workspace then doesn't import again.
- **Versions.** Every file has a schema version. An old file is migrated in memory when it loads. The file on disk changes only when a command writes to it or a migrate command runs.
- **Settings** are split by topic into several files. A write-up on parallel agents in Godot reports that its one settings file is where their branches conflict [summary].

### How a change travels

1. A client sends a command, for example "set `light.colour` on `e_7f3k2m9q`", tagged with the maker who sent it.
2. The hub validates it against the component's description. A command that fails gets a structured error.
3. The hub applies commands in the order they arrive. The last writer wins per property, and the maker whose value was replaced is told both values. A client can attach the value it expected to replace, and the hub rejects the command if that value has changed.
4. The hub writes the file at once and tells every client, linked runners included. The disk is always the truth and there is no save step.
5. Undo is per maker.

Ordering on a server and last-writer-wins per property are Figma's model [source 17]. The expected-value option and per-maker undo are additions [call].

Files also change outside the hub: a git pull, a hand edit, or the CLI working with no hub running. The hub compares the new file with what it holds, turns the difference into commands and validates them. A file that fails is reported and the hub keeps the last valid state. Undo doesn't cover these edits. Git does.

### Workspaces

- **One shared workspace is where the team works.** Every maker on a game connects to the same hub and works in the same level. Each sees the others' commands as they land and where the others are (Presence, below). Unfinished work is visible to everybody from its first change. Each maker starts their own runner.
- **A workspace of one's own is the exception.** It's for work that would break the level for everybody while it's half done, such as restructuring a whole scene. It joins the shared one by a git merge. A validate command then reads every merged file, since a merge can produce a file that parses and is still wrong.
- **Watching.** The editor can attach to any workspace's hub.

This is about the game: its levels, objects, assets, settings and scripts. The engine's own C++ still goes through a branch and a pull request, because half-written code compiles for nobody.

Sharing has a cost, and the first version of this design gave each job its own workspace to avoid it. A maker's check now runs in a level that holds everybody's unfinished work, so it can fail because of something a neighbour has half made. Three things keep that workable [call]. A check's report names the maker who last changed each object it failed on, so a maker can tell their own fault from somebody else's. A runner started for a check takes the level as it stood at one point in the hub's order, so the level doesn't change under a check halfway through. And drafts, where a maker's unfinished change is seen by everybody and counted by nobody's checks until they call it ready, are planned for stage 6 and move earlier if this starts to hurt.

Claims on an object ("Remy is working on this") come in stage 6. So does live editing across computers. Until then a hub answers only its own machine, and people on other machines work in workspaces of their own and merge.

### History and review

Seeing each other's work is live and needs no commit. Git and GitHub keep doing what they're good at: history, review, backup and releases. A research pass on 24 December 2026 found no tool that has both live editing and Git's kind of history, and no team that has written about running a live level on Git [source 25]. So what follows is a direction reasoned from how Git and GitHub are documented to work. Nobody has built it, and four tests on a scratch repository come before anything is built on it [call].

- **The hub writes Git's history.** In the shared workspace the hub is the only writer to Git, for the same reason it's the only route to the world. Makers don't run `git commit` there.
- **A commit is one maker's piece.** The hub cuts its one order of changes into commits, each a run of changes by one maker, with that maker as the commit's author and the hub as its committer. The hub's own log stays the full record and the commits are checkpoints of it. `git blame` then gives a maker for each property, and one object's history is one file's log. None of the live tools in the research records who changed which object.
- **A live branch and `main`.** The hub's commits go to a live branch that only the hub may push to. Work reaches `main` through a pull request opened from a snapshot of the live branch, which holds still while it's reviewed and the level carries on. CI checks it as it checks any pull request.
- **Merges happen at the edges.** A workspace of one's own coming back, or a maker who worked offline, is merged in the hub by object ID and property, and then validated, since a file can merge cleanly as text and still be wrong as a world.
- **Source art is the only part that needs large-file storage.** Models, textures and sounds are binary. Each has a small text file beside it, so everything else stays in plain Git.

The four tests are these. The hub's way of committing is run with two makers changing files at once, to count the commits an hour of editing makes and find what upkeep the hub owes Git. A folder is pushed past 3,000 entries, which GitHub lists as a limit, because the answer decides how object files are split into folders. A signed commit whose author differs from its committer would be pushed, to see how GitHub treats it, but that test is left out for now, since it needs a signing key on the owner's account and nothing yet asks for signed commits. And two snapshots are promoted one after the other, by squash and by merge commit, to see what the second pull request shows.

Three of the four were run on 25 December 2026, and they're written up in `reports/Three tests of the hub writing Git's history.md`. The director settled two things from them the next day. From stage 2, a scene's object files go into subfolders named for the first letter or two of each object's ID. GitHub took a folder of 10,000 files without complaint, but its website lists only the first 1,000, and every commit costs more as a folder grows. And a snapshot reaches `main` by a merge commit, with its separate commits kept. After a squash, the next snapshot conflicted with the first, and `git blame` on `main` named the hub for a line a maker had changed. A pull request lists at most 250 commits, which stage 2's plan has to allow for. Two things are still open: whether the hub gets a GitHub login of its own, and whether an agent is named as a commit's author.

One problem is left over that Git doesn't solve. A list of changed lines tells a reviewer little about a level, and every tool in the research is weak here. The editor will need a way to show what changed between two commits in a form a person can judge [call].

### Presence

A maker can see where the others in the workspace are. Each editor tells the hub where its camera is and what it has selected, a few times a second [guess]. The hub passes that to every other client. In the viewport a colleague shows as a named camera in their own colour, with their selection outlined in it. Clicking one makes your view follow theirs. No picture is sent. Your machine draws the scene from their position, so following costs one more camera and no video [call].

An agent has no camera, so the hub gives it a place from what it does. Its marker sits at the objects it last read or changed, and it carries a line the agent can set, such as "moving the lamps in the hall". Following an agent takes your view to wherever it works, as it works. Agents show as quiet markers until you hover over one or follow it, because twenty of them moving at once would hide the scene [call].

Presence is no part of the world. It's never written to a file, it takes no place in the order of commands, and it's left out of replays and the state hash. A client that stops sending drops from view after a few seconds [call].

When an agent starts a runner to check its change, the editor can show that run live in a small window. That comes in stage 2, when there's a game to run. Until stage 6 the makers you see are the editors and agents on your own machine. People on other computers appear when live editing across computers does.

### Simulation, captures and checks

- **Fixed step** at 60 ticks a second. A headless runner can go faster than real time.
- **Input scripts** press the game's input actions at given ticks.
- **Replays** store the seed, the inputs, and any live edit or script reload with the tick it arrived on. Running one again gives the same state hash on the same build. The same hash on a different machine isn't promised.
- **Captures** come from any camera at any tick. A board places labelled captures side by side, as the project's `board.png` does today.
- **Events** can be queried, for example every blow landed between two ticks.
- **Checks** run in a fresh runner started from the workspace's files. A job is done when its checks pass.
- **GPU use.** A headless runner simulates on the CPU and uses the GPU only for a capture. Several can share one GPU [call, not measured].

## 9. Systems

Stage numbers refer to section 12. Every library named in the research is permissively licensed [summary].

| System | What it does | Built on [call] | Stage |
| --- | --- | --- | --- |
| Rendering | Deferred shading with PBR materials. One ray-tracing scene used for shadows from every light, global illumination, ambient occlusion and reflections. Volumetric fog, exposure, bloom, tone mapping, colour grading, decals, upscaling. A separate pass draws first-person arms at their own field of view. The tiers are under Graphics below. | NVRHI (NVIDIA's layer over Direct3D 12 and Vulkan), with Direct3D 12 first. It supports ray-tracing pipelines and ray queries [source 20]. Shaders in Slang. | 1, 5 |
| Jobs | Spreads simulation, animation, import and render command recording across CPU cores. | enkiTS | 0 |
| Window and input | Keyboard, mouse and gamepad through named actions in a text file. | SDL3. GLFW has no gamepad rumble [summary]. | 1, 2 |
| Objects | Objects with components, parent and child transforms, prefabs. | flecs (an entity library with reflection), confirmed or replaced by EnTT in stage 0. | 0 |
| Model import | glTF meshes and materials in stage 1. Skeletons and clips are imported in stage 3, with the animation that plays them. In stage 1 a material is whatever the model file says, and how a surface becomes a text file is decided before stage 3. | fastgltf | 1 and 3 |
| Physics | Character controller, ray casts, triggers, ragdolls. | Jolt | 2 |
| Scripts | Gameplay in typed scripts that reload when saved. A type checker runs before the game does. C++ is for the engine and heavy game systems. | Luau (typed Lua from Roblox), with bindings generated from the component descriptions. | 2 |
| Timeline | Animates any property of any object, plays clips, sounds and effects, and carries named marks. Can start from a mark and run at any speed. | Written for this engine | 3 |
| Skeletal animation | Sampling, blending, additive layers, two-bone and aim IK. State machines and blend trees are text assets with a graph view. | ozz-animation for sampling and blending. State machines and events are written for this engine. | 3 |
| HUD and menus | UI elements are objects with UI components, and the inspector, commands and timeline all apply to them. Layout, styles, data bindings and transitions. Mouse, keyboard and gamepad navigation. The same UI on a surface in the world. Elements painted by script. | Written for this engine, with Yoga for layout and FreeType for text [not checked]. | 3 |
| Screen effects | Colour drain, blur, vignette and directional tint driven by game values. | Part of the renderer | 3 |
| Audio | Sound events with variations, named parameters, buses, ducking, reverb zones, occlusion, music layers. | miniaudio for playback. The event layer is written for this engine. | 3 |
| Effects | Particles, decals, flashing lights, trails. | Written for this engine | 4 |
| Navigation and AI | Navmesh path finding, state machines for behaviour. | Recast and Detour [not checked] | 4 |
| Cameras | First-person, third-person, top-down, 2D and cinematic rigs, blends between them, shake and knock. | Written for this engine | 2 |
| 2D | Sprites, tile maps, 2D physics. | Not selected | 6 |
| Export | A runner with packed assets. Export runs the game headless for a few seconds and reports the result. | Written for this engine | 5 |
| Unit tests and profiling | Unit tests for engine code, a frame profiler. | doctest, Tracy | 0 |

RmlUi was considered for the HUD. It's HTML and CSS in style, with animation and data binding built in [summary], and it would reach a first HUD sooner. It has its own animation and binding beside the engine's and no permanent IDs, which breaks rules 1, 5 and 9.

### HUD authoring

Zombies2 paints its HUD in C++ so that everything on screen shares one set of sizes and colours [notes]. The HUD system keeps that property and removes the need for a programmer on every change. These are the rules it is built to [call]:

- **One element, one small file.** Ammo, points, a prompt and the round number each have their own HUD file. A screen file lists the elements it shows and where.
- **One theme file.** Colours, type sizes and spacing are named once. An element uses the names and never a raw value. Doubling the text size or adding a colour-blind option is then one edit.
- **The game never knows the HUD.** Game scripts publish named values such as `player.ammo`, and events. An element binds to them. No element asks for a value every frame, and no game script mentions an element.
- **No logic in a HUD file.** It holds layout, style, bindings and transitions. Anything worked out, such as a points streak adding up, is a small script that publishes a value.
- **Motion is named.** A transition such as `appear` or `pulse` is defined once and reused. A sequence across several elements is a timeline.
- **Every element has scenarios.** A scenario is scripted values over a capture from the game. It includes the awkward cases the studio's own guide lists: 5 points and 128,450, no bullets, round 1 and round 57 [notes]. The HUD designer plays a scenario with no game running.
- **The studio's readability rules run as checks** [notes]. Text is at least 18 pixels tall at 1080p. Contrast is 4.5 to 1 against the capture behind it. The layout holds at 1280 by 720, 1440p and 21:9. A grey version shows anything that depends on colour alone.

### Graphics

The look to reach is the one in section 2's last row. The main choice is to trace visibility with ray queries and build no shadow maps [call]. One ray-tracing scene then serves shadows, global illumination, ambient occlusion, reflections and the path-traced mode. A shadow map has to be drawn and stored for each light. A traced shadow needs no storage per light and costs one ray for each pixel the light reaches. A room has few lights, which keeps that affordable [summary]. Sampling a few lights per pixel, which fixes the cost however many lights there are, is in the Later tier.

| Tier | Features | Stage |
| --- | --- | --- |
| First | Deferred shading, ray-query shadows for every light on static geometry, exposure, bloom, tone mapping, temporal anti-aliasing (TAA). | 1 |
| Second | Global illumination from a probe volume (the DDGI method), volumetric fog lit by the same traced shadows, DLSS with TAA as the fallback, denoising for soft shadows, colour grading, film grain. | 5 |
| Third | Ray-traced ambient occlusion and reflections, subsurface scattering and sheen for skin and cloth, FSR and XeSS upscaling, a path-traced mode. | 5 |
| Later | ReSTIR sampling for hundreds of lights, meshlets and a visibility buffer, texture streaming. | After 5 |

- **Arriving with other systems.** Skinned characters join the ray-tracing scene in stage 3, with the first-person arms pass. Decals come with effects in stage 4.
- **Path-traced mode.** A slow path tracer over the same scene gives a path-traced capture. A check can compare a real-time capture against it [call].
- **Denoising.** NVIDIA's denoiser on NVIDIA GPUs and a simpler temporal filter written for this engine on others, behind one interface [call].
- **Hardware.** This needs a GPU with ray tracing. FSR is MIT-licensed, and XeSS runs on any recent GPU [summary].
- **Licences.** DLSS requires notifying NVIDIA before a commercial release and showing its attribution [source 22]. NVIDIA's denoiser and its global illumination and many-light libraries are under its RTX SDKs licence. That licence allows shipping them as binaries inside an application and isn't open source [source 21]. They would be optional plug-ins, with the probe volume written for this engine from the published method [call].

### Performance budgets

Every figure is a target [guess], and nothing has been measured on this laptop. The only renderer timings found are for a desktop RTX 4080 [source 21]. Each budget gets its benchmark in the stage shown.

| What | Budget | Stage |
| --- | --- | --- |
| Hub memory | 200 MB of RAM | 0 |
| Command round trip | 1 ms median, 16.6 ms at the 99th percentile | 0 |
| Headless runner start | 300 ms to first tick | 0 |
| C++ rebuild after a one-file change | 5 seconds | 0 |
| Editor frame on a scene of 10,000 objects | 8 ms of CPU time | 1 |
| Editor start | 2 seconds to a usable window | 1 |
| Live edit reaching a running game | 100 ms | 1 |
| First capture from a headless runner | 1.5 seconds after start | 1 |
| Later captures at 1080p | 50 ms each | 1 |
| Shader reload | 1 second | 1 |
| Script reload | 200 ms | 2 |
| Headless runner memory on a check scene | 1 GB of RAM, and 1 GB of video memory from its first capture | 2 |
| Game frame on this laptop, first and second tiers on | 16.6 ms at 835p to 960p internal resolution and 1440p output | 5 |
| Game video memory, with only the game and Windows running | 6 GB of the GPU's 8 GB | 5 |
| Worst game frame, with the driver's shader cache cleared first | Not set. The owner sets it after the first measurement. | 2 and 5 |

Video memory allows one full-quality view at a time. The editor's viewport pauses while a windowed runner is in front, and a full-quality capture of a game level runs alone [call].

Design choices aimed at the budgets [call]. None is proven to meet them.

- The job system runs simulation, import and rendering work on all cores.
- Assets are baked once into a cache that runners memory-map. A runner reads no source files when it starts.
- A headless runner creates no graphics device until its first capture, then keeps it until it exits.
- Two started runners with nothing loaded wait for work. Each is used for one check and then exits.
- Imports, shader builds and script type checks run as jobs.
- Captures move through shared memory. Commands are parsed with yyjson, which reads over 1 GB a second [summary].
- C++ builds use precompiled headers, unity builds and a compiler cache.
- Tracy records each benchmark.

Windows can also render captures on its software renderer with no GPU, at a speed nobody has published [summary].

### Steady frames

Big Unreal Engine 5 games hitch on PC, and reviewers still found it in 2025 and 2026 releases after a long shader step had run [source 26]. Some of the causes are content a studio can fix at a price. Four are built into the engine: shaders compiled on the player's machine during play, a garbage collection pass that stops every object for a frame, a spawned actor that has to be finished in one call, and gameplay simulation on one thread [source 26]. The first of those is true of every PC engine, this one included.

No engine can promise a game with no hitches. These seven promises take out the named causes and measure what's left [call]. The owner approved them on 25 December 2026.

1. **Every pipeline is listed by the build and created before play.** A pipeline is a set of compiled shaders with its GPU settings. The build writes out every one the game can ask for, and the game creates them at first launch or while a level loads. A draw that asks for one off the list fails a check.
2. **A surface picks from a small fixed set of shaders.** It supplies numbers and textures, and nobody writes shader code for one material. That keeps the list in promise 1 short. Doom Eternal has about 500 pipelines. Detroit: Become Human on PC had about 99,500, and compiling them took two minutes on a strong PC and over twenty on a weak one [source 26]. This one is open until test surfaces show the look in section 2 holds, and it's decision 10 in section 14.
3. **Gameplay code has no blocking load.** A script asks for an asset and is told when it's there.
4. **Loading, spawning and adding physics bodies have a cap for each frame.** Reading and decoding run as jobs. The steps that have to happen on the main thread are measured and stop at their cap, and the rest wait for the next frame.
5. **Script garbage collection is driven every frame, and its longest step is measured.** Luau's collector has one step it can't split, which its own documentation says can pause for tens of milliseconds [source 26]. The benchmark measures it with a heap the size of a real game's.
6. **Engine systems run as jobs on every core. Gameplay scripts start on one thread.** id Tech runs with no main thread and one worker for each core [source 26]. No shipped engine was found that runs many makers' gameplay scripts in parallel, so this design doesn't claim to.
7. **A benchmark fails on the worst frame.** It runs with the graphics driver's shader cache cleared, as a new player's machine would be. The figure is in the budgets table.

This design doesn't promise a game with no hitches, a game with no shader step, or gameplay scripts on every core. The player's driver compiles the pipelines, and does it again after a driver update. Promises 1 and 2 keep that step short and put it before play.

Not checked [source 26]. That tracing with ray queries leaves no separate ray-tracing pipelines to list, which wants checking against NVRHI and DLSS. Doom Eternal's figure, which is from one 2020 interview read in translation. And whether a fixed set of shaders reaches the look, which research can't settle.

## 10. The editor

Built on Dear ImGui's docking branch with a custom style, and imgui-node-editor for graphs [call]. The move, rotate and scale gizmos are our own, drawn by the renderer, so they can be tested with exact numbers and they show in captures. The owner chose that over ImGuizmo on 24 December 2026. In the video, the engine The Cherno said looks and feels good was built this way [source 19].

Panels: 3D viewport, game view, scene tree, inspector, content browser with thumbnails, timeline, HUD designer, state machine graph, console, and an activity panel showing which maker changed what.

The viewport shows the other makers in the workspace, people and agents, and the activity panel lists them with what each is doing. Section 8 says how presence works.

The list it has to pass comes from the differences between the two engines in that video, one built by GPT and one by Claude:

- Click to select in the viewport, with a selection outline.
- Q, W, E and R for the tools, F to focus, Alt to orbit, snapping with Ctrl.
- Every action named in undo, such as "Undo Move Lamp".
- Add-component with search. Script values shown in the inspector.
- Scene and game views side by side.
- A command palette listing the commands agents use.

Look: modern, with the kind of taste Apple's pro apps have. Rounded corners, layered surfaces with soft depth, one type family, one consistent icon set (Phosphor), one accent colour, and movement on every change of state. Dark first, with a light mode. The owner turned down a flatter first prototype on 24 December 2026. A prototype of the editor is agreed before any of its UI is built.

This look asks more of the UI toolkit than the first plan did. Rounded panels are easy in Dear ImGui. Soft shadows, blur behind floating panels and animation all have to be drawn by hand there. Stage 1 starts with a check of whether Dear ImGui can carry the agreed look, and the editor is drawn another way if it can't [call].

## 11. Zombies2 on this engine

| Today in Unreal | On this engine |
| --- | --- |
| `Rules/` and its 24 tests | Script modules with unit tests that need no scene |
| `UArsenal` stepping through marks | Marks on the reload timeline |
| `Hands` (sway, kick, recoil springs) | A script on the arms rig, with IK tying the left hand to the gun |
| `HudView` and `HudPen` | HUD objects with bindings. The streak logic stays a script. |
| `Sounds` (heartbeat by health, a sound per reload step) | Sound events with a `health` parameter, and sounds on marks |
| `GunData` | One text file per gun, tunable while playing |
| `Tools/*.py` driving Unreal | The same scripts sending commands to the hub |
| `ArtSource/` Blender scripts | Unchanged, exporting glTF |
| `watch.py` | Queries on the event stream |

The revolver reload as a timeline. The mark times are the ones in `reload-build.md`. The sound and clip names are placeholders.

```json
{
  "id": "t_revolver_reload",
  "marks": {
    "m_emptied": { "at": 0.45 },
    "m_loaded": { "at": 1.30, "back_to": "m_taken", "sound": "revolver/round_in" },
    "m_opened": { "at": 0.15, "sound": "revolver/open" },
    "m_shut": { "at": 1.77, "sound": "revolver/shut" },
    "m_taken": { "at": 0.85 }
  },
  "tracks": {
    "k_arms": { "clip": "anim/revolver_reload_arms", "target": "arms" },
    "k_gun": { "clip": "anim/revolver_reload_gun", "target": "gun" }
  }
}
```

After `m_loaded` the time goes back to `m_taken` while there is an empty chamber and a spare round, as the build log describes. A script steps the timeline from mark to mark, as `UArsenal` does today.

## 12. Stages

Each stage answers one question and ends in something that runs. No stage has a date. The engine in the video took about 36 hours of agents running unattended [source 19]. Stages 0 to 2 are at least that scope, since that engine had no ray tracing [guess].

**0. Foundation.** Can many makers change one project safely, and quickly?
- Build, unit tests, conventions for agents, file format, component descriptions, job system, hub, CLI, a runner with no rendering.
- Done when eight makers edit one scene through one hub and every command is either applied or reported back to its maker, two workspaces that changed different objects merge without a conflict, a replay gives the same state hash twice, and the stage 0 budgets pass.

**1. See and edit.** Can a person and an agent see the same change?
- The first graphics tier, glTF import, editor with viewport, scene tree, inspector, content browser, gizmos and undo. Captures.
- Presence. The other makers show in the viewport, and a view can follow one.
- The four tests of the hub writing Git's history (section 8), on a scratch repository.
- Done when an agent changes a lamp's colour and it shows in a running game, a person following that agent in the editor is taken to the lamp as it changes, a capture of a room lit by ray-traced shadows matches its approved capture, and the stage 1 budgets pass.

**2. Play.** Can an agent prove a gameplay change?
- Input, physics, character controller, cameras, scripts with reload, events, input scripts, checks.
- A live window in the editor onto the run an agent starts to check its change.
- The hub writes Git's history, if the four tests pass: a commit for each maker's piece, a live branch, and a pull request from a snapshot.
- Done when a first-person room can be walked and shot in, its check passes headless, faster than real time, and the stage 2 budgets pass.

**3. The reload.** Does the engine carry Zombies2's hardest feature?
- Timelines with marks, skeletal animation and IK, HUD, screen effects, audio events.
- Done when the twelve rules in `reloading.md` pass as checks and the owner has played the revolver reload.

**4. Zombies.** Is a round playable?
- Navmesh, behaviour state machines, spawning, boarded windows, rounds, effects.
- Done when 24 zombies chase the player at 60 frames a second at 960p with the first graphics tier, measured in a runner outside the editor, and the owner plays rounds 1 to 15.

**5. Look and ship.** Does it look like the game, and run without the editor?
- The second and third graphics tiers, settings menu, export.
- Done when the owner accepts the front room against the target picture in Zombies2's roadmap, the stage 5 budgets pass, and an exported build starts on a second PC.

**6. Wider.** Can people on different computers edit one level together, each with their own agents?
- Live editing across computers. A hub accepts connections over a network, each person signs in, and a person's agents work under that person's name. Commands are ordered and merged as they are on one machine.
- Presence across computers. Each person sees the cameras, selections and agents of the others.
- Claims and drafts on the hub, graph editors beyond state machines, the 2D toolkit, and a report for each change with before and after captures.
- Done when two people on two computers, each with an agent, edit one scene at once and every command is applied or reported back to its maker.

**7. Other platforms.** Linux first.

## 13. Risks

- **Size.** Reaching Godot's breadth is years of work [guess]. Each stage has to be useful without the ones after it.
- **Graphics.** Ray tracing, denoising and upscaling have to work together inside the frame and video memory budgets. One small engine with a similar renderer still reports light leaks and slow many-light sampling after three releases [source 24]. Probe volumes can leak light through thin walls, and Zombies2's rooms have boarded windows.
- **NVIDIA dependence.** DLSS and NVIDIA's denoiser run only on NVIDIA GPUs [summary]. On AMD and Intel GPUs the look depends on FSR, XeSS and the simpler temporal filter.
- **Content stays hard.** `speed.md` lists cloth, a reload no animation pack sells, and reading hands from film as slow because they're hard [notes]. An engine doesn't change that.
- **Video memory.** Windowed runners compete for the GPU's 8 GB. Windows intermittently freezes a process that goes over its budget [source 23].
- **Luau.** The only debugger found is a small third-party project, and the bindings have to be generated in-house [summary].
- **The HUD system.** Text layout and rendering are a lot of work to do well. If it stalls in stage 3, the fallback is RmlUi with the rule breaks written down.
- **macOS.** NVRHI has no Metal backend [summary]. A Mac version needs MoltenVK or a second renderer.
- **A hub on a network.** Live editing across computers means the hub accepts connections from outside its own machine. That needs sign-in, encryption and a decision about who may run commands, none of which the local hub has [call]. Presence then shows people what each other is looking at, so who may see whom is part of that decision. It is stage 6 work and gets a design of its own first.
- **History for a live level.** No tool found has both live editing and Git's kind of history, so the hub writing Git's history is new ground [source 25]. GitHub's limits on folder size and push rate, and its review rules, were written for branches that hold still.
- **Upkeep.** Each library is a dependency somebody has to keep current.
- **A fixed set of shaders.** Promise 2 under Steady frames limits what a surface can look like. A look outside the set means adding a shader to the engine. If the set grows with every request, the list of pipelines grows with it and the shader step gets long again.
- **Script garbage.** Luau's collector is the one Unreal fault this engine could rebuild by accident [source 26]. It gets a benchmark in stage 2, when scripts arrive.

## 14. Open decisions

Approval of this design is the one thing needed to start. The rest can be settled later, and each has a recommended option.

1. **Approve the design, or say what to change.**
2. **Where the makers run.** All on this laptop, or some on cloud machines too. Cloud machines are Linux with no GPU. That moves the Linux build of the hub, CLI and headless runner from stage 7 to stage 0 and adds software rendering for captures. Recommended: decide before stage 0 starts.
3. **Zombies2 while the engine is built.** Recommended: keep it going in Unreal until stage 3 passes, then move the reload across first.
4. **Gameplay language.** Recommended: typed scripts (Luau) for gameplay and C++ for the engine. The alternative is gameplay in C++ as Zombies2 has now, with slower iteration.
5. **A name.** Decided by the owner on 24 December 2026: Orrery, with the repository at `C:\Orrery`. No trademark search has been done.
6. **Private or open source.** Sets the licence file and where the repository lives. The repository has been private on GitHub since 24 December 2026, and whether it becomes open source is still open. NVIDIA's libraries can't be open-sourced with the engine [source 21] and would ship as optional binaries.
7. **Minimum GPU.** Decided by the owner on 24 December 2026: ray tracing is required (RTX 20-series, RX 6000, Arc, or newer). There is one lighting path and no shadow maps.
8. **Pace.** Stage 0 in one session with a review at each step, or stages 0 to 2 run unattended by many agents. Recommended: stage 0 with review, then unattended.
9. **Agents as commit authors.** Under the direction in section 8 a game's level history names each maker as the author of their changes, agents included. Orrery's own repository carries no AI co-author lines. To be decided before the hub writes its first commit.
10. **A fixed set of shaders.** Promise 2 under Steady frames in section 9. Recommended: keep it, once a few test surfaces (skin, cloth, metal, glass) show the look in section 2 holds. To be decided with how a surface becomes a text file, before stage 3. Without it promise 1 still stands, and the shader step grows with every material made.

## 15. Left to the builder

File extensions and folder layout, the full command list, the wire format between hub and clients, check scenarios beyond the "done when" lines, the editor's colour values, and the order of work inside a stage.

## Sources

1. Epic, Unreal MCP in Unreal Editor: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-mcp-in-unreal-editor
2. Epic, Perforce as source control: https://dev.epicgames.com/documentation/en-us/unreal-engine/using-perforce-as-source-control-for-unreal-engine
3. Unreal forum report on `read_graph_dsl`: https://forums.unrealengine.com/t/unreal-mcp-read-graph-dsl-and-get-node-type-pins-silently-modify-blueprints-create-orphaned-events-and-remove-existing-nodes/2876706
4. Epic, Live Coding: https://dev.epicgames.com/documentation/en-us/unreal-engine/using-live-coding-to-recompile-unreal-engine-applications-at-runtime
5. Epic, animating UMG widgets: https://dev.epicgames.com/documentation/en-us/unreal-engine/animating-umg-widgets-in-unreal-engine
6. Unity, prefab variants: https://docs.unity3d.com/Manual/PrefabVariants.html
7. Unity, Smart Merge: https://docs.unity.com/en-us/engine/current/manual/get-started/project-configuration/version-control/smart-merge
8. Unity, UI system comparison: https://docs.unity.com/en-us/engine/current/manual/uitoolkits/ui-system-compare
9. Unity, render pipelines strategy for 2026: https://unity.com/topics/render-pipelines-strategy-for-2026
10. Godot, TSCN file format: https://docs.godotengine.org/en/stable/engine_details/file_formats/tscn.html
11. Godot, animation track types: https://docs.godotengine.org/en/stable/tutorials/animation/animation_track_types.html
12. Godot Q&A on headless rendering: https://ask.godotengine.org/150510/godot-headless-not-same-godot-window-cant-render-the-backend
13. godot-mcp-runtime README: https://raw.githubusercontent.com/Erodenn/godot-mcp-runtime/main/README.md
14. Godot forum, TileMapLayer merges: https://forum.godotengine.org/t/large-tilemaplayer-nodes-cause-issues-with-merging-git-branches/136301
15. Unity AI and MCP: https://unity.com/blog/unity-ai-mcp-how-to-get-started
16. Roblox Studio MCP: https://create.roblox.com/docs/studio/mcp
17. How Figma's multiplayer technology works: https://madebyevan.com/figma/how-figmas-multiplayer-technology-works/
18. Model Context Protocol, Streamable HTTP transport: https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http
19. The Cherno, Can AI Make a Game Engine?: https://www.youtube.com/watch?v=R_uf5OfMGio. The requirements document he gave both models: https://gist.github.com/TheCherno/ccf5d7656c68423b22398d9474c7af5d

20. NVRHI programming guide: https://raw.githubusercontent.com/NVIDIA-RTX/NVRHI/main/doc/ProgrammingGuide.md
21. NVIDIA Real-Time Denoisers, timings and licence: https://github.com/NVIDIA-RTX/NRD
22. DLSS licence: https://raw.githubusercontent.com/NVIDIA/DLSS/main/LICENSE.txt
23. Microsoft, Direct3D 12 residency and memory budgets: https://learn.microsoft.com/en-us/windows/win32/direct3d12/residency
24. Bevy Solari, a ray-traced renderer in a small engine: https://jms55.github.io/posts/2026-04-12-solari-bevy-0-19
25. Orrery research report, "Let the hub write Git's history", 24 December 2026: `reports/Version control in game engines.md`
26. Orrery research report, "Why Unreal Engine 5 games hitch, and what Orrery can do about it", 25 December 2026: `reports/Why Unreal Engine 5 games hitch.md`. It links each fact to Epic's documents, the studios' talks or a review, and lists what it couldn't confirm.

Sources 1 to 18 and 20 to 24 were read by the research pass and not opened again for this document. Source 19 was read in full. Reported by the research pass with the original not opened: the study figures in section 4 (arXiv 2611.39516 and 2609.33678), The Cherno's November code review, the write-up on parallel agents in Godot (ziva.sh), and the library versions and licences behind section 9.
