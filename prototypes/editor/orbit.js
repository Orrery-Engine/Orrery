// The scene view: the clay room seen by a camera of the editor's own, which a person turns round the room, brings closer and points
// at things. It draws the same selection, makers' colours and handles as the game's view, and shares every value with it.

const scenePane = view.querySelector(".pane.free");
const canvas = document.getElementById("room");

// Where the camera is: which way round and how high it stands, how far off, and what it looks at. `at` follows `goal`.
const whole = { heading: 27, pitch: 33, far: 10.6, target: [0.05, 0.72, 2] };
const orbit = {
    at: { ...whole },
    goal: { ...whole },
    // Half of the height it sees, as a slope.
    slope: Math.tan(17 * radians),
    // How long it takes to catch up with where it's told to be, in milliseconds.
    lag: 110,
    size: [1, 1],
};
const nearest = 0.7;
const furthest = 30;

// The camera as the renderer and the handles want it. A narrow view stands further back, so the room still fits across it.
function looking() {
    const { heading, pitch, far, target } = orbit.at;
    const [wide, high] = orbit.size;
    const ahead = turned([-pitch, -heading, 0])[2];
    const back = far * Math.max(1, (1.42 * high) / wide) ** 0.82;
    return { ...eyesAlong(ahead), eye: plus(target, ahead, -back), near: 0.08, far: 70, tall: orbit.slope, wide: (orbit.slope * wide) / high, lens: true };
}
let look = looking();

const sceneSight = {
    pane: scenePane,
    svg: scenePane.querySelector(".marks"),
    names: scenePane.querySelector(".tags"),
    unit: () => 1,
    footing,
    where: (object) => stood(stance(object, footing), footing(object)),
    eye: () => look.eye,
    far: (place) => dotted(minus(place, look.eye), look.ahead),
    sees: (place) => sceneSight.far(place) > look.near * 1.5,
    project(place) {
        const off = minus(place, look.eye);
        const far = Math.max(look.near, dotted(off, look.ahead));
        return [(dotted(off, look.right) / far / look.wide + 1) * 0.5 * orbit.size[0], (1 - dotted(off, look.up) / far / look.tall) * 0.5 * orbit.size[1]];
    },
    pixel: (place) => (Math.max(look.near, sceneSight.far(place)) * look.tall * 2) / orbit.size[1],
    ray(event) {
        const box = scenePane.getBoundingClientRect();
        const across = ((event.clientX - box.left) / orbit.size[0]) * 2 - 1;
        const up = 1 - ((event.clientY - box.top) / orbit.size[1]) * 2;
        return { from: look.eye, way: normal(plus(plus(look.ahead, look.right, across * look.wide), look.up, up * look.tall)) };
    },
};

// A wall between the eye and the room gives way as the eye goes behind it.
function clearness(wall) {
    if (!wall) return 1;
    const inside = { left: look.eye[0] - walls.left, right: walls.right - look.eye[0], near: look.eye[2] - walls.near, far: walls.far - look.eye[2] }[wall];
    return smooth(0, 0.8, inside);
}

// Every shape in the room with how it stands now, leaving out what's hidden.
function standing() {
    return objects.flatMap((object) => {
        if (!clay[object.name] || hidden(object)) return [];
        const stands = stance(object, footing);
        return clay[object.name].map((part) => {
            const swing = part.swing?.(object);
            const own = swing && { turn: swing.turn, shift: minus(swing.about, swung(swing.turn, swing.about)) };
            const glow = object.name === "Lamp" || object.name === "Moon" ? burningColour(object) : [1, 0.86, 0.62];
            return { part, name: object.name, clear: clearness(part.wall), stance: own ? { turn: joined(stands.turn, own.turn), shift: stood(stands, own.shift) } : stands, glow };
        });
    });
}

const linear = (colour) => colour.map((part) => part ** 2.2);
const strength = (object, home) => object.values["light.lumens"] / home;
// A light seen itself: nearly white in the middle of its own colour, and dull when it's out.
const burningColour = (object) => object.values["light.colour"].map((part) => blend(0.24, blend(part, 1, 0.35), limit(strength(object, 500)) ** 0.4));
const wax = [1, 0.5, 0.19];

