---
name: studio
description: The Studio department, which looks after the app behind the studio's dashboard, in the Orrery-Studio repo. Read it before changing anything in that repo outside the page folder, or when you need to know what may be sent to the dashboard and how its secrets are kept.
---

# Studio

The studio's dashboard is one page that shows every job: who has it, what it's on, how long it has taken against its estimate, and which ones are late. Studio builds the app behind that page, a C# web app on the director's laptop that keeps the jobs in a Neon database.

The department opened on 25 December 2026 for the dashboard's first version, which is six jobs. Jobs 2 to 5 are ours: the app and its rules, saving to Neon, reading GitHub, and the half-hourly check. Jobs 1 and 6, the board itself, are Editor's. The message that hands you a job links its brief. None of the app is built yet, and this page says how it's meant to work.

## Another repo

Our code is in a private repo of its own, `VasquezAlex/Orrery-Studio`, cloned at `C:\Orrery-Studio`. We own no folder in Orrery. This page is here because sessions start their agents from here.

That has a catch. An agent started here has Orrery's `AGENTS.md` loaded, with its C++ rules and `tools/dev.ps1`, and none of that builds our app. The dashboard's repo gets an `AGENTS.md` of its own, with how to build, test and run, the C# names we use, and the rules about the secret in full. It's the first thing job 2 commits. A builder doesn't load the page you're reading, so link that file in every set of notes, or this page until that file exists.

For us, the chief engineer is the session that runs the dashboard. It hands out our jobs and merges them. The repo has no issues, so a branch takes the name its brief gives and a pull request has no `Part of` line. Worktrees go in `C:\Orrery-Studio\.worktrees`, and commits follow Orrery's rules.

## What's ours

| Where, in Orrery-Studio | What's in it | Whose |
| --- | --- | --- |
| `app` | the web edge, the rules about jobs and time, the token, the database, reading GitHub | Studio |
| `page` | the screen, in Vue | Editor |
| `app/wwwroot` | what Vite builds from `page`. Nobody edits it | built |
| `tests` | a file for each rule file, and one each for the web edge, the database, GitHub and the scripts | Studio |
| `tools` | the command an agent runs, the half-hourly check, taking the connection string, starting and stopping the app | Studio |
| `.github/workflows` | CI | Studio |

Job 6 changes `tools/run.ps1` and `AGENTS.md`, which are ours. Its brief names them, and Editor's people follow the rules below while they're in there.

The page draws what `GET /api/board` answers. Don't change that answer without asking the chief engineer. Editor's page would break and none of our tests would fail.

## The database's secret

The connection string is the address of the database with its password inside. Whoever has it can read, change or delete every record from any machine, and the rule that the app answers only this laptop doesn't stop them.

It never appears in the repo, a log, an error, a test's output, a command line or a message. All of those get kept or copied, or can be read by another program. When the database fails, in the app or in a test, give the kind of error and leave the exception out. We don't choose what a library puts in it.

No agent opens the file it's in, which is `connection` in `%USERPROFILE%\.orrery-studio`. What an agent reads stays in its transcript. Windows won't stop you, and a search across that folder, or across the whole of the director's home folder, opens the file too. The app and its database tests read it for themselves. The built app is in a folder of its own, `%USERPROFILE%\.orrery-studio-app`, and you can look there when it won't start.

Studio's agents use none of Neon's tools and don't open Neon's site. Several of the tools answer with the password, and others can delete the records without it, in this project and in the director's others. The chief engineer creates the project. If you need to know what's in a table, ask them.

The director copies the string from Neon's site and pastes it into the hidden prompt of `tools/connect.ps1`. Don't offer to take it in the chat, which is a transcript too. The script tries the string, handing it on through standard input. It writes the file only once it has connected, and then clears the clipboard, which agents can read. Test it with a made-up string and a scratch folder, or you could write over the real one.

You'll want to bend this when a connection fails and one look would settle it. Have the script say more about the failure without printing any part of the string, or ask the chief engineer to have the director paste it again.

