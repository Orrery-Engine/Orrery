# The hub can write Git's history, with five changes to the plan

Stage 2 can build on the idea as the design has it: one hub commits for everybody, and each commit carries its maker's name. `git blame` named the right maker for every line in all four runs. What has to change is how the hub cuts and makes its commits, and what it does to look after the store.

1. A commit is cut every few seconds for each maker. Cutting one each time the makers take turns made about seven times as many.
2. When two makers drag one object at once, the hub needs a better answer than ours. Two seconds of that made up to 116 commits.
3. Starting five Git programs for each commit is too slow on this laptop. One Git program kept running did the same work several times faster in a quick look.
4. Snapshots reach `main` by merge commit. After a squash, the next one conflicted.
5. The hub runs Git's upkeep and clears locks left by a crash, since nothing else will.

Two things need a decision. A level can't comfortably stay one folder, and a rule that lets only the hub push needs the hub to have a login of its own. Both are below.

This was tested on 25 December 2026, on the laptop, against a private scratch repository with invented objects and makers. Other builds were running, so take the counts as solid and the times as rough. The scripts are in `prototypes/git-history`.

## Cutting commits

Two programs played two makers dragging and typing for ten minutes. Each was changing something for about 3.5 minutes, and both were at once for 74 seconds. A third program stood in for the hub. It put their 9,379 changes in one order, wrote the files, and committed from the bytes it was handed without ever reading the folder. A line scribbled into the folder halfway through reached no commit.

The second run of the first rule was stopped from outside with 195 commits still waiting. Its blame was checked over the 2,356 it had made, against the part of the log they cover. The stop caught a commit partway, and the history was whole.

The pace of the makers is our invention, and the number of commits under the first rule hangs on it. More time spent changing things together means more commits.

| Ten minutes | A commit whenever the makers take turns, or after a pause of a second | A commit for each maker every five seconds |
| --- | --- | --- |
| Commits, first run | 2,623 | 396 |
| Commits, second run | 2,551 | 368 |
| An hour, by arithmetic from the first run | 15,732 | 2,370 |
| Loose objects at the end, first run | 10,691 | 1,878 |
| Loose objects an hour, by arithmetic | 62,928 | 10,050 |
| Blame, lines wrong | 0 in both runs | 0 in both runs |
| Longest a commit waited, first and second run | 20.5 minutes, 19.8 minutes and still going | 60 seconds, 138 seconds |

The length of the pause makes almost no difference to the first rule: anything from half a second to five gave between 2,589 and 2,623 commits from the same changes. The other maker's change is what cuts. For the second rule, ten seconds in place of five gave 318 and one second gave 710.

Blame was checked on 3,400 lines a run, against an answer worked out from the hub's log. Most of those lines nobody had touched. 188 had been changed by a maker, in 124 files, and 32 files ended up with lines from both, which are the ones that test the idea. Giving one commit to the wrong maker on purpose was noticed.

### Two makers on one object

A commit holds whole files. If both makers change one file within the same five seconds, the later copy holds both people's lines, and committing the two in either order goes wrong. We tried it on the same changes: 8 of the 188 lines went to the wrong maker, and 3 files ended without their last change. The second one is worse, as the history no longer holds the level.

So our stand-in closed one maker's commit as soon as the other touched the same file. That keeps blame right and costs a commit for each turn they take. Early in the script both makers drag the same object's rotation for two seconds. That alone made 116 commits in the first run and 88 in the second, and it's what the 60 and 138 second waits were.

I'd have the hub make the bytes itself. It knows who set each property, so at the end of the five seconds it could write one copy with the first maker's properties and commit it, then add the second's. That would be two commits however long they dragged. When both set the same property only the last value would be kept, with its maker's name, as the level itself does. We haven't tried this, and it's the first thing I'd test in stage 2.

There's a second catch we reasoned out and didn't test. Two makers' commits close at different moments, so a commit in the middle can hold a state the level was never in, such as an object whose parent is still waiting in the other maker's commit. A snapshot for review has to close everybody's commit first.

### Making them fast enough

A commit here is five or six runs of Git, and took 0.5 to 0.8 seconds at the median. The first rule asked for up to sixty a second and ended its first run 20 minutes behind. The second rule kept pace apart from the shared drags. The makers weren't held up by the queue, but until it drains a crash loses history (the files are already on disk).

