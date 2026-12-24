// The tools and what they do while a handle is dragged. Buttons, keys and later the command palette all come through `tools`.

const tools = {
    chosen: "move",
    snapping: false,
    // Whether the handles follow the object's own axes instead of the world's.
    local: false,

    pick(name) {
        tools.chosen = name;
        for (const button of dock.querySelectorAll("[data-tool]")) button.setAttribute("aria-checked", button.dataset.tool === name);
        glide(dock);
        label();
        marks(false, true);
    },
    snap(on = !tools.snapping) {
        tools.snapping = on;
        label();
    },
    turn(local = !tools.local) {
        tools.local = local;
        label();
        marks(false, true);
    },
};

// What a snapped value is a multiple of: metres, degrees, and times the size it was made.
const grid = { move: 0.25, rotate: 15, scale: 0.1 };
const dock = document.getElementById("dock");

// The two buttons at the end of the dock say what they are set to.
function label() {
    const magnet = document.getElementById("magnet");
    const steps = { move: "0.25 m", rotate: "15°", scale: "0.1×" };
    magnet.setAttribute("aria-pressed", tools.snapping);
    magnet.querySelector("span").textContent = steps[tools.chosen] ?? steps.move;
    const space = document.getElementById("space");
    space.innerHTML = `${icon(tools.local ? "cube" : "globe-simple")}<span>${tools.local ? "Local" : "World"}</span>`;
    space.title = tools.local ? "The handles follow the object's own axes" : "The handles follow the world's axes";
}

dock.addEventListener("click", (event) => {
    const button = event.target.closest("[data-tool]");
    if (button) tools.pick(button.dataset.tool);
});
document.getElementById("magnet").addEventListener("click", () => tools.snap());
document.getElementById("space").addEventListener("click", () => tools.turn());

// The handle being dragged: which tool and axis, whose view it is in, and what the drag has come to. Nothing while none is held.
let grip = null;

// The three directions the handles point, as they are now, and what holds the object, which its values are measured in.
function bearings(sight, object) {
    const parent = stance(above(object), sight.footing).turn;
    const own = turned(object.values["transform.rotation"]);
    const ways = tools.local || tools.chosen === "scale" ? own.map((way) => normal(swung(parent, way))) : level;
    return { parent, own, ways };
}

// How far along a line, in metres, the pointer is nearest to it, or nothing when the pointer looks along the line or away from it.
function along(ray, from, way) {
    const slant = dotted(way, ray.way);
    const off = minus(from, ray.from);
    const flat = 1 - slant * slant;
    if (flat < 0.0005) return;
    const far = (slant * dotted(ray.way, off) - dotted(way, off)) / flat;
    return dotted(minus(plus(from, way, far), ray.from), ray.way) > 0.05 ? far : undefined;
}

const snapped = (value, size) => Math.round(value / size) * size;
const fine = (vector) => vector.map((part) => Number(part.toFixed(3)));