If any part of the password is seen, treat it as known to everybody. Stop, commit and push nothing, and end your turn by telling the person above you, without repeating it. The chief engineer stops the app and takes it to the director, who resets the password on Neon's site and pastes the new string. Then the app is started again. If the director is asleep, it waits for them. Nobody else resets the password, because the tool that does it answers with the new one.

## Tests and the real records

A test that starts the app gives it a folder of its own, with its own token and no `connection` file. The web tests start the whole app, and once job 3 is in, an app that finds the real file opens the real database. Fifty made-up jobs would be saved among the true ones. CI would never show it, as GitHub's machines have no such file.

Only `tests/store.cs` reads the real file. It changes the database's name in the string to `tests`, a second database in the same project, and the same password opens both. When you read a change there, check that nothing can reach the real one, which is `studio`.

## Who can reach the app

The app listens on this laptop's own addresses, `127.0.0.1` and `::1`, and nowhere else. It has no sign-in, and that's only safe while no other machine can reach it. It refuses a request made under any host name but `localhost` or `127.0.0.1`. Without that, a web page from elsewhere could point a name of its own at this laptop and read the board through the director's browser.

Anything that changes something needs the token. It keeps out a web page open in the browser and anybody on another Windows account. It doesn't keep out a program the director's own account runs, which can read the token's file. Reading the board needs no token.

The scripts read `token`, beside `connection`, and never print it. Agents don't open it either. To try a request by hand, start the app on a scratch folder, where the token is a throwaway.

Anything in this part, or in the part on the secret, goes to the director before it merges. That includes jobs 2, 3 and 5, which build it.

## What may leave the laptop

We store a branch's name, a title, a department, one line on what a job is doing, one line on the last change to its plan, and times. All of it sits on another company's servers.

No brief, report, commit message or agent's message is ever sent to the app, even if the app would throw it away. Those hold the whole design of Orrery. No check can tell what the two lines give away, so that's left to whoever writes them. "Second round with the builder" and "Split into three pieces" are the kind of thing they're for. How a feature works stays out, and so does the plan itself.

## Letting the database sleep

Neon charges for the time the database is awake, and it goes to sleep after five quiet minutes. The app therefore answers from memory and saves once a minute at most, and only what changed. A query a minute "to keep it warm" would bill us all month, and so would a page that read Neon each time it refreshed.

After a day of real use the chief engineer reads how long the database was awake. About one compute hour is what we expect. Over three, find out why before anything else gets built.

## The scripts agents run

Nobody building a job is asked to log anything. The app hears from the half-hourly check, from GitHub, and from one line when a job is handed out. Whoever changes a job's plan sends one more, saying what changed.

When the app isn't running, the scripts say so in one line and exit with 0. Any other code would look like a failure to an agent in the middle of its own job. When the app refuses a line, the script prints why and exits with 1.

## Code and libraries

`how-we-write-code` holds here, with C#'s own names for types and public members, which are in PascalCase. There are still no underscores, not even in front of a private field.

Studio may download three libraries and what they need themselves: Npgsql, which talks to Neon, and MSTest and Microsoft.AspNetCore.Mvc.Testing for the tests. The project files pin exact versions. The page's own libraries are Editor's. Every library is somebody else's code running beside the secret, so a fourth goes to the director through the chief engineer, however small.

## How our work is checked

Tests are named for what happens, such as "a night with the laptop off adds nothing to a job's time". CI runs them on GitHub's machines, where the database tests are skipped with a line saying so. A green check there says nothing about saving. Run them on the laptop before a job that touches the database goes up, and say in the report how many ran and how many were skipped.

Anything a person sees goes to Editor's tester and both reviewers, by way of the chief engineer and Editor's head.

Our jobs run one at a time, with one builder. Jobs 3, 4 and 5 all change `Program.cs`, and the laptop is full of the engine's builds.

## Lessons

There are none yet, as the department hasn't done a job. Our jobs have no branch in Orrery, so a head puts the lesson in the report, with what happened and what we do now, and the chief engineer sees that it gets onto this page.
