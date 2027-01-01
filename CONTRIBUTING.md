# Working on Orrery

Orrery is a C++ game engine. This page is how a job gets from an issue to a merged pull request. [how-we-work](.claude/skills/how-we-work/SKILL.md) says who does what, and [AGENTS.md](AGENTS.md) says how to build and test.

## Start with an issue

A job from a stage's plan is a line on that stage's issue, and the line is there before any code. A new issue needs a reason: work of more than a day that no open issue covers, a bug, or a change to the [design](docs/2026-12-24-engine-vision-and-design.md). Look for an issue that already covers the work first, and add a line to it. Something as small as a typo goes without one, as long as its pull request says why. There are forms for a bug, a change to the design, and a job big enough to stand alone. The director decides design changes, so nothing gets built for one until there's an answer on its issue.

`gh issue create` doesn't show the forms. If you open one that way, write the same headings and add the labels yourself. Start the body with a two-column table saying its part, its department and its kind, which is a bug, a change or a job.

## Branch and worktree

Cut the branch from `origin/main` and name it for the issue's number and what's in it, like `12-edits-from-outside`. It gets a worktree of its own, so that nobody else's half-finished work is in your folder.

```powershell
git fetch origin
git worktree add .worktrees/12-edits-from-outside -b 12-edits-from-outside origin/main
cd .worktrees/12-edits-from-outside
```

## Commits

Keep them small, and add files by path with `git add <paths>`.

The subject is an instruction in sentence case, such as "Refuse to put an object under its own child", in 72 characters or fewer, with no full stop and no `fix:` in front. Leave out any line naming an AI tool as co-author. [how-we-write](.claude/skills/how-we-write/SKILL.md) has more on what a message says, and [how-we-write-code](.claude/skills/how-we-write-code/SKILL.md) covers the code.

A hook in `.githooks` checks the message as you commit. Turn it on once after cloning:

```powershell
git config core.hooksPath .githooks
```

Every worktree of a clone shares that setting.

## Pull request

The department head pushes the branch and opens the pull request as a draft.

```powershell
git push -u origin HEAD
gh pr create --draft --base main --title "Hub: Pick up edits made outside the hub" --body-file <file>
```

A draft gets `rules` and `lint`. When the job is done and its own tests pass on your machine, run by name as in `tools/dev.ps1 test world`, leave it a draft and begin the Checked row of its box with "Finished, waiting to be joined". The chief engineer joins finished jobs so that they're built together once. Mark it ready only when the chief engineer asks, which starts a build for it alone.

```powershell
gh pr ready
```

The build waits because Windows minutes are paid for, and they count double while the repo is private. Every push to a ready pull request builds again.

Write the body in the file under the headings from the [template](.github/PULL_REQUEST_TEMPLATE.md), with its box filled in at the top. It needs one of these at the start of a line: `Closes #12`, `Part of #12`, or `No issue:` and the reason. A job from a stage's plan says `Part of`, even when the job is finished, because its issue is the whole stage's and `Closes` would close it. `Closes` is for an issue the pull request finishes, such as a bug.

Your branch has to be up to date with `main` before it merges, because merging runs nothing again. To catch up, merge `main` into it. Never rebase or force-push a branch that has a pull request open.

## What has to pass

A merge needs the check called `gate`. It passes when `rules` and `lint` have passed, and `build` has either passed or had nothing to do. On a draft that needs a build, `gate` fails and says the build hasn't run.

`rules` runs on Linux, and part of it reads the code. Each folder in `engine` may include only the folders on its line in `.github/scripts/rules.ps1`. Nothing in `engine` includes from `editor`, and the files straight in `editor` include nothing from `render`, `window` or `editor/ui`. Windows' headers appear only in `engine/core/windows.cpp`, `engine/render/direct3d.cpp` and `editor/ui/directwrite.cpp`, NVRHI's only under `engine/render` and `editor/ui`, and SDL's only in `engine/window/window.cpp`. An outside header the script doesn't know is taken for one of Windows', so the first use of a new library's header adds it to the list there. Outside `engine`, a header of ours is included as `hub/hub.h` and never by its path, and two test files can't each define a type of the same name unless it's in an unnamed namespace. Every library in a CMake file is pinned: to a commit with its tag beside it, or for a download to its SHA256 with the release beside it. NVRHI has no tags, so its commit is enough. `FetchContent_Declare` is the only way in, and a submodule or any other command that fetches is refused.

It also checks that the commit messages follow the rule above and that the pull request has its issue line. If the issue line is all that's missing, fix the description and re-run the failed job. If CI refuses a commit on an open pull request, make the branch again with that message fixed and open a new one.

`lint` runs Super-Linter on the files the pull request changes.

`build` runs on Windows from a clean build. It runs the tests that the changed files can reach, and every test when it can't tell what a file reaches. `gate` and the job summary say what was covered and what was skipped. It starts after `rules` passes, and it's skipped on a draft and when a pull request only changes documents, pages or prototypes.

`tools/dev.ps1 test rules` tests the checks themselves, for when you change anything in `.github/scripts`. [docs/ci.md](docs/ci.md) says how the workflows are laid out and how to add to them.

## Merge

The chief engineer merges it with a merge commit once `gate` is green and they've read and run the work. A change that only adds tests, or only makes something safer, doesn't wait for anybody else, and the director is told the same day. Anything that touches the design or a budget, changes what the director pays, or loosens security goes to the director before it merges. Nobody else merges.

`main` only takes a branch that's level with it, so each merge sends every other finished pull request round its checks again. When two or more are finished, the chief engineer joins them and GitHub tests them together once.

```powershell
tools/join.ps1 108 111
```

It takes them in the order given, brings each into a new branch by a merge commit and opens one pull request for them all. That starts a full check. Before it does anything it looks at each one's `rules`, `lint` and tests, and it takes a draft only when the Checked row of its box begins with "Finished, waiting to be joined". If one is turned away or clashes, it says which and why, and nothing is pushed. It can't tell whether anybody has read the work, or whether the director has to say yes first.

It prints each one's last commit and whether its own tests last ran before `main` moved. After those come the check that each one landed and the lines to paste on the issues. It merges nothing itself. When the joined run is red, close that pull request and join again without the one at fault.
