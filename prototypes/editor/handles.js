// Draws the selected tool's handles on the selected object: arrows to move, rings to rotate, and shafts with square ends to scale.
// They are the same handles in both views. A view hands over its `sight`, which knows where a place in its room appears.

// How long a handle is, and how far out a ring runs, in screen pixels.
const reach = 88;
const round = 66;

// Which way an axis points on the screen from a place, and how much of its length can be seen, from 0 when it points at the eye.
function pointing(sight, centre, way) {
    const short = 12 * sight.pixel(centre);
    const [x, y] = sight.project(centre);
    const [left, top] = sight.project(plus(centre, way, short)).map((part, axis) => part - [x, y][axis]);
    const long = Math.hypot(left, top);
    return { way: [left / (long || 1), top / (long || 1)], shown: Math.min(1, long / (12 * sight.unit())) };
}

const lined = (points) => points.map((point) => point.map((part) => part.toFixed(1)).join(",")).join(" ");

function handles(sight, object, fresh) {
    if (tools.chosen === "select" || locked(object)) return "";
    const centre = sight.where(object);
    const hub = sight.project(centre);
    const unit = sight.unit();
    const { ways } = bearings(sight, object);
    const mine = grip?.sight === sight ? grip : null;
    const names = ["x", "y", "z"];

    const group = (axis, inside, more = "") => {
        const state = grip ? (grip.axis === axis ? "held" : "aside") : "";
        return `<g class="handle ${names[axis] ?? "all"} ${state}" data-axis="${axis ?? ""}" ${more}>${inside}</g>`;
    };

    const straight = (axis) => {
        const { way: [across, down], shown } = pointing(sight, centre, ways[axis]);
        // An axis that points at the eye keeps some length, so it can still be seen and taken hold of, until it's no use at all.
        const clear = limit(shown / 0.16);
        if (clear < 0.3) return "";
        const grown = tools.chosen === "scale" && mine && (mine.axis === axis || mine.axis === null || (together && even(object.values["transform.scale"]))) ? Math.min(mine.by ?? 1, 2.4) : 1;
        const long = (48 + 40 * shown) * grown;
        const at = (far, aside = 0) => [hub[0] + (across * far - down * aside) * unit, hub[1] + (down * far + across * aside) * unit];
        const end = tools.chosen === "move" ? [at(long), at(long - 14, 5), at(long - 14, -5)] : [at(long, 5), at(long, -5), at(long - 10, -5), at(long - 10, 5)];
        const shaft = `points="${lined([at(10), at(long - 11)])}"`;
        return group(axis, `<polyline class="grab" points="${lined([at(14), at(long)])}"/><polyline class="under" ${shaft}/><polygon class="under" points="${lined(end)}"/><polyline class="line" ${shaft}/><polygon class="end" points="${lined(end)}"/>`, `opacity="${clear.toFixed(2)}"`);
    };

    const circle = (axis) => {
        const wide = round * sight.pixel(centre);
        const way = ways[axis];
        const side = normal(crossed(way, Math.abs(way[1]) < 0.9 ? [0, 1, 0] : [1, 0, 0]));
        const other = crossed(way, side);
        const eye = sight.eye();
        const depth = dotted(minus(centre, eye), normal(minus(centre, eye)));
        const points = Array.from({ length: 73 }, (_, step) => {
            const turn = (step / 72) * 2 * Math.PI;
            const place = plus(plus(centre, side, Math.cos(turn) * wide), other, Math.sin(turn) * wide);
            return { spot: sight.project(place), near: dotted(minus(place, eye), normal(minus(centre, eye))) <= depth + wide * 0.02 };
        });
        // The half behind the object is drawn faintly, which is what makes a ring look round.
        const runs = (near) => points.slice(1).flatMap((point, step) => (point.near === near ? [`M${lined([points[step].spot])}L${lined([point.spot])}`] : [])).join("");
        const all = `M${lined(points.map((point) => point.spot))}`;
        return group(axis, `<path class="grab" d="${all}"/><path class="behind" d="${runs(false)}"/><path class="under" d="${runs(true)}"/><path class="line" d="${runs(true)}"/>`);
    };

    let drawn = names.map((_, axis) => (tools.chosen === "rotate" ? circle(axis) : straight(axis)));
    if (tools.chosen === "scale") {
        const half = 6 * unit;
        const square = `x="${hub[0] - half}" y="${hub[1] - half}" width="${half * 2}" height="${half * 2}" rx="${2 * unit}"`;
        drawn.push(group(null, `<rect class="grab" ${square}/><rect class="under" ${square}/><rect class="end" ${square}/>`));
    } else drawn.push(`<circle class="origin" cx="${hub[0]}" cy="${hub[1]}" r="${4.5 * unit}"/>`);

    return `<g class="handles ${tools.chosen} ${fresh ? "fresh" : ""}" style="transform-origin: ${hub[0]}px ${hub[1]}px">${trail(sight, centre, ways)}${drawn.join("")}</g>`;
}

// What a drag leaves behind it: the line an object is moving along, or the slice it has turned through.
function trail(sight, centre, ways) {
    if (!grip || grip.axis === null) return "";
    const name = axes[grip.axis];
    if (tools.chosen === "move") {
        const spots = [];
        for (let far = -12; far <= 12; far += 0.25) {
            const place = plus(centre, ways[grip.axis], far);
            if (sight.sees(place)) spots.push(sight.project(place));
        }
        return spots.length > 1 ? `<polyline class="rail ${name}" points="${lined(spots)}"/>` : "";
    }
    if (tools.chosen !== "rotate" || !grip.angle) return "";
    const wide = round * sight.pixel(centre);
    const steps = Math.min(120, Math.ceil(Math.abs(grip.angle) / 0.08) + 1);
    const rim = Array.from({ length: steps + 1 }, (_, step) => {
        const turn = (step / steps) * limit(grip.angle, -2 * Math.PI, 2 * Math.PI);
        return sight.project(plus(plus(centre, grip.from, Math.cos(turn) * wide), grip.side, Math.sin(turn) * wide));
    });
    return `<polygon class="slice ${name}" points="${lined([sight.project(centre), ...rim])}"/>`;
}

// What the label beside the object says while a handle is held.
function reading(object) {
    const value = object.values[grip.path];
    const unit = { "transform.position": " m", "transform.rotation": "°", "transform.scale": "×" }[grip.path];
    const single = grip.axis === null || (grip.path === "transform.scale" && even(value));
    const name = axes[grip.axis ?? 0];
    return `<span>${single ? "" : `<b class="${name}">${name.toUpperCase()}</b> `}${figure(value[grip.axis ?? 0])}${unit}</span>`;
}
