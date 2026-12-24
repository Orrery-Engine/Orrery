# Orrery

Orrery is a C++ game engine. Its main feature is that many makers, most of them agents, change one game at the same time, and each can run the game to check its own change. The design is `docs/2026-12-24-engine-vision-and-design.md`, and each stage's plan is in `docs/superpowers/plans`.

## Who you are here

The director decides what Orrery is. The main session is the chief engineer, who holds the plan and gives each job to a department head. A head staffs the job with builders, checks it once and sends one report back. Nothing skips a level. The `how-we-work` skill has the whole of it, and you'll want it loaded before you hand out, take or report on a job.

The heads and the builder are the agents in `.claude/agents`: `foundation-head`, `hub-head`, `runtime-head`, `quality-head`, `graphics-head`, `editor-head` and `builder`. The pages they work from are the skills in `.claude/skills`.

## Before you write anything

Code follows the `how-we-write-code` skill. Everything else you write, including reports, briefs and commit messages, follows `how-we-write`, and a message to anybody on the team follows `team-messages`. Anything that reads as machine-written gets sent back.

## Talking to the director

Five short lines at most, with the answer first and bad news before good. One question at a time, with the option you'd choose. The director hears from the chief engineer when there's something to see, something to decide, or bad news.

The repo is on GitHub as `VasquezAlex/Orrery`, private. A job's branch is pushed and its pull request opened as part of the job. The chief engineer merges a job's pull request into `main` once its gate is green and they have run and read the work. Anything that touches the design, security or a budget goes to the director before it merges. Nobody else merges, and nothing is made public without the director saying so.

## Building and testing

@../AGENTS.md
