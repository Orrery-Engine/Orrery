---
name: runtime
description: The Runtime department, which looks after the simulation and the orrery-run program. Read it before changing engine/sim or apps/runner.
---

# Runtime

Runtime builds what runs the game: the simulation in `engine/sim` and the `orrery-run` program in `apps/runner`. In stage 0 that means a fixed-step loop, input, events and replays, with nothing drawn. Physics, scripts and animation join in later stages.

## The same run has to give the same result

With the same build, the same seed and the same inputs, a runner is meant to end on the same hash every time. Everything an agent does to prove its work depends on that. An agent that sees a check pass on one run and fail on the next stops trusting checks.

Zombies2 shows the cost of not having it. One of its play scripts "needs a good frame rate", and it waits until Blender has stopped using the machine. Our simulation will step in fixed ticks that have nothing to do with how fast the machine is. A check then gives the same answer on a loaded laptop, and a headless runner can go faster than real time.

A few habits keep the promise. Time inside the simulation is the tick count, and nothing reads the wall clock. Randomness comes from `sim.random()` and nowhere else. Systems run in the order they were added. Anything that walks a collection walks it in ID order, since a hash table can hand things back in a different order on two runs.

## Saying what happened

A system that does something a test or an agent might care about emits an event with the tick it happened on. On Zombies2 a script had to work out for itself when a zombie's blow landed, by copying the zombie's timing, since the game didn't say. We'd like nobody to have to do that here.

## Edits while the game runs

Changing a value in a running game is one of the things the engine is for, and it has to stay compatible with replays. So a live edit lands on a tick boundary, and the replay records it with the tick it arrived on.

## How this will probably fail first

Something will read the clock or iterate in memory order without anybody noticing, and the first sign will be a replay that differs once in fifty runs. A replay test wants running many times in a row before anybody believes it. Floating-point results can also differ between machines, which is why the design promises the same hash only on the same build.

## Lessons

A paced run starts ticking before its link is listening. Windows can be slow to start the link's thread, and on a loaded laptop we've seen that take up to 2.6 seconds. Two tests failed by chance over it. A test of a linked run now looks at whether its change was heard, tries a longer run when it wasn't, and never counts on it having arrived.

A test that opens a window shares the screen with the real mouse. On GitHub the mouse sat where our window opened, and Windows reported a pointer that no test had sent. Three tests took it for their own. A window test looks for the input it posted, and never takes the first one that comes.

A slow PowerShell looks like a hang. The window tests are driven by small scripts, and one run took 153 seconds while another worktree was building, against about 40 after it. Look at what else the laptop is doing before you hunt for a lock.

A recording of a linked run plays back only over the files as they stood at its `seq`. The hub writes each edit to disk before the runner hears of it, so after one edit the level has moved on and the replay is refused as `stale`. A test uses the scripted hub, which writes no files, or puts the files back first.

Two test runs on one laptop share its desktop, and only one title bar can be held on it. A hold that started in a second run ended the first one 9 times in 10. A case that holds one calls `turn` first and waits for the others. A folder whose branch is from before 26 December 2026 has no turns, and can still end somebody's hold.

A posted shift isn't a held one. Windows goes on saying the key is up, and SDL believes Windows at the end of each round of messages. `post` in the window tests tells Windows shift is down for as long as it takes.

A file a test has open can be held open by a program the test starts. The new program is handed the test's file handles, and keeps them for as long as it runs. A runner was refused its own swap about one run in fifty over this, and the runner got the blame first. Open a file with `N` in its mode, as in `rbN`, when the test starts programs while it's open.

A runner among the makers in the hub's `status` hasn't always read the scene. It asks for `status` first, and that alone puts it on the list, so an edit sent then can land in the scene it reads and never be echoed. A test waits until the runner has been given the scene, as `Serving::await` does, or for the echo of an edit.
