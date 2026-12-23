// How the frame opens and closes. Each side of the frame is a spring between away (0) and in place (1), and the styles work out
// where everything sits from those numbers. A spring told to turn round starts from where it is, at the speed it has, so nothing
// jumps however a movement is interrupted. Opening the page, hiding a panel, showing only the view and Play all come through here.

// What the person has asked for.
const wanted = { left: true, bottom: true, right: true, alone: false, playing: false };

// `pull` is how hard each one is drawn to its place. They differ a little so the sides overlap instead of moving as one slab.
const springs = {
    left: { at: 0, speed: 0, pull: 9 },
    bottom: { at: 0, speed: 0, pull: 7.5 },
    right: { at: 0, speed: 0, pull: 8.2 },
    // The bar and the gap round the view, which go together.
    bar: { at: 0, speed: 0, pull: 8.5 },
    // The marks, the names and the controls on the view.
    marks: { at: 0, speed: 0, pull: 10 },
    // How much of the shelf's height the scene gives up, and how much of the side column's width the shelf does.
    floor: { at: 1, speed: 0, pull: 7.5 },
    wall: { at: 1, speed: 0, pull: 8.2 },
    // How far the shelf has grown for the timeline, which needs more height than the rest.
    tall: { at: 0, speed: 0, pull: 8 },
    // The Play button, which leaves with the bar when only the view is wanted and stays, quietly, as Stop.
    play: { at: 0, speed: 0, pull: 8.5 },
    // How much of the view is the game's. The scene view has the rest.
    game: { at: 1, speed: 0, pull: 8 },
};
let moving = false;
// How long the room is seen dark before the frame settles round it, in milliseconds.
const hush = 280;

// Which view is showing. The game's is the picture, and the scene's is the same room from the editor's own camera.
const views = {
    chosen: "game",
    shares: { game: 1, both: 0.5, scene: 0 },
    show(name) {
        views.chosen = name;
        const group = document.getElementById("views");
        for (const button of group.querySelectorAll("button")) button.setAttribute("aria-checked", button.dataset.view === name);
        glide(group);
        arrange();
    },
};

document.getElementById("views").addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (button) views.show(button.dataset.view);
});

// Everything whose style reads one of those numbers.
const movers = document.querySelectorAll("body, .frame, .scene, .shelf, .spill, .quiet, .view, .pane, .ruled, .marks, .tags, .view .glass:not(.label), .play");

function goals() {
    const open = !wanted.alone && !wanted.playing;
    return { left: open && wanted.left, bottom: open && wanted.bottom, right: open && wanted.right, bar: open, marks: !wanted.playing, floor: wanted.bottom, wall: wanted.right, tall: tabs.chosen === "timeline", play: open || wanted.playing, game: wanted.playing ? 1 : views.shares[views.chosen] };
}

// Moves a spring on by some seconds, along the exact path of one that settles without swinging past. Says whether it's there.
function pulled(spring, goal, seconds) {
    const off = spring.at - goal;
    const push = spring.speed + spring.pull * off;
    const fade = Math.exp(-spring.pull * seconds);
    spring.at = goal + (off + push * seconds) * fade;
    spring.speed = (spring.speed - spring.pull * push * seconds) * fade;
    const there = calm.matches || (Math.abs(spring.at - goal) < 0.0005 && Math.abs(spring.speed) < 0.005);
    if (there) Object.assign(spring, { at: Number(goal), speed: 0 });
    return there;
}

function step(time, before) {
    const seconds = Math.min(0.05, (time - before) / 1000);
    let rest = true;
    for (const [name, goal] of Object.entries(goals())) {
        const spring = springs[name];
        // One that's at rest where it belongs has nothing new to say, and most of them are in most movements.
        if (spring.at === Number(goal) && !spring.speed) continue;
        if (!pulled(spring, goal, seconds)) rest = false;
        for (const mover of movers) mover.style.setProperty(`--${name}`, spring.at.toFixed(4));
    }
    moving = !rest;
    if (rest && springs.game.at === 1) scenePane.classList.remove("there");
    if (moving) requestAnimationFrame((next) => step(next, time));
}