As a quick look outside the three tests, I put the same commits through one Git program left running, `git fast-import`, saving after each commit. The median was 0.11 seconds under both rules, on the same busy laptop, and blame and the store's check came out right again. The script for that isn't kept in the prototype, it wasn't run live beside two makers, and killing it partway wasn't tried. It points the way and doesn't settle it.

### Upkeep

None of the Git commands the hub uses ever starts Git's own cleaning, even past the 6,700 loose objects where Git normally would. At the second rule's pace that mark comes after about 40 minutes of steady editing.

`git gc` took 7 seconds on the five-second run and shrank it from 2,117 KB to 231. On the other it took 31 seconds, and blame on one file went from 5.5 seconds to 0.26. Commits made while it ran all worked, and the store checked clean. The hub could run it about every 5,000 loose objects and when it closes. That schedule is a suggestion we haven't run.

We killed a commit after each of its steps, and then 60 times at random moments. `git fsck` found nothing wrong after any of them and the branch always pointed at a whole commit. In 9 of the 60 a lock file stayed behind and blocked the next commit until it was deleted. The hub has to clear those when it starts, which is safe only while it's the one writer. We didn't test a power cut.

GitHub took every push of the live branches, 323 of them over the four runs, at one every ten seconds. None was refused.

## Folder size

GitHub took a folder of 2,900 files, then 3,100, then 10,000, with no refusal and no warning. The 3,000 on its limits page is a recommendation.

The website is the tighter limit. It lists 1,000 files at all three sizes, and says so: "Sorry, we had to truncate this directory to 1,000 files." The files it leaves out still open from their own address. GitHub's simplest call for listing a folder stops at 1,000 as well and doesn't say it has. Its tree call gave all 10,000.

The cost we hadn't expected is in the commits. Changing one object makes Git write the whole folder's list again.

| Files in the folder | Added by a commit of one file | An hour at 2,370 commits, by arithmetic |
| --- | --- | --- |
| 200 | 5 KB | 12 MB |
| 2,900 | 72 KB | 170 MB |
| 10,000 | 247 KB | 590 MB |

Cleaning takes back nearly all of that, so the price is disk space and upkeep during a session.

I'd split a level's objects into subfolders by the first letter or two of their ID before projects have many files on disk. A level of 10,000 would then be folders of a few hundred, the site would show them all, and a commit would stay small. It changes the design's file layout, so it's the director's to decide.

## Two snapshots in a row

Each pair of branches had two snapshots of five changes. The second one changed a line the first had also changed. We made the squash and the merge ourselves, in the shape GitHub's buttons make, because the button would have put a real name in the scratch repository. The buttons themselves weren't pressed.

| The second pull request | After a squash | After a merge commit |
| --- | --- | --- |
| Commits it lists | 10, five of them already in `main` | 5 |
| Files it lists | 8, of which 5 had changed | 5 |
| Can it be merged | No, it conflicts | Yes |

After the squash a reviewer is shown the first snapshot's changes again, and the line changed twice is a conflict. That's with the live branch never taking `main` back in, as the design describes it. A squash also puts one name on everything: blame on `main` gave the hub for a line Bram had changed, where the merge commit kept Bram.

A merge commit has a limit to plan for. GitHub lists at most 250 commits in a pull request, and ten minutes under the five-second rule made 396. The changed files still show, up to 300 of them.

## A rule that lets only the hub push

GitHub accepts the rule on a private repository under this account, and enforces it. A push with the director's own login was refused with "Cannot update this protected ref." GitHub's pages say private repositories get such rules on the Pro, Team and Enterprise plans. We didn't look at which one the account has.

The rule can't tell the hub from the director today, because the hub would push with the director's login. The hub would need a deploy key or a GitHub App of its own, on the rule's list of who may pass. GitHub's description of its API allows both, and we tried neither, since each means adding a key or an app to the account. Even then the director's login can remove the rule, and so can any agent on this laptop that uses it. It would stop a stray push and wouldn't stop somebody who meant it.

## What we don't know

We had two makers, and an hour is arithmetic from ten minutes. No object was added, deleted or moved, and no line moved within a file. We don't know the times on a quiet laptop. The design's fourth test, a signed commit, is still waiting for a reason to want one.