// The lights in the room: every object that has a light, then the candles, a few together. The moon is on its own.
function lamps() {
    const lights = [];
    for (const object of objects) {
        const kind = object.values["light.kind"];
        if (object === moonObject || !kind) continue;
        const shine = linear(object.values["light.colour"]).map((part) => part * strength(object, 450) * (kind === "sun" ? 0.5 : 0.62));
        const beam = kind === "point" ? null : turned(object.values["transform.rotation"])[2];
        lights.push({ place: sceneSight.where(object), shine, beam, reach: 14 });
    }
    const group = (name, spots, amount, reach) => {
        const object = objects.find((object) => object.name === name);
        const now = stance(object, footing);
        for (const spot of spots) lights.push({ place: stood(now, spot), shine: wax.map((part) => part * amount), reach });
    };
    group("Candles", [[-0.28, 1.08, 3.22], [0.1, 1.12, 3.27]], 0.2, 5);
    group("Floor candles", [[-1.71, 0.27, 1.4], [-1.68, 0.34, 1.95], [-1.8, 0.24, 2.93]], 0.13, 3);
    group("Window", [[-2.0, 1.12, 1.35], [-2.0, 1.1, 3.02]], 0.05, 1.5);
    return lights.slice(0, lightLimit);
}

// A small glow round each flame, and round a lamp by how strong it is.
function halos() {
    const flames = (name, candles, foot) => {
        const object = objects.find((object) => object.name === name);
        if (hidden(object)) return [];
        const now = stance(object, footing);
        return candles.map(([x, high, z]) => ({ place: stood(now, [x, foot + high + 0.032, z]), wide: 0.13, glow: [0.34, 0.19, 0.075] }));
    };
    const lamp = hidden(lampObject) ? [] : [{ place: sceneSight.where(lampObject), wide: 0.34, glow: linear(lampObject.values["light.colour"]).map((part) => part * 0.5 * limit(strength(lampObject, 500)) ** 0.5) }];
    return [...flames("Candles", tableCandles, 0.8), ...flames("Floor candles", floorCandles, 0), ...flames("Window", sillCandles, 0.9), ...lamp];
}

// Colours come from the styles, where the view keeps the same ones in light mode and in dark. looks.js forgets them when the accent changes.
const inks = new Map();
function ink(name, clear) {
    if (!inks.has(name)) inks.set(name, getComputedStyle(view).getPropertyValue(`--${name}`).match(/[0-9a-f]{2}/gi).map((part) => parseInt(part, 16) / 255));
    return [...inks.get(name), clear];
}

// The object under the pointer, and when the selected one's outline began to draw itself.
let hovered = null;
let begun = -Infinity;
const sweeping = 260;

// Whose shapes get a line round them, and in what colour. What holds others is outlined with all it holds.
function outlined() {
    const lines = [];
    const names = (object) => [object, ...(clay[object.name] && !["House", "Player"].includes(object.name) ? [] : beneath(object))].map((each) => each.name);
    lines.push(chosen ? { names: names(chosen), ink: ink("accentBright", 1), thick: 2 } : { names: [], ink: [0, 0, 0, 0], thick: 0 });
    for (const { maker, object } of others()) {
        const since = calm.matches || !lit.has(maker.name) ? settling : performance.now() - lit.get(maker.name);
        const bright = 1 - smooth(settling * 0.6, settling, since);
        lines.push({ names: [object.name], ink: ink(tone(maker.name), 0.7 + 0.3 * bright), thick: bright > 0.05 ? 2 : 1 });
    }
    if (hovered && hovered !== chosen) lines.push({ names: names(hovered), ink: [1, 1, 1, 0.45], thick: 1 });
    return lines;
}

// Draws the room, once it has been got ready.
let paintRoom = null;

// Gets the clay and the graphics card ready. Without WebGL 2 there's no scene view, and the switch comes off.
function unpack() {
    if (paintRoom) return true;
    paintRoom = scenery(canvas) ?? null;
    if (paintRoom) return true;
    document.getElementById("views").hidden = true;
    if (views.chosen !== "game") views.show("game");
    return false;
}

// It takes a fifth of a second or so, which would show in the opening. So it's done a shape at a time once the page is quiet, or at
// once if somebody asks for the view first.
function unpackQuietly() {
    const parts = Object.values(clay).flat();
    requestIdleCallback(function next() {
        if (paintRoom) return;
        const part = parts.shift();
        if (!part) return unpack();
        part.shape();
        requestIdleCallback(next);
    });
}
// What the last drawing showed, when that last changed, and how many of its pixels went to one of the screen's.
const painted = { key: "", since: 0, detail: 0 };
// Once nothing has changed for this long, in milliseconds, the room is drawn once more with finer edges.
const stillness = 140;

