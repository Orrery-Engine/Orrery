# Why Unreal Engine 5 games hitch, and what Orrery can do about it

Researched on 25 December 2026. The newest engine is Unreal 5.9, released 10 December 2026 ([Wikipedia](https://en.wikipedia.org/wiki/Unreal_Engine_5), [summary]).

Each line says what kind of source it rests on:

- **[Epic]**, **[studio]**, **[vendor]**: what that company says about its own engine, game or product.
- **[press]**: an outlet's own testing or reading.
- **[reported]**: somebody passing on another's words.
- **[summary]**: I saw a search tool's summary and did not read the page.
- **[mine]**: what I worked out. Nobody has tested it.

## The short answer

We can't promise a game with no hitches. We can promise to remove several named causes, and to measure the worst frame.

Most of Epic's own list of hitches is content and habits, which a studio can fix at a price. A few are built in. Gameplay simulation runs on one thread. The part of garbage collection that finds live objects runs inside one frame in a normal game. Spawning an actor doesn't return until it's finished. And PC shaders are compiled on the player's machine, which is true of every engine, ours included.

## Stutter, cause by cause

The best cause list I found is a tutorial by an Epic engineer, Ari Arnbjörnsson, built on interviews with 18 studios, half of them co-developers: [The Great Hitch Hunt](https://dev.epicgames.com/community/learning/tutorials/6XW8/unreal-engine-the-great-hitch-hunt-tracking-down-every-frame-drop) [Epic], 5 June 2025, updated 8 October 2026. It covers level streaming, physics, actor spawning, shader pipelines, garbage collection, blocking loads, too much gameplay work and UI widgets. My copy was cut off inside the widget section.

### Shaders and pipeline states

A pipeline state (PSO) is a set of compiled shaders plus GPU settings. The driver compiles it on the player's machine, and a draw that needs one too early waits.

Epic's account is [this post](https://www.unrealengine.com/tech-blog/game-engines-and-shader-stuttering-unreal-engines-solution-to-the-problem) [Epic], 4 February 2025. Materials, mesh types and settings multiply into millions of possible PSOs, too many to compile ahead. Until 5.2 Epic advised recording the ones seen in playtests. 5.2 added precaching, which works out the likely ones as an object loads, and 5.3 turned it on by default ([tutorial](https://dev.epicgames.com/community/learning/tutorials/6XW8/unreal-engine-the-great-hitch-hunt-tracking-down-every-frame-drop) [Epic]). Fortnite compiles about 30,000 per match and uses about 10,000 (post).

Epic says it "prevents most kinds of shader compilation stutters" and still has gaps (post). The [current documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/pso-precaching-for-unreal-engine) [Epic], page labelled 5.9, shows what's left:

- Of the global graphics shaders (the renderer's own, outside materials), only Slate, deferred lights, Cascade particles and volumetric fog are precached.
- When a PSO isn't ready, the default is to skip drawing the object until it is. The hitch becomes a late object.
- Precaching uses background threads, and Epic warns of minor frame drops during play.

The tutorial adds that precaching compiles about 4 to 5 times more than gets used, and that some studios with linear games turn it off and ship a recorded list.

Unreal 5.8 began supporting Microsoft's Advanced Shader Delivery, which downloads shaders already compiled for your GPU ([TechPowerUp](https://www.techpowerup.com/354139/unreal-engine-5-8-gets-advanced-shader-delivery-for-less-in-game-stuttering) [press], 27 October 2026). Microsoft says developers can self-serve for the Xbox app on PC ([Xbox Wire](https://news.xbox.com/en-us/2026/12/02/making-easier-build-and-ship-games-xbox/) [vendor], 2 December 2026). In March it said games with very many PSOs are a problem for it ([DirectX blog](https://devblogs.microsoft.com/directx/advanced-shader-delivery-whats-new-at-gdc-2026/) [vendor], 12 March 2026). I found no Steam support.

**Still in shipped games?** Yes, though I couldn't tie any game to an engine version, so none of this shows that a 5.5 or later fix failed.

- [TechSpot](https://www.techspot.com/review/3189-fix-shader-compilation-stutter/) [press], 20 October 2026, found severe shader stutter in some games with their own precompile step. The one I read the detail for, Tiny Tina's Wonderlands, is Unreal 4. It also found AMD's 26.9.2 driver smoothed that game where an NVIDIA card stuttered, so the driver matters too.
- [Tom's Hardware](https://www.tomshardware.com/pc-components/gpus/we-tested-advanced-shader-delivery-on-the-rx-9070-xt) [press] [summary] reportedly saw shader stutter remain in Silent Hill f with Advanced Shader Delivery.

### Levels and assets streaming in

Loaded objects are finished off on the game thread, against a budget of 5 ms a frame by default, and one slow object overruns it ([streaming guide](https://dev.epicgames.com/community/learning/tutorials/qpll/unreal-engine-level-streaming-hitching-guide) [Epic], [summary], no date seen).

Epic's tutorial names these sources. Thousands of separate static mesh actors. Complex physics, since a whole component's bodies enter the physics scene in one frame. A blocking load, which freezes the game until the asset arrives.

Shipped or announced: since 5.1 a blocking load waits only for its own asset and dependencies (tutorial). 5.6 added an experimental shared time budget for loading and an experimental FastGeo plugin for static geometry ([5.6 notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-6-release-notes?application_version=5.6) [Epic]). Physics setup off the game thread was experimental in 5.5 and 5.6, and Epic advised against shipping it (tutorial). I didn't confirm where any of these three stand in 5.9.

**Still in shipped games?** Yes, and this is the best attested one. All [press], on Unreal 5 games, engine version not stated:

- [The Outer Worlds 2](https://www.techpowerup.com/review/the-outer-worlds-2-performance-benchmark/9.html) (2025): "noticeable traversal stutter", after a shader step of about five minutes.
- [Silent Hill: Townfall](https://www.techpowerup.com/review/silent-hill-townfall-performance-benchmark/9.html) (2026): traversal stutter despite a shader step, easing once an area has been explored.

### Spawning

Spawning an actor doesn't return until it's fully built, unlike streamed actors, which can take several frames. Epic's answer is to spawn fewer and simpler ones, or pool them. It says there is "no promise or ETA" for built-in pooling ([tutorial](https://dev.epicgames.com/community/learning/tutorials/6XW8/unreal-engine-the-great-hitch-hunt-tracking-down-every-frame-drop) [Epic]).

### Garbage collection

It runs once a minute and on level change by default (tutorial). Finding live objects stops all object processing for one frame, longer with more objects ([incremental GC page](https://dev.epicgames.com/documentation/en-us/unreal-engine/incremental-garbage-collection-in-unreal-engine) [Epic], read today). Epic suggests staying under about half a million objects.

The fix, incremental reachability, arrived as experimental in [5.4](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-4-release-notes?application_version=5.4) and is still marked experimental. The same page says it isn't fully thread safe and recommends it only for single-threaded builds such as dedicated servers. So a PC game can't use it today.

**Still in shipped games?** I found no measured case that names a shipped Unreal 5 game.

### Gameplay work and UI

Too many ticks, heavy BeginPlay and events, and building large UI widget trees ([tutorial](https://dev.epicgames.com/community/learning/tutorials/6XW8/unreal-engine-the-great-hitch-hunt-tracking-down-every-frame-drop) [Epic]). Epic's advice is to do less and spread it over frames.

## The processor

**I found no published figure for how much of a frame runs on the game thread.** Don't quote one.

Epic's CEO, asked about game simulation: "that's done single-threadedly in each game session" ([Lex Fridman transcript](https://lexfridman.com/tim-sweeney-transcript) [Epic], about May 2025). He gives it as why Fortnite stops at 100 players, and calls concurrency the biggest technical problem Epic is working on.

Epic has also said the render thread "is very often the limiting factor for UE titles" ([5.4 notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-4-release-notes?application_version=5.4) [Epic], repeated in 5.6). These don't contradict each other, but "Unreal is game-thread bound" is too simple.

What has moved off the game thread or been split: rendering to a render thread and an RHI thread, with parallel command recording ([parallel rendering](https://dev.epicgames.com/documentation/en-us/unreal-engine/parallel-rendering-overview-for-unreal-engine) [Epic]). Threaded movement in the Mover plugin ([5.6 notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-6-release-notes?application_version=5.6) [Epic]). A new animation framework, early access in [5.9](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-9-release-notes) [Epic].

UE6 moves gameplay to Verse, which for now "runs on a single thread" ([Road to UE6](https://www.unrealengine.com/news/the-road-to-ue-6) [Epic], 22 June 2026). Spreading it over threads is described as possible later. Early access is targeted for the end of 2027.

**Named examples are thin.**

- CD Projekt Red's Witcher 4 tech demo at 60 fps on a PS5: a PC Gamer writer read a game thread peak of about 13 ms of 16.7 off a conference slide, with the GPU the limit ([PC Gamer](https://www.pcgamer.com/hardware/i-think-its-a-safe-bet-the-witcher-4-will-run-just-as-well-as-its-tech-demo-after-talking-with-ue5-devs-and-analyzing-unreal-fest-tech-data/) [press], 12 June 2025). It's a demo, and the number is a reading of a graph.
- The Outer Worlds 2 becomes much more CPU-limited with hardware ray tracing on, and the reviewer guesses the ray tracing structures are rebuilt too often ([TechPowerUp](https://www.techpowerup.com/review/the-outer-worlds-2-performance-benchmark/9.html) [press]). We require ray tracing, so watch this.

I found no studio saying its shipped Unreal 5 game was held back by the game thread.

## Paying for what you don't use

**The base class: partly true.** Epic says actors cost load time, memory and garbage collector scanning, and that static scenery shouldn't be actors at runtime ([tutorial](https://dev.epicgames.com/community/learning/tutorials/6XW8/unreal-engine-the-great-hitch-hunt-tracking-down-every-frame-drop) [Epic]). Every UObject carries extra data and is collected ([performance page](https://dev.epicgames.com/documentation/en-us/unreal-engine/common-memory-and-cpu-performance-considerations-in-unreal-engine) [Epic]). But "every object goes through it" is wrong. Instanced meshes, Mass and FastGeo exist to avoid it.

On 20 November 2026 Epic said UE6 will have no Actor framework at all ([post](https://www.unrealengine.com/news/an-update-on-blueprints-and-the-path-to-ue6) [Epic]). The reasons given are a new data model, modularity and AI tooling. It doesn't say speed, so don't tell the director Epic dropped actors for being slow.

**The package of renderer features: don't repeat it.** I found no source. Unreal has project settings that drop shader variations you don't need ([rendering settings](https://dev.epicgames.com/documentation/en-us/unreal-engine/rendering-settings-in-the-unreal-engine-project-settings) [Epic], [summary]). Embark reportedly shipped Arc Raiders with Nanite, Lumen and virtual shadow maps off or cut back ([Tech4Gamers](https://tech4gamers.com/arc-raiders-unreal-engine-5-optimization/), [reported] [summary] from Digital Foundry). What's true is narrower: an unused feature can cost you until you switch it off. 5.8 added a setting to remove MegaLights shader compiling from projects that don't use it ([5.8 notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-8-release-notes?application_version=5.8) [Epic]).

## Engines that don't have these faults

### id Tech

**Few shaders.** id's lead engine programmer said Doom Eternal has "vielleicht 500 Pipelines" (perhaps 500), and that very few shaders draw about 97% of the picture ([PC Games Hardware](https://www.pcgameshardware.de/Doom-Eternal-Spiel-72610/Specials/Interview-mit-Lead-Engine-Programmer-Billy-Khan-1360708/) [studio], 28 October 2020, German, translated by the fetch tool). id's 2020 talk says it uses a small number of uber shader variations, meaning a few large shaders that serve many materials ([slides](https://advances.realtimerendering.com/s2020/RenderingDoomEternal.pdf) [studio] [summary]).

**Compiled while the map loads.** In Doom: The Dark Ages a reviewer found no shader stutter, and a few seconds of compiling at map load with no special screen ([TechPowerUp](https://www.techpowerup.com/review/doom-the-dark-ages-performance-benchmark/9.html) [press], 10 May 2025). That game requires ray tracing too.

**Threads.** "Doom Eternal does not have a main or render thread. It's all jobs with one worker thread per core" (Axel Gneiting of id, 21 March 2020, quoted in [Wikipedia](https://en.wikipedia.org/wiki/Id_Tech_7) [reported]).

**Loading.** Smallest textures first so something is always there, fixed memory pools for textures and geometry, and defragmentation while running (the Khan interview). I found nothing from id on how level loading is kept off the frame.

### Decima (Guerrilla, Horizon Zero Dawn)

From [Guerrilla's streaming slides](https://www.guerrilla-games.com/read/Streaming-the-World-of-Horizon-Zero-Dawn) [studio], posted 21 March 2023 about a 2017 PS4 game. Files are queued for asynchronous reads, and objects are set up by a graph of jobs in dependency order. Jobs are split into those that must finish this frame and long ones that fill idle time. Memory defragmentation is capped at 16 MiB a frame. It's a PS4 design and says nothing about PC shaders.

## What a new engine can do from the first day

**Shaders.** Three games show the choices.

| Game | Pipelines | When compiled | Result |
| --- | --- | --- | --- |
| Doom Eternal | about 500 [studio] | not stated | not stated in the interview |
| Doom: The Dark Ages | not found | map load, seconds [press] | no shader stutter [press] |
| Detroit: Become Human, PC | about 99,500 [studio] | all at first launch | stutter gone, 2 minutes on 64 threads, over 20 on a weak PC |

The Detroit figures are from its porting team ([GPUOpen](https://gpuopen.com/learn/porting-detroit-1/) [studio], 21 September 2020). Artists had built a shader tree per material. So compiling everything up front works at any count, and the count decides how long the player waits.

To know every pipeline at build time [mine]: surfaces choose from a fixed set of shaders and supply only numbers and textures. The list of shader, mesh kind and render settings is then finite and the build can write it out. The game creates all of them at first launch or map load. A draw that asks for one not on the list fails a check. Our design traces with ray queries, which run inside ordinary shaders, so I'd expect no separate ray tracing pipelines. That needs checking against NVRHI and DLSS.

Knowing the list at build time doesn't compile it at build time. The player's driver still does that, and again after a driver update.

**Loading** [mine, except where a game is named]. Read and decode on worker threads, with setup as a dependency graph of jobs (Horizon). Give the few steps that must happen on the main thread a time cap a frame, and measure them. Offer no blocking load to gameplay code. Add physics bodies and spawn objects in capped batches.

**Garbage.** Our C++ has no collector, but our scripts do. Luau's is incremental, with one step per cycle that can't be split and can cause pauses "on the order of tens of milliseconds" ([Luau performance](https://luau.org/performance) [vendor], read today). The host can drive collection every frame, which Luau recommends for games. This is the one Unreal fault we could rebuild by accident.

**Threads** [mine]. Doom Eternal shows an engine with every system as jobs. It doesn't show that gameplay scripts written by many makers can run in parallel, and I found no shipped example that does. Sweeney says hand-written multithreaded gameplay code is why Epic never tried.

## What I'd have the design promise

| Promise | Comes from |
| --- | --- |
| Every pipeline is listed by the build and created before play. An unlisted one fails a check. | Epic's coverage gaps and skipped draws. Detroit. |
| A surface picks a shader from a small fixed set. No shader code per material. This has to be settled with the material format, before stage 3. | 500 pipelines against 99,500. |
| Gameplay code has no blocking load. | Epic's synchronous loading section. |
| Loading, spawning and physics insertion on the main thread have a cap per frame. | Epic's streaming, physics and spawning sections. |
| Script garbage collection is driven each frame, and its longest step is measured with a game-sized heap. | Epic's collector. Luau's own warning. |
| Engine systems run as jobs. Gameplay scripts start on one thread, and we say so. | id Tech. Sweeney. |
| A benchmark fails on the worst frame, run with the driver's shader cache cleared. Today's budgets give a frame time but no rule for spikes. | Epic tells studios to test this way, or the cache hides the hitches. |

I would not promise "no hitches", "no shader compiling" or "gameplay uses every core".

## What I looked for and couldn't confirm

- A game thread share of frame time, for any shipped game.
- A studio saying the game thread limited its shipped Unreal 5 game.
- Measured garbage collection hitches in a named shipped Unreal 5 game.
- Traversal or shader stutter tied to a specific engine version, especially 5.6 and later.
- Any evidence that renderer features can't be taken apart.
- How id explains avoiding shader stutter. Digital Foundry asked in a video interview with Billy Khan, and I didn't get the answer.
- Digital Foundry's own analysis of anything. Its site and Eurogamer are closed to the search tool, so I left them alone. All I have from them is secondhand.
- Where FastGeo, async physics setup and the unified loading budget stand in 5.9.
- id's own account of level loading off the frame.