// Each tool gets what was true when the handle was taken and returns a function from the pointer to the object's new value.
const drags = {
    move(sight, object, axis, press) {
        const was = object.values["transform.position"];
        const { parent, ways } = bearings(sight, object);
        const centre = sight.where(object);
        const start = along(sight.ray(press), centre, ways[axis]) ?? 0;
        // The world's axes are the value's own unless something above the object has been turned.
        const straight = !tools.local && same(parent, level);
        let far = 0;
        return (pointer, snap) => {
            const now = along(sight.ray(pointer), centre, ways[axis]);
            if (now !== undefined) far = limit(now - start, -40, 40);
            if (straight) return was.with(axis, snap ? snapped(was[axis] + far, grid.move) : was[axis] + far);
            return plus(was, swung(undone(parent), ways[axis]), snap ? snapped(far, grid.move) : far);
        };
    },

    rotate(sight, object, axis, press) {
        const was = object.values["transform.rotation"];
        const { parent, own, ways } = bearings(sight, object);
        const centre = sight.where(object);
        const way = ways[axis];
        const hub = sight.project(centre);
        const before = normal(minus(centre, sight.eye()));
        // Pitch counts the other way round its axis from the other two.
        const sign = axis ? 1 : -1;
        const single = was.every((angle, other) => other === axis || !angle);

        // Where the pointer meets the ring's plane, or nothing when the ring is seen too nearly from its edge to tell.
        const meets = (pointer) => {
            const ray = sight.ray(pointer);
            const slope = dotted(ray.way, way);
            const far = dotted(minus(centre, ray.from), way) / slope;
            return Math.abs(slope) > 0.05 && far > 0 ? minus(plus(ray.from, ray.way, far), centre) : null;
        };
        const flat = Math.abs(dotted(before, way)) < 0.2;
        const from = normal(meets(press) ?? crossed(way, before));
        const side = crossed(way, from);
        // Seen from its edge, a ring turns by how far the pointer goes along it.
        const [left, top] = minus(sight.project(plus(plus(centre, before, -reach * sight.pixel(centre)), crossed(way, before), -0.01)), hub);
        const slide = [left, top].map((part) => part / Math.hypot(left, top));

        let last = 0;
        return (pointer, snap) => {
            if (flat) last = (((pointer.clientX - press.clientX) * slide[0] + (pointer.clientY - press.clientY) * slide[1]) / round);
            else {
                const at = meets(pointer);
                if (at) {
                    const angle = Math.atan2(dotted(side, at), dotted(from, at));
                    last = angle + 2 * Math.PI * Math.round((last - angle) / (2 * Math.PI));
                }
            }
            let degrees = (sign * last) / radians;
            if (snap) degrees = single ? snapped(was[axis] + degrees, grid.rotate) - was[axis] : snapped(degrees, grid.rotate);
            const angle = sign * degrees * radians;
            Object.assign(grip, { from, side, angle, way });
            if (single) return was.with(axis, was[axis] + degrees);
            const about = normal(swung(undone(parent), way));
            return angles(own.map((column) => spun(column, about, angle)), was);
        };
    },

    scale(sight, object, axis, press) {
        const was = object.values["transform.scale"];
        const { ways } = bearings(sight, object);
        const centre = sight.where(object);
        // The square in the middle grows as the pointer goes up and to the right.
        const slide = axis === null ? [Math.SQRT1_2, -Math.SQRT1_2] : pointing(sight, centre, ways[axis]).way;
        const every = axis === null || (together && even(was));
        return (pointer, snap) => {
            const by = Math.max(0.05, 1 + ((pointer.clientX - press.clientX) * slide[0] + (pointer.clientY - press.clientY) * slide[1]) / round);
            const grown = (size) => Math.max(0.01, snap ? snapped(size * by, grid.scale) : size * by);
            grip.by = by;
            return every ? was.map(grown) : was.with(axis, grown(was[axis]));
        };
    },
};

// Takes hold of a handle and carries the object with it until it's let go. Escape puts the object back.
function grab(press, sight, handle) {
    arriving?.finish();
    preview.finish();
    const object = chosen;
    const path = { move: "transform.position", rotate: "transform.rotation", scale: "transform.scale" }[tools.chosen];
    const was = object.values[path];
    const axis = handle.dataset.axis ? Number(handle.dataset.axis) : null;
    grip = { sight, axis, path, was };
    const drag = drags[tools.chosen](sight, object, axis, press);

    let pointer = press;
    let moved = false;
    let dropped = false;
    const carry = (snap) => {
        object.values[path] = moved && !dropped ? fine(drag(pointer, snap)) : was;
        sync(object, path);
        marks();
    };

    const watching = new AbortController();
    const key = (event) => {
        if (event.key === "Escape") dropped = true;
        if (["Control", "Escape"].includes(event.key)) carry(tools.snapping || event.ctrlKey);
    };
    for (const kind of ["keydown", "keyup"]) addEventListener(kind, key, { signal: watching.signal });

    view.classList.add("dragging");
    marks();
    follow(press, sight.pane, (across, event) => {
        pointer = event;
        moved ||= Math.hypot(event.clientX - press.clientX, event.clientY - press.clientY) >= 3;
        carry(tools.snapping || event.ctrlKey);
    }, () => {
        watching.abort();
        view.classList.remove("dragging");
        grip = null;
        swallow();
        record("You", object, path, was);
        marks();
    });
}

// The click that ends a drag isn't one, and mustn't select whatever is under it.
function swallow() {
    const stop = (click) => click.stopPropagation();
    addEventListener("click", stop, { capture: true, once: true });
    setTimeout(() => removeEventListener("click", stop, { capture: true }), 60);
}