// Draws the room if anything in it, or the eye, has changed since it was last drawn.
function paintScene() {
    const part = calm.matches ? 1 : limit((performance.now() - begun) / sweeping);
    const lines = outlined();
    const key = JSON.stringify([look.eye, look.ahead, orbit.size, objects.map((object) => [object.id, object.values]), lines, part, floorGrid.at, looks.light]);
    const now = performance.now();
    if (key !== painted.key) Object.assign(painted, { key, since: now, detail: 0 });
    const detail = now - painted.since > stillness ? 1.5 : 1;
    if (detail <= painted.detail) return;
    painted.detail = detail;
    const scale = Math.max(devicePixelRatio, Math.min(2, devicePixelRatio * detail));
    const hub = chosen && sceneSight.sees(sceneSight.where(chosen)) ? sceneSight.project(sceneSight.where(chosen)) : [0, 0];
    paintRoom({
        parts: standing(), look, scale, size: orbit.size.map((side) => Math.round(side * scale)), lights: lamps(), halos: halos(),
        moon: { way: shines(moonObject), shine: linear(moonObject.values["light.colour"]).map((part) => part * 0.95 * strength(moonObject, 900)) },
        outlines: lines, drawn: { at: hub, part }, ruled: floorGrid.at, table: tableSpace(), day: Number(looks.light),
    });
}

// The table's own space, which its shadow under a light is worked out in. A hidden table is put out of every light's way.
function tableSpace() {
    const table = objects.find((object) => object.name === "Table");
    return hidden(table) ? { turn: level, shift: [0, 1000, 0] } : opposite(stance(table, footing));
}

// The stance that undoes a stance.
function opposite({ turn, shift }) {
    const back = undone(turn);
    return { turn: back, shift: swung(back, shift).map((part) => -part) };
}

const roomShown = () => springs.game.at < 1 || goals().game < 1;

// Runs only while the scene view can be seen.
let watching = false;
function watch() {
    if (watching || !roomShown() || !unpack()) return;
    watching = true;
    let before = performance.now();
    requestAnimationFrame(function frame(time) {
        if (!roomShown()) return (watching = false);
        const part = calm.matches ? 1 : 1 - Math.exp(-(time - before) / orbit.lag);
        before = time;
        const { at, goal } = orbit;
        const move = (from, to) => (Math.abs(to - from) < 0.0005 ? to : from + (to - from) * part);
        const next = { heading: move(at.heading, goal.heading), pitch: move(at.pitch, goal.pitch), far: move(at.far, goal.far), target: at.target.map((from, axis) => move(from, goal.target[axis])) };
        if (!same(next, at)) {
            orbit.at = next;
            look = looking();
            sceneMarks();
        }
        paintScene();
        requestAnimationFrame(frame);
    });
}

const fitted = new ResizeObserver(([entry]) => {
    const { width, height } = entry.contentRect;
    if (width < 1 || height < 1) return;
    orbit.size = [width, height];
    look = looking();
    sceneMarks();
    if (paintRoom) paintScene();
});

// The corners of the box round an object's shapes, where they are now.
function corners(object) {
    const now = stance(object, footing);
    const parts = [object, ...beneath(object)].flatMap((each) => (clay[each.name] ?? []).map((part) => ({ shape: part.shape(), now: each === object ? now : stance(each, footing) })));
    if (!parts.length) return [plus(sceneSight.where(object), [-0.25, -0.25, -0.25]), plus(sceneSight.where(object), [0.25, 0.25, 0.25])];
    return parts.flatMap(({ shape, now }) => [0, 1, 2, 3, 4, 5, 6, 7].map((corner) => stood(now, [0, 1, 2].map((axis) => (corner & (1 << axis) ? shape.high : shape.low)[axis]))));
}

const extent = (points) => [0, 1, 2].slice(0, points[0].length).map((axis) => [Math.min(...points.map((point) => point[axis])), Math.max(...points.map((point) => point[axis]))]);

