# Budgets, as measured

Five budgets are met and two are missed: a command's round trip and the rebuild after a one-file change.

Measured on 26 December 2026 between 17:00 and 17:10, at commit `4d41aee`, on an Intel Core Ultra 9 185H (16 cores), an NVIDIA GeForce RTX 4070 Laptop GPU, 31.5 GB of memory and an NVMe disk (WD SN740), on mains power with the Balanced power plan. The team's other builds and tests were held. The laptop was in ordinary use, and Windows showed its processor 28 to 45% busy with none of our programs running.

| Benchmark | Budget | Measured | Met |
| --- | --- | --- | --- |
| `hubMemory` | 200 MB | 21.5 MB | yes |
| `roundTrip` | 1 ms median | 5.5 ms | no |
| `roundTrip` | 16.6 ms at the 99th percentile | 30.9 ms | no |
| `runnerStart` | 300 ms median | 146 ms | yes |
| `rebuild` | 5 s median | 12.9 s | no |
| `firstCapture` | 1,500 ms median | 785 to 1,037 ms | yes |
| `laterCapture` | 50 ms median | 16 ms | yes |
| `shaderReload` | 1,000 ms median | 118 ms | yes |

`firstCapture` was taken three times, giving 1,037, 854 and 785 ms. It fits with nobody else building or testing. That afternoon, beside other people's work, five runs in a row missed, at 1,530 to 1,623 ms. The captures are of a room with no light in it, so these are the least a capture will take.

These figures have no budget:

| Figure | Measured |
| --- | --- |
| Round trip with eight senders at once, median | 38.0 ms |
| Round trip with eight senders at once, 99th percentile | 69.7 ms |
| Runner start on 10,000 objects, median | 1,157 ms |
| Live edit, from the command to the tick, median | 19.9 ms |
| Live edit, from the command to the tick, 99th percentile | 39.5 ms |
| First capture with an empty cache, three runs | 1,341 to 2,382 ms |
| Later capture, until its PNG is whole on disk, median | 68 ms |
| Later capture, the PNG alone, median | 53 ms |
| Later capture with two runners at once, median | 26 ms |
| Shader reload, from saving the file to reading the runner's line, median | 202 ms |

The design allows 100 ms for a change to show in a running game. That's judged when there's a window, in job 28 of the stage 1 plan, and the live edit stops at the tick.

The rebuild took 8.6 s that morning, when it linked 11 programs. It links 12 now.

A busy laptop gives slower figures. A first try a few minutes earlier, with a test program beside at least part of it, gave a round trip of 10.8 ms at the median and 38.4 at the 99th percentile, and a runner start of 226 ms. No yes or no changed.

## How each is measured

`hubMemory` starts a new hub on a scene of 10,000 objects, each with a transform and a light, and asks it how much memory it holds (its working set). 1 MB here is 1,048,576 bytes, as Task Manager counts it.

`roundTrip` sends 10,000 changes to that kind of scene, one after another, each to a value the object didn't have, so that every one writes a file. The time is from sending to the answer. Each command opens its own connection, as the command line tool does. The 99th percentile is the smallest time that 99 in 100 are at or under. The eight senders then send 500 each, all starting together.

`runnerStart` starts the headless runner for one tick and times it from just before it's started to its first line of output. It's the median of 20 starts, on 1,000 objects and then on 10,000.

`rebuild` adds a space to one file of the world code, builds, and puts the file back afterwards. It's the median of five builds. Each one compiled that file, rebuilt the world library and linked 12 programs again, eight of them test programs.

`liveEdit` copies `samples/minimal`, starts a hub on the copy and a headless runner that follows it at real speed, and sets the Lamp's lumens 100 times. Each time is from sending the change to reading the runner's line that says a tick has applied it, so it includes the wait for the next tick. The sends are 50 ms and a hundredth of a tick apart, which spreads them across a whole tick. With 50 ms, three ticks exactly, they would all land at the same point in one.

`firstCapture` starts the headless runner on `samples/room` for one capture at 1920 by 1080, and times it from just before it's started to the PNG being whole on disk. It's the median of 10, with the shaders and models already in the cache. The run that fills the cache is reported beside it. It starts with ours empty, and any cache the graphics driver keeps is left alone.

`laterCapture` takes 20 captures of that size in one run, and is the median of the last 19. It times each from the tick ending to the pixels being in the runner's memory. The design has captures move through shared memory, which isn't built yet, so the PNG is timed apart. Two runners then take 100 each at once, and a capture counts only if all of it fell while the other runner was capturing.

`shaderReload` runs the room at real speed on a copy of the shaders, and saves a change to one of them ten times. The runner looks for changes four times a second. The time is from the runner asking for the reload to the first frame drawn with the new shader being read back.

To take them all again, run this from the repository's root. It takes about ten minutes, and nobody else on the machine can compile meanwhile.

```powershell
tools/dev.ps1 bench all
```
