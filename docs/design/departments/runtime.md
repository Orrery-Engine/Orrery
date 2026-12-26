# How Runtime's part works

## What it is for

### Runtime runs the game.

It keeps the game's clock, passes on what the player presses, and records what happened. It can do that with no picture at all, faster than real time, and that's how an agent will check its work.

Physics, scripts and animation join it in later stages.

## The same every time

### Run it twice and it ends the same way.

An agent that sees a check pass once and fail the next time stops trusting checks. So the game moves in fixed steps that have nothing to do with how fast the laptop is.

Chance comes from one place, and it starts from the same number each time. The real clock is never read.

## Saying what happened

### The game says when something happens.

On Zombies2 a script had to work out for itself when a zombie's blow landed, by copying the zombie's timing. Here the game says so, along with the moment it happened.

## Changing a running game

### A change made while it runs lands between two steps.

You can alter a value in a game that's running. The recording notes when the change arrived, so playing it back gives the same result.

## Where it could go wrong

### Somebody will read the real clock without noticing.

The first sign would be a recording that plays back differently once in fifty runs. That's why those tests run many times before anybody believes them.

## Learnt the hard way

### Your mouse got into our tests.

A test that opens a window shares the screen with whoever is using the laptop. Three tests took a real mouse for their own.

They look for their own movement now, and take turns when two of them want the screen.