// Brings an object to the middle of the view, or the whole room when nothing is selected.
function bringForward(object) {
    if (!object || object.name === "House") return Object.assign(orbit.goal, whole);
    // A sun hangs far outside, and is only worth seeing with the room it lights.
    const sun = object.values["light.kind"] === "sun";
    const box = extent(sun ? [...corners(object), whole.target] : corners(object));
    const size = Math.hypot(...box.map(([low, high]) => high - low));
    orbit.goal.target = box.map(([low, high]) => (low + high) / 2);
    orbit.goal.far = limit((size * 0.95) / orbit.slope, 2, sun ? 27 : 11);
}

// The handles, the names and the marks that have no shape of their own: a ring for a light or a made object, and what the camera sees.
function sceneMarks(draw, fresh) {
    if (draw) begun = performance.now();
    if (!roomShown()) return;
    const at = ([x, y]) => `left: ${x.toFixed(1)}px; top: ${y.toFixed(1)}px`;
    const inside = ([x, y]) => [limit(x, 8, orbit.size[0] - 70), limit(y, 84, orbit.size[1] - 8)];

    const rings = objects.filter((object) => (object.kind === "light" || object.made) && !hidden(object) && sceneSight.sees(sceneSight.where(object))).map((object) => {
        const [x, y] = sceneSight.project(sceneSight.where(object));
        const ring = (look, more = "") => `<circle class="${look}" ${more} cx="${x}" cy="${y}" r="${object.made ? 9 : 16}"/>`;
        const grabbed = locked(object) ? "" : `<g class="hit" data-id="${object.id}">${ring("grab")}${object === chosen ? "" : ring("light")}</g>`;
        const mine = object === chosen ? `<g class="mine ${draw ? "draw" : ""}">${ring("under", 'pathLength="1"')}${ring("line", 'pathLength="1"')}</g>` : "";
        return grabbed + mine;
    });

    // The camera's own view as four lines and the frame they reach.
    let sees = "";
    const eye = sceneSight.where(eyes);
    if (!hidden(eyes) && sceneSight.sees(eye)) {
        const turn = joined(stance(above(eyes), footing).turn, turned(eyes.values["transform.rotation"]));
        const half = Math.tan((eyes.values["camera.view"] / 2) * radians);
        const frame = [[-1, 1], [1, 1], [1, -1], [-1, -1]].map(([x, y]) => plus(eye, swung(turn, [x * half, (y * half * 9) / 16, 1]), 0.62));
        if (frame.every(sceneSight.sees)) {
            const spots = frame.map(sceneSight.project);
            sees = `<path class="sees ${chosen === eyes ? "chosen" : ""}" d="M${lined([...spots, spots[0]])}${spots.map((spot) => `M${lined([sceneSight.project(eye)])}L${lined([spot])}`).join("")}"/>`;
        }
    }

    // A maker's name shows while what they're working on does. It may be out of the view, or on a wall that has given way.
    const works = others().filter((work) => {
        if (clay[work.object.name]?.every((part) => clearness(part.wall) < 0.5)) return false;
        const points = corners(work.object);
        if (!points.every(sceneSight.sees)) return false;
        const [[left, right], [top, foot]] = extent(points.map(sceneSight.project));
        return right > 0 && left < orbit.size[0] && foot > 0 && top < orbit.size[1];
    });
    const hub = chosen && !hidden(chosen) && sceneSight.project(sceneSight.where(chosen));
    const tags = works.map((work) => {
        const [[left], [top, foot]] = extent(corners(work.object).map(sceneSight.project));
        // A name that would lie over the selected object's handles goes under its own object instead.
        const covers = hub && Math.abs(left + 30 - hub[0]) < 90 && Math.abs(top - 14 - hub[1]) < 60;
        return nameTag(work, at(inside([left, covers ? foot + 30 : top])));
    });

    let mine = "";
    let label = "";
    if (chosen && !hidden(chosen) && sceneSight.sees(sceneSight.where(chosen))) {
        const [x, y] = sceneSight.project(sceneSight.where(chosen));
        mine = `<g class="mine ${draw ? "draw" : ""}">${handles(sceneSight, chosen, fresh)}</g>`;
        label = nameLabel(chosen, draw, x, orbit.size[0], (across, down) => at([x + across, y + down]));
    }

    sceneSight.svg.innerHTML = sees + rings.join("") + mine;
    sceneSight.names.innerHTML = tags.join("") + label;
}

