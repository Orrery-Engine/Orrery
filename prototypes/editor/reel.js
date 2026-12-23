// The timeline in the shelf: a ruler, the moments that have a name, and a track for each value with its keys on the line it draws.
// preview.js plays it.

const lanes = document.getElementById("lanes");
const tracksList = document.getElementById("tracks");

// A lane's height, and how much of it at the top and the bottom the line keeps clear of, in pixels.
const laneSize = { high: 32, clear: 7 };
const across = (time) => `${(time / timeline.length) * 100}%`;
const seconds = (time) => `${time.toFixed(2)} s`;

// What a key or a track says its value is. An axis has the colour it has everywhere else.
function reads(path, value) {
    if (!Array.isArray(value)) return said(path, value);
    const degrees = schema(path).unit === "degrees" ? "°" : "";
    return value.map((part, axis) => `<b class="${axes[axis]}">${figure(part)}${degrees}</b>`).join(" ");
}

const reel = {
    // The key that's selected, as its track and its place in it.
    key: null,
    wide: 0,
    handle: lanes.querySelector(".playhead"),

    build() {
        const half = Array.from({ length: timeline.length * 2 + 1 }, (_, index) => index / 2);
        lanes.querySelector(".ruler").innerHTML = half.map((time) => `<i class="${Number.isInteger(time) ? "whole" : ""}" style="left: ${across(time)}">${Number.isInteger(time) ? `<span>${time}${time ? "" : " s"}</span>` : ""}</i>`).join("");
        lanes.querySelector(".cues").innerHTML = timeline.marks.map((mark) => `<span class="cue" style="left: ${across(mark.time)}">${mark.name}</span>`).join("");
        tracksList.innerHTML = timeline.tracks.map((track) => {
            const object = played(track);
            const [component, name] = track.path.split(".");
            const here = makers.filter((maker) => maker.on === object.name && maker.name !== "You");
            return `<li><button class="track" data-id="${object.id}" title="Select ${object.name}">${icon(glyph(object), 14)}<span class="whose">${object.name}${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}</span><code><span>${component}.</span>${name}</code><span class="reading"></span></button></li>`;
        }).join("");
        lanes.querySelector(".strips").innerHTML = timeline.tracks.map((track, index) => `<div class="lane" data-track="${index}"></div>`).join("");
        timeline.tracks.forEach(reel.draw);
        document.getElementById("whole").textContent = `of ${timeline.length} s in ${timeline.name}`;
        reel.ring();
        reel.head();
        reel.tell();
    },

    // Draws one track's line and keys. A key stands on the line, and one with three values stands in the middle of its three lines.
    draw(track) {
        const lane = lanes.querySelector(`[data-track="${timeline.tracks.indexOf(track)}"]`);
        const all = track.values.flat();
        const [low, high] = [Math.min(...all), Math.max(...all)];
        const tall = (value) => laneSize.high - laneSize.clear - ((value - low) / (high - low || 1)) * (laneSize.high - laneSize.clear * 2);
        const steps = 240;
        const line = (axis) => Array.from({ length: steps + 1 }, (_, step) => {
            const value = sample(track, (step / steps) * timeline.length);
            return `${step ? "L" : "M"}${(step / steps) * 1000} ${tall(axis === null ? value : value[axis]).toFixed(2)}`;
        }).join("");
        const list = Array.isArray(track.values[0]);
        const lines = list ? axes.map((name, axis) => `<path class="${name}" d="${line(axis)}"/>`).join("") : `<path class="under" d="${line(null)}V${laneSize.high}H0Z"/><path d="${line(null)}"/>`;
        const picture = (look) => `<svg class="${look}" viewBox="0 0 1000 ${laneSize.high}" preserveAspectRatio="none" aria-hidden="true">${lines}</svg>`;
        const keys = track.keys.map((time, index) => {
            const value = track.values[index];
            const taken = reel.key?.track === track && reel.key.index === index;
            const words = `${seconds(time)}, ${typable(track.path, value)}${suffix(schema(track.path))}`;
            return `<button class="key" data-index="${index}" aria-pressed="${taken}" tabindex="-1" aria-label="${track.on} ${track.path} at ${words}" style="left: ${across(time)}; top: ${list ? laneSize.high / 2 : tall(value)}px"><i></i>${taken ? `<span class="tip"><b>${seconds(time)}</b>${reads(track.path, value)}</span>` : ""}</button>`;
        });
        // The key that has the focus is drawn again with the rest, and gets it back.
        const focused = lane.contains(document.activeElement) && document.activeElement.dataset.index;
        lane.innerHTML = picture("ahead") + picture("past") + keys.join("");
        const stop = lanes.querySelector('.key[aria-pressed="true"]') ?? lanes.querySelector(".key");
        for (const key of lanes.querySelectorAll(".key")) key.tabIndex = key === stop ? 0 : -1;
        if (focused) lane.querySelector(`[data-index="${focused}"]`).focus({ preventScroll: true });
        // The bright line is new too, and has to be cut off at the playhead again.
        reel.head();
    },

    // Puts the playhead where the time is, with everything that says so.
    head() {
        const { at, before } = preview;
        reel.handle.style.transform = `translateX(${(at / timeline.length) * reel.wide}px)`;
        reel.handle.setAttribute("aria-valuenow", at.toFixed(2));
        reel.handle.setAttribute("aria-valuetext", `${at.toFixed(2)} seconds`);
        for (const past of lanes.querySelectorAll(".past")) past.style.clipPath = `inset(0 ${100 - (at / timeline.length) * 100}% 0 0)`;
        document.getElementById("clock").textContent = at.toFixed(2);
        tracksList.querySelectorAll(".reading").forEach((reading, index) => {
            const track = timeline.tracks[index];
            const value = neat(track.path, before ? played(track).values[track.path] : sample(track, at));
            reading.innerHTML = reads(track.path, value);
        });
    },

    // The buttons and the words beside them, which change only when it starts, pauses or stops.
    tell() {
        const button = document.getElementById("roll");
        button.innerHTML = icon(preview.playing ? "pause" : "play", 14);
        button.title = `${preview.playing ? "Pause" : "Play"} ${timeline.name} (Space)`;
        button.setAttribute("aria-label", preview.playing ? "Pause the timeline" : "Play the timeline");
        document.getElementById("halt").disabled = !preview.on;
        lanes.classList.toggle("running", preview.on);
        document.getElementById("waiting").classList.toggle("said", preview.on);
    },

    // The tracks of the selected object are marked, as its row is in the scene list.
    ring() {
        for (const track of tracksList.querySelectorAll(".track")) track.setAttribute("aria-current", track.dataset.id === chosen?.id);
    },

    take(key) {
        const was = reel.key?.track;
        reel.key = key;
        if (was) reel.draw(was);
        if (key) reel.draw(key.track);
    },
    button: ({ track, index }) => lanes.querySelector(`[data-track="${timeline.tracks.indexOf(track)}"] [data-index="${index}"]`),
};

