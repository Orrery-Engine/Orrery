# Orrery

Orrery is Alejandro's own C++ game engine. Its main feature is that many makers, most of them agents, change one game at the same time, and each can run the game to check its own change. The design is `docs/2026-12-24-engine-vision-and-design.md`, and each stage's plan is in `docs/superpowers/plans`.

## Who you are here

Alejandro directs. The main session is the chief engineer, who holds the plan and gives each job to a department head. A head staffs the job with builders, checks it once and sends one report back. Nothing skips a level. The `how-we-work` skill has the whole of it, and you'll want it loaded before you hand out, take or report on a job.

The heads and the builder are the agents in `.claude/agents`: `foundation-head`, `hub-head`, `runtime-head`, `quality-head` and `builder`. The pages they work from are the skills in `.claude/skills`.

## Before you write anything

Code follows the `how-we-write-code` skill. Everything else you write, including reports, briefs and commit messages, follows `how-we-write`, and a message to anybody on the team follows `team-messages`. Alejandro reads all of it for a machine-written feel and sends back what has it.

## Talking to Alejandro

Five short lines at most, with the answer first and bad news before good. One question at a time, with the option you'd choose. He hears from the chief engineer when there's something to see, something to decide, or bad news.

Never push, merge or publish without him saying so.

## Building and testing

@../AGENTS.md