// The object whose clay a line meets first. Walls that have given way are looked through, and so is whatever is hidden or locked.
function met(ray) {
    let first = { far: Infinity };
    for (const { part, name, clear, stance: now } of standing()) {
        const object = objects.find((object) => object.name === name);
        if (clear < 0.5 || locked(object)) continue;
        const back = opposite(now);
        const from = stood(back, ray.from);
        const way = swung(back.turn, ray.way);

        const { low, high, corners } = part.shape();
        let [enters, leaves] = [0, first.far];
        for (let axis = 0; axis < 3; axis++) {
            const [one, two] = [(low[axis] - from[axis]) / way[axis], (high[axis] - from[axis]) / way[axis]];
            enters = Math.max(enters, Math.min(one, two));
            leaves = Math.min(leaves, Math.max(one, two));
        }
        if (enters > leaves) continue;

        for (let start = 0; start < corners.length; start += 24) {
            const spot = (index) => [corners[start + index * 8], corners[start + index * 8 + 1], corners[start + index * 8 + 2]];
            const one = spot(0);
            const [side, other] = [minus(spot(1), one), minus(spot(2), one)];
            const across = crossed(way, other);
            const slope = dotted(side, across);
            if (Math.abs(slope) < 1e-9) continue;
            const off = minus(from, one);
            const share = dotted(off, across) / slope;
            const down = crossed(off, side);
            const rest = dotted(way, down) / slope;
            const far = dotted(other, down) / slope;
            if (share >= 0 && rest >= 0 && share + rest <= 1 && far > 0 && far < first.far) first = { far, object };
        }
    }
    return first.object ?? null;
}

// What a click there would select. Something as thin as the ribbon is found from a few pixels away.
const broad = new Set(["House", "Floor", "Back wall"]);
function under(event) {
    const hit = event.target.closest?.(".hit");
    if (hit) return picked(hit);
    const straight = met(sceneSight.ray(event));
    if (straight && !broad.has(straight.name)) return straight;
    for (let step = 0; step < 6; step++) {
        const turn = (step / 6) * 2 * Math.PI;
        const near = met(sceneSight.ray({ clientX: event.clientX + Math.cos(turn) * 5, clientY: event.clientY + Math.sin(turn) * 5 }));
        if (near && !broad.has(near.name)) return near;
    }
    return straight;
}

// A press that moves turns the camera round what it's looking at. One that doesn't is a click, and selects.
scenePane.addEventListener("pointerdown", (press) => {
    if (press.button !== 0 || press.target.closest(".handle, .glass")) return;
    const from = { ...orbit.goal };
    let moved = false;
    hovered = null;
    follow(press, scenePane, (across, event) => {
        const down = event.clientY - press.clientY;
        moved ||= Math.hypot(across, down) >= 3;
        if (!moved) return;
        scenePane.classList.add("turning");
        orbit.lag = 35;
        orbit.goal.heading = from.heading - across * 0.32;
        orbit.goal.pitch = limit(from.pitch + down * 0.32, 3, 89);
    }, () => {
        orbit.lag = 110;
        scenePane.classList.remove("turning");
        swallow();
        if (!moved) select(under(press));
    });
});

scenePane.addEventListener("wheel", (event) => {
    event.preventDefault();
    if (event.ctrlKey && !event.deltaY) return;
    orbit.goal.far = limit(orbit.goal.far * Math.exp(limit(event.deltaY, -240, 240) * 0.0014), nearest, furthest);
}, { passive: false });

scenePane.addEventListener("pointermove", (event) => {
    if (held) return;
    hovered = event.target.closest(".handle, .glass") ? null : under(event);
});
scenePane.addEventListener("pointerleave", () => (hovered = null));

// The same by keyboard, while the scene view has the focus.
scenePane.addEventListener("keydown", (event) => {
    if (event.target !== scenePane || event.ctrlKey || event.altKey || event.metaKey) return;
    const { goal } = orbit;
    const turns = {
        ArrowLeft: () => (goal.heading += 10),
        ArrowRight: () => (goal.heading -= 10),
        ArrowUp: () => (goal.pitch = limit(goal.pitch + 7, 3, 89)),
        ArrowDown: () => (goal.pitch = limit(goal.pitch - 7, 3, 89)),
        "+": () => (goal.far = limit(goal.far / 1.15, nearest, furthest)),
        "=": () => (goal.far = limit(goal.far / 1.15, nearest, furthest)),
        "-": () => (goal.far = limit(goal.far * 1.15, nearest, furthest)),
    };
    if (!turns[event.key]) return;
    event.preventDefault();
    turns[event.key]();
});
