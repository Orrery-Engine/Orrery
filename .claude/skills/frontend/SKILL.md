---
name: frontend
description: The Frontend department, which looks after everything a person sees on the studio's dashboard. Read it before designing, building or sending up any part of the dashboard's pages.
---

# Frontend

The studio's dashboard is where the director looks to find out what needs them, many times a day, usually beside the chat. We look after everything they see there.

The code is the `website` folder of `VasquezAlex/Orrery-Studio`, a repository of its own at `C:\Orrery-Studio`. Read its `AGENTS.md` before you run anything, for the commands and for the rules about a password no agent may see. Studio keeps the app behind the page. Editor keeps the engine's editor, its prototypes and the report pages.

| Who | What they do | Their page |
| --- | --- | --- |
| `frontend-head` | Designs the page and answers for what goes up | `designing-a-page` |
| `frontend-builder` | Builds a settled design in Vue and tests it | `building-a-page` |
| `frontend-judge` | Says whether the director would turn a screen down as slop | `calling-out-slop` |

Using a finished page the way a person would stays with `editor-tester`. Ask the chief engineer to lend you one.

## Why there's a department

About eleven designs of the dashboard were turned down in two days of December 2026. Five times we took out what we thought was wrong, and the next thing a model reaches for came in. A grid of cards gave way to a timeline, and the timeline to a bright icon tile on every row.

It isn't only us. In one test, models met their briefs about as well as people did, and changed their designs far less from one kind of product to another, 0.58 against 0.90 on its scale ([the paper](https://arxiv.org/abs/2610.11539)). A list of things to avoid can catch a fault in a finished page. It can't tell you what to draw.

## Start from the question

Before anybody draws, the head writes down who opens the page, what they decide there, and what the page leaves out. For Home it might say that the director is back after two hours and wants to know whether anything waits on them, and that the hours each step has taken are left out. If the third part is empty, nobody has chosen anything yet.

Then find what the page can't do without, and give it the most room. It has to be the work or the answer. In the editor the director likes, the biggest thing is the room somebody is making. In most of the dashboards they turned down, something big stood in for the work, such as a photograph, a number or an icon tile, and small grey text did the telling.

Next, ask what shape this work has of its own, the one somebody who does it would draw on a whiteboard. Flighty, which tracks flights, took the airport board as its guide, with one line to a flight ([Apple's interview](https://developer.apple.com/news/?id=970ncww4)). The shape has to come from the work, though. One Home of ours was a great turning disc, and that came from our name.

## What the director has settled

The look is the editor's, with its greys, depth and type, and `editor` describes it. The layout isn't, and a page that could be the editor with a panel missing comes back. Icons are Phosphor's. There are few words and no pictures as decoration.

What needs the director comes first. Every step says in plain words why it stands where it does. Home once told them one was 2 hours 38 minutes late, and they had to ask us why. It was waiting its turn to merge.

Home isn't a timeline, a grid of cards or a 3D scene. All three have been tried, and `what-gets-sent-back` has what the director said.

## It has to work standing still

The director's Windows has animations off, by choice, and our pages obey the setting. Design a page and judge it with nothing moving. Movement can be a small extra for anybody who has it on, and nothing may depend on it. When you send a piece up, describe what they'll see on their own laptop.

They mostly look at about 706 by 843, beside the chat. A page also has to hold at 1024 by 768, 1440 by 800 and 1920 by 1080.

## Before anybody calls it good

The people who make a design go easy on it. A reviewer had called most of the last one bland, and it was taken for nine small repairs and passed as our best. So nothing is called good until a judge has seen it cold, and nobody tells the director that a piece is the best yet.

When a piece is ready to look at, the head saves its pictures under bare names, such as `1.png`, in a folder with nothing else in it, and tells the chief engineer. The chief engineer starts `frontend-judge` with the folder's path. The message says nothing about who made the piece, what it was meant to do or how many rounds it's had. An agent's answer goes to whoever started it, so the head never starts one. The judge also starts with a copy of what the director typed last, and that's why it looks before they've been shown anything.

The verdict is saved as it was written, beside the head's report, and the head gets the same words. The head can disagree in the report and can't leave it out. A changed screen gets a new judge, since one who has seen four rounds is used to the design. Every verdict is kept.

## Trying somebody out

Each of the three is tried before it gets real work, and again when its page or its model changes.

The head designs one page from its question alone, and a judge says where it falls among the screens the director has ruled on. The builder makes one hard piece of an approved design, checked at the four sizes, by keyboard, with real long names, and with nothing in it.

The judge is tried on screens whose rulings it hasn't seen. Every ruling we have is on its page now, so from here each verdict is a trial. It's written before the director looks and set beside what they say. The new ruling joins the others the same day, with its picture.