// Where the light falls is worked out once for where everything is going, and not again for every frame on the way there.
function foresee() {
    const goal = goals();
    if (!goal.bar) return;
    for (const mover of movers) for (const name in goal) mover.style.setProperty(`--${name}`, Number(goal[name]));
    survey();
    for (const mover of movers) for (const name in goal) mover.style.setProperty(`--${name}`, springs[name].at.toFixed(4));
}

function arrange() {
    const goal = goals();
    foresee();
    // A preview nobody can stop, or see the time of, gives everything back.
    if (!goal.bottom) preview.stop();
    // What is on its way out stops answering at once, and what is on its way in answers at once.
    document.querySelector(".bar").inert = !goal.bar;
    document.querySelector(".scene").inert = !goal.left;
    document.querySelector(".shelf").inert = !goal.bottom;
    document.querySelector(".side").inert = !goal.right;
    view.inert = wanted.playing;
    gameSight.pane.inert = !goal.game;
    scenePane.inert = goal.game === 1;
    if (roomShown()) scenePane.classList.add("there");
    watch();
    document.getElementById("quiet").inert = !goal.bar;
    play.inert = !goal.play;

    for (const button of document.querySelectorAll("[data-side]")) button.setAttribute("aria-pressed", wanted[button.dataset.side]);
    alone.setAttribute("aria-pressed", wanted.alone);
    play.classList.toggle("stop", wanted.playing);
    play.setAttribute("aria-label", wanted.playing ? "Stop" : "Play");
    play.title = wanted.playing ? "Stop (Esc)" : "Play";

    if (moving) return;
    moving = true;
    requestAnimationFrame((time) => step(time, time));
}

// Opens the page again from the dark, for somebody who has only now asked to see it move.
function replay() {
    document.getElementById("settings").hidePopover();
    for (const name of ["left", "bottom", "right", "bar", "marks", "play"]) {
        Object.assign(springs[name], { at: 0, speed: 0 });
        for (const mover of movers) mover.style.setProperty(`--${name}`, 0);
    }
    strike();
    setTimeout(arrange, hush);
}

const alone = document.getElementById("alone");
const play = document.getElementById("play");

function turn(name) {
    wanted[name] = !wanted[name];
    arrange();
    if (name === "playing") log("runner", wanted.playing ? "Started front-room in the whole window." : "Stopped front-room.");
    if (name === "bottom") logbook.look();
}

function press(button, name) {
    button.addEventListener("click", (event) => {
        turn(name);
        // A click with the pointer gives the keys back to the editor. Otherwise the next key pressed would ring the button.
        if (event.detail) button.blur();
    });
}

for (const button of document.querySelectorAll("[data-side]")) press(button, button.dataset.side);
press(document.getElementById("shut"), "bottom");
press(alone, "alone");
press(play, "playing");

// Whether the focus got where it is by keyboard. Somebody finding their way like that needs Tab to go on moving it, but after a
// click Tab is the editor's. The browser's own :focus-visible can't tell, as it turns true on the very press being answered.
let keyed = false;
let walking = false;
document.addEventListener("pointerdown", () => (keyed = false), true);
document.addEventListener("focusin", () => (walking = keyed));

document.addEventListener("keydown", (event) => {
    keyed = true;
    // An open menu or a field being typed in has first claim on both keys.
    if (event.defaultPrevented || held || document.querySelector(":popover-open") || document.activeElement.matches("input")) return;

    if (event.key === "Escape" && (wanted.playing || wanted.alone)) turn(wanted.playing ? "playing" : "alone");

    const moves = walking && document.activeElement !== document.body;
    if (event.key !== "Tab" || event.shiftKey || event.ctrlKey || event.altKey || moves) return;
    event.preventDefault();
    if (!wanted.playing && !event.repeat) turn("alone");
});

// While the game runs, Stop fades back once the pointer has been still for a while.
let resting;
document.addEventListener("pointermove", () => {
    play.classList.remove("resting");
    clearTimeout(resting);
    resting = setTimeout(() => play.classList.add("resting"), 2500);
});