// Moves a key along. It stays between the ones on either side of it.
const least = 0.05;
function shift({ track, index }, time) {
    const [left, right] = [index ? track.keys[index - 1] + least : 0, index < track.keys.length - 1 ? track.keys[index + 1] - least : timeline.length];
    track.keys = track.keys.with(index, Number(limit(time, left, right).toFixed(2)));
    reel.draw(track);
    if (preview.before) roll();
}

// Writes a moved key into the record. The pictures of the timeline in the shelf and the inspector are drawn again with it.
function rekeyed(key, was, joins = false) {
    const now = key.track.keys[key.index];
    const last = changes.at(-1);
    if (joins && last.command === "timeline.move" && last.key.track === key.track && last.key.index === key.index && present() - last.time < 2) last.now = now;
    else if (now !== was) past.note({ time: present(), maker: "You", command: "timeline.move", on: timeline.name, path: `${key.track.on} ${key.track.path}`, key, was, now });
    retake();
}

function retake() {
    const asset = named(timeline.name);
    cards.get(asset).querySelector(".still").outerHTML = still(asset);
    if (taken === asset) panel.querySelector(".shown").innerHTML = still(asset, { large: true });
    feed();
    titles();
}

const timeAt = (event) => {
    const box = lanes.querySelector(".strips").getBoundingClientRect();
    return ((event.clientX - box.left) / box.width) * timeline.length;
};
const keyOf = (button) => ({ track: timeline.tracks[button.parentElement.dataset.track], index: Number(button.dataset.index) });

