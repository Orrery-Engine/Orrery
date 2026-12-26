# What each job of stage 0 did

Stage 0 built the parts everything else stands on, with nothing drawn yet. These are its jobs in the order they were numbered. The builders' own reports have the detail.

## The build

One command builds the engine and runs its tests. Everything since has gone through it.

## Names and chance

Every object gets an ID that no other object has, and the engine's random numbers come out the same each time they start from the same seed.

## Reading and writing files

The same object is written the same way every time, down to the character. Two people's changes only merge cleanly because of that.

## Describing what an object is made of

The engine knows what a light or a camera is allowed to hold, so a wrong value is caught as it's typed and the message says which one it was.

## The world

A level's objects can be held in memory, moved about and put under one another. The library underneath was on trial, and it passed.

## A file for each object

Every object is saved in a file of its own. Two people working on different objects never touch the same file.

## The project folder

A project can be opened, changed and saved as a folder of plain files.

## Checking a project

One command reads a whole project and says what's wrong with it, such as an object whose parent has gone. It changes nothing while it looks.

## Commands

Every change, whoever makes it, goes through one set of checks. It happens completely or it doesn't happen.

## The hub

One program holds the project for everybody. It puts changes in order, tells a maker when somebody replaces their value, and gives each maker an undo of their own.

## Talking to the hub

Agents and scripts can reach the hub from the command line. It answers only this laptop, and only a program that has its key.

## Files changed by hand

A file changed in a text editor, or by a merge, shows up in the hub as a change like any other. Undo works round those changes too.

## Reusable objects

An object can be saved as a pattern and placed many times. If the program is stopped partway through making one, nothing is lost.

## Running a game

A game runs with no picture and gives the same result each time. A run can be recorded and played back, and it ends in the same place.

## The four proofs

Eight makers edited one level at once, and two people's work merged without a conflict. Both were run ten times in a row and passed each time.

## Measuring speed

Memory and starting a game are inside their budgets. A single change takes 8.6 thousandths of a second against 1, and a rebuild takes 8.6 seconds against 5. What to do about those two is yours to decide.

## Reading the whole stage

Quality read everything at once and found small faults the separate jobs had missed. Most are mended, and the rest are on the stage's list.

## A recording keeps its speed

A recorded run remembers how many steps a second it was made at, and plays back at that speed whatever the project says. Recordings made before 26 December have to be made again.
