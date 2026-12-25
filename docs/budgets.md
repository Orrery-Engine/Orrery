# Budgets, as measured

Two budgets are met and two are missed: a command's round trip and the rebuild after a one-file change.

Measured on an Intel Core Ultra 9 185H (16 cores), 31.5 GB of memory and an NVMe disk (WD SN740), on mains power with the Balanced power plan. The laptop was not idle.

| Benchmark | Budget | Measured | Met | Date | Commit | What else was running |
| --- | --- | --- | --- | --- | --- | --- |
| `hubMemory` | 200 MB | 20.6 MB | yes | 26 December 2026 | `dd2e21a` | other people's graphics and runtime tests, and another job's program on most of a core |
| `roundTrip` | 1 ms median | 8.6 ms | no | 26 December 2026 | `dd2e21a` | another job's program on up to one core, and another program using the network |
| `roundTrip` | 16.6 ms at the 99th percentile | 33.2 ms | no | 26 December 2026 | `dd2e21a` | the same |
| `runnerStart` | 300 ms median | 145 ms | yes | 26 December 2026 | `dd2e21a` | another job's program on up to one core, the program using the network, and an editor somebody had open |
| `rebuild` | 5 s median | 8.6 s | no | 26 December 2026 | `dd2e21a` | the same, with no other build able to start |

The commit is the one on `main` whose engine was measured. The benchmarks were written on top of it.

These figures have no budget:

| Figure | Measured |
| --- | --- |
| Round trip with eight senders at once, median | 54.8 ms |
| Round trip with eight senders at once, 99th percentile | 96.8 ms |
| Runner start on 10,000 objects, median | 1,041 ms |
| Live edit, from the command to the tick, median | 19 to 22 ms |
| Live edit, from the command to the tick, 99th percentile | 39 to 42 ms |

The two live edit figures are the range of three runs of `liveEdit` on 26 December 2026, with the engine of `76d6cb5`. A fourth run later that morning gave 24 ms and 44 ms. The design allows 100 ms for a change to show in a running game. That is judged when there's a window, in job 28 of the stage 1 plan, and these stop at the tick. Seen between the runs were other jobs' builds and tests, an editor somebody had open, a browser, a code editor and a program using the network.

The same morning gave other readings, some of them while the laptop was busier: 20.6 to 21.0 MB of memory, 7.4 to 12.8 ms for the median round trip and 33 to 38 ms for its 99th percentile, 141 to 220 ms for the runner and 7.4 to 10.9 s for the rebuild. None of them changes a yes or a no.

## How each is measured

`hubMemory` starts a new hub on a scene of 10,000 objects, each with a transform and a light, and asks it how much memory it holds (its working set). 1 MB here is 1,048,576 bytes, as Task Manager counts it.

`roundTrip` sends 10,000 changes to that kind of scene, one after another, each to a value the object didn't have, so that every one writes a file. The time is from sending to the answer. Each command opens its own connection, as the command line tool does. The 99th percentile is the smallest time that 99 in 100 are at or under. The eight senders then send 500 each, all starting together.

`runnerStart` starts the headless runner for one tick and times it from just before it's started to its first line of output. It's the median of 20 starts, on 1,000 objects and then on 10,000.

`rebuild` adds a space to one file of the world code, builds, and puts the file back afterwards. It's the median of five builds. Each one compiled that file, rebuilt the world library and linked 11 programs again, seven of them test programs.

`liveEdit` copies `samples/minimal`, starts a hub on the copy and a headless runner that follows it at real speed, and sets the Lamp's lumens 100 times. Each time is from sending the change to reading the runner's line that says a tick has applied it, so it includes the wait for the next tick. The sends are 50 ms and a hundredth of a tick apart, which spreads them across a whole tick. With 50 ms, three ticks exactly, they would all land at the same point in one.

To take them all again, run this from the repository's root. It took about seven minutes, and nobody else on the machine can compile meanwhile.

```powershell
tools/dev.ps1 bench all
```