lanes.addEventListener("pointerdown", (press) => {
    if (press.button !== 0) return;
    const button = press.target.closest(".key");
    if (!button) {
        // Anywhere else brings the playhead there and takes hold of it.
        reel.take(null);
        preview.pause();
        preview.go(timeAt(press));
        lanes.classList.add("dragging");
        follow(press, lanes, (across, event) => preview.go(timeAt(event)), () => {
            lanes.classList.remove("dragging");
            reel.handle.focus({ preventScroll: true });
        });
        return;
    }

    const key = keyOf(button);
    const was = key.track.keys[key.index];
    const from = timeAt(press);
    let moved = false;
    let dropped = false;
    reel.take(key);
    const ending = new AbortController();
    addEventListener("keydown", (event) => {
        if (event.key !== "Escape") return;
        dropped = true;
        event.preventDefault();
        shift(key, was);
    }, { signal: ending.signal, capture: true });
    follow(press, lanes, (across, event) => {
        moved ||= Math.abs(across) >= 3;
        if (!moved || dropped) return;
        const time = was + timeAt(event) - from;
        // It catches on a named moment or the playhead, and otherwise goes by twentieths of a second.
        const close = [...timeline.marks.map((mark) => mark.time), preview.at].find((stop) => (Math.abs(stop - time) / timeline.length) * reel.wide < 6);
        shift(key, close ?? snapped(time, 0.05));
    }, () => {
        ending.abort();
        if (moved && !dropped) rekeyed(key, was);
        reel.button(key).focus({ preventScroll: true });
    });
});

// Along the keys of a track and up and down between tracks, selecting as it goes. With Shift the key itself moves.
lanes.addEventListener("keydown", (event) => {
    const button = event.target.closest(".key");
    if (event.target === reel.handle) {
        const step = event.shiftKey ? 1 : 0.1;
        const to = { ArrowLeft: preview.at - step, ArrowRight: preview.at + step, Home: 0, End: timeline.length }[event.key];
        if (to === undefined) return;
        event.preventDefault();
        preview.pause();
        return preview.go(to);
    }
    if (!button || event.ctrlKey || event.altKey || event.metaKey) return;
    const key = keyOf(button);
    const { track, index } = key;
    const way = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
    if (way && event.shiftKey) {
        const was = track.keys[index];
        event.preventDefault();
        reel.take(key);
        shift(key, was + way * 0.05);
        rekeyed(key, was, true);
        return reel.button(key).focus();
    }

    const other = timeline.tracks[timeline.tracks.indexOf(track) + ({ ArrowUp: -1, ArrowDown: 1 }[event.key] ?? 0)];
    const nearest = other && other !== track && other.keys.reduce((best, time, at) => (Math.abs(time - track.keys[index]) < Math.abs(other.keys[best] - track.keys[index]) ? at : best), 0);
    const next = event.key === "Enter" ? key : way && track.keys[index + way] !== undefined ? { track, index: index + way } : other && other !== track ? { track: other, index: nearest } : null;
    if (!next) return;
    event.preventDefault();
    reel.take(next);
    reel.button(next).focus();
});

tracksList.addEventListener("click", (event) => {
    const track = event.target.closest(".track");
    if (track) select(picked(track));
});

document.getElementById("roll").addEventListener("click", preview.play);
document.getElementById("halt").addEventListener("click", preview.stop);

// Space plays while the timeline is showing. A button outside it that has the focus keeps Space for itself.
document.addEventListener("keydown", (event) => {
    if (event.defaultPrevented || held || tabs.chosen !== "timeline" || !goals().bottom || document.querySelector(":popover-open") || document.activeElement.matches("input")) return;
    if (event.key === "Escape" && (reel.key || preview.on)) {
        event.preventDefault();
        return reel.key ? reel.take(null) : preview.stop();
    }
    if (event.key !== " " || event.repeat || (document.activeElement.matches("button") && !lanes.contains(document.activeElement))) return;
    event.preventDefault();
    preview.play();
});

const laid = new ResizeObserver(() => {
    reel.wide = lanes.querySelector(".strips").clientWidth;
    reel.head();
});
