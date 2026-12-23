// Plays the timeline over the scene. The values on its tracks are lent to it: they change while it plays or is dragged, nothing is
// written into the record, and afterwards each object has back the very value it had.

const preview = {
    at: 0,
    playing: false,
    // Whether the timeline has the values, or is giving them back.
    on: false,
    // How much of what shows is the timeline's, from 0 to 1. It rises as it starts and falls as it ends, so nothing jumps.
    share: 0,
    // What each track's value was before, or nothing while the scene has its own.
    before: null,
    // The moment the values are taken from. The playhead goes home without them.
    seen: 0,
    moving: false,

    play() {
        if (preview.playing) return preview.pause();
        borrow();
        preview.playing = true;
        roll();
        reel.tell();
    },
    pause() {
        preview.playing = false;
        reel.tell();
    },
    // Shows one moment, for a playhead that's being dragged.
    go(time) {
        borrow();
        preview.at = limit(time, 0, timeline.length);
        roll();
    },
    stop() {
        if (!preview.on) return;
        Object.assign(preview, { playing: false, on: false });
        roll();
        reel.tell();
    },
    // Gives everything back at once, for somebody about to change something.
    finish() {
        if (!preview.before) return;
        Object.assign(preview, { playing: false, on: false, share: 0, at: 0 });
        giveBack();
        reel.head();
        reel.tell();
    },
};

// How long the scene takes to go over to the timeline's values and back, and how quickly the playhead goes home, in seconds.
const crossover = 0.32;
const homing = 0.08;

const played = (track) => objects.find((object) => object.name === track.on);

function borrow() {
    if (preview.on) return;
    if (!preview.before) {
        arriving?.finish();
        preview.before = new Map(timeline.tracks.map((track) => [track, played(track).values[track.path]]));
    }
    preview.on = true;
    reel.tell();
}

// A track's value at a moment. It holds still before its first key and after its last, and eases from each to the next.
function sample(track, time) {
    const { keys, values } = track;
    const next = keys.findIndex((key) => key > time);
    if (next === 0) return values[0];
    if (next < 0) return values.at(-1);
    const part = smooth(keys[next - 1], keys[next], time);
    return mix(values[next - 1], values[next], part);
}

const mix = (one, other, part) => (Array.isArray(one) ? one.map((each, axis) => blend(each, other[axis], part)) : blend(one, other, part));
// Lumens are counted in whole ones, and angles to a hundredth.
const neat = (path, value) => (Array.isArray(value) ? value.map((part) => Number(part.toFixed(2))) : Number(value.toFixed(schema(path).unit === "lm" ? 0 : 2)));

function lend() {
    const part = smooth(0, 1, preview.share);
    for (const track of timeline.tracks) lendTo(track, neat(track.path, mix(preview.before.get(track), sample(track, preview.seen), part)));
    marks();
}

function giveBack() {
    for (const [track, value] of preview.before) lendTo(track, value);
    preview.before = null;
    for (const row of panel.querySelectorAll(".travelling")) row.classList.remove("travelling");
    marks();
}

function lendTo(track, value) {
    const object = played(track);
    object.values[track.path] = value;
    if (object.kind === "light") relight(object);
    if (object !== chosen) return;
    sync(object, track.path);
    panel.querySelector(`[data-path="${track.path}"]`)?.classList.add("travelling");
}

// Runs for as long as anything is changing: the time, the crossing over, or the playhead on its way home.
function roll() {
    if (preview.moving) return;
    preview.moving = true;
    requestAnimationFrame((time) => advance(time, time));
}

function advance(time, before) {
    // Somebody took the values back since the last frame.
    if (!preview.before) return (preview.moving = false);
    const seconds = Math.min(0.1, (time - before) / 1000);
    if (preview.playing) preview.at += seconds;
    if (preview.at >= timeline.length) {
        preview.at = timeline.length;
        if (preview.playing) preview.stop();
    }

    if (preview.on) preview.seen = preview.at;
    else preview.at *= calm.matches ? 0 : Math.exp(-seconds / homing);
    const step = calm.matches ? 1 : seconds / crossover;
    preview.share = limit(preview.share + (preview.on ? step : -step));

    if (preview.on || preview.share) lend();
    else {
        preview.at = 0;
        giveBack();
        reel.tell();
    }
    reel.head();
    preview.moving = Boolean(preview.before) && (preview.playing || !preview.on || preview.share < 1);
    if (preview.moving) requestAnimationFrame((next) => advance(next, time));
}
