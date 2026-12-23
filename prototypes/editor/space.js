// Where things stand. A turn is three columns: where x, y and z point after it. A stance is a turn and a shift, and it takes a place
// on an object as it was when the page opened to where that place is now, so the marks on the picture and the clay room move alike.
// Places are in metres, x right, y up and z away. `normal` and `dotted` are in studio.js.

const radians = Math.PI / 180;
const plus = (one, other, share = 1) => one.map((part, axis) => part + other[axis] * share);
const minus = (one, other) => plus(one, other, -1);
const crossed = (one, other) => [one[1] * other[2] - one[2] * other[1], one[2] * other[0] - one[0] * other[2], one[0] * other[1] - one[1] * other[0]];

const level = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
const swung = (turn, way) => [0, 1, 2].map((part) => turn[0][part] * way[0] + turn[1][part] * way[1] + turn[2][part] * way[2]);
const joined = (one, other) => other.map((column) => swung(one, column));

// Undoes a turn, even one that stretches.
function undone(turn) {
    const rows = [crossed(turn[1], turn[2]), crossed(turn[2], turn[0]), crossed(turn[0], turn[1])];
    const size = dotted(turn[0], rows[0]) || 1e-9;
    return [0, 1, 2].map((column) => rows.map((row) => row[column] / size));
}

// A rotation's three angles as a turn: the roll about z first, then the pitch about x, then the heading about y. A positive pitch
// looks up and a positive heading looks right.
function turned([pitch, heading, roll]) {
    const [sinX, cosX] = [Math.sin(pitch * radians), Math.cos(pitch * radians)];
    const [sinY, cosY] = [Math.sin(heading * radians), Math.cos(heading * radians)];
    const [sinZ, cosZ] = [Math.sin(roll * radians), Math.cos(roll * radians)];
    const about = { x: [[1, 0, 0], [0, cosX, -sinX], [0, sinX, cosX]], y: [[cosY, 0, -sinY], [0, 1, 0], [sinY, 0, cosY]], z: [[cosZ, sinZ, 0], [-sinZ, cosZ, 0], [0, 0, 1]] };
    return joined(about.y, joined(about.x, about.z));
}

// The angles of a turn. Two sets of angles always describe the same one, so this gives the set nearest to the angles it had before,
// and a value that has passed 180 goes on counting.
function angles(turn, before) {
    const pitch = Math.asin(limit(turn[2][1], -1, 1)) / radians;
    const heading = Math.atan2(turn[2][0], turn[2][2]) / radians;
    const roll = Math.atan2(turn[0][1], turn[1][1]) / radians;
    const near = (set) => set.map((angle, axis) => angle + 360 * Math.round((before[axis] - angle) / 360));
    const sets = [near([pitch, heading, roll]), near([180 - pitch, heading + 180, roll + 180])];
    const off = (set) => set.reduce((sum, angle, axis) => sum + Math.abs(angle - before[axis]), 0);
    return off(sets[0]) <= off(sets[1]) ? sets[0] : sets[1];
}

// Turns a direction about an axis, clockwise as seen along it when `angle` is in radians.
const spun = (way, axis, angle) => plus(plus(way.map((part) => part * Math.cos(angle)), crossed(axis, way), Math.sin(angle)), axis, dotted(axis, way) * (1 - Math.cos(angle)));

// How everything stood when the page opened, which is how it stands in the picture.
const homes = new Map(objects.map((object) => [object, { ...object.values }]));

const above = (object) => {
    const index = objects.indexOf(object);
    return objects.slice(0, index).findLast((other) => other.depth < object.depth);
};
const beneath = (object) => {
    const index = objects.indexOf(object);
    const end = objects.findIndex((other, at) => at > index && other.depth <= object.depth);
    return objects.slice(index + 1, end < 0 ? objects.length : end);
};

const unmoved = { turn: level, shift: [0, 0, 0] };
const stood = (stance, place) => plus(swung(stance.turn, place), stance.shift);

// `anchor` says where an object's own point was at the start, in whichever room is asking. The picture's room and the scene's numbers
// don't agree on where things are, but they agree on how far they've moved.
function stance(object, anchor) {
    if (!object) return unmoved;
    const parent = stance(above(object), anchor);
    const [home, now] = [homes.get(object), object.values];
    const [position, rotation, scale] = ["transform.position", "transform.rotation", "transform.scale"];
    // This runs for every object at every frame of a movement, and nearly always for one that hasn't been touched.
    if ([position, rotation, scale].every((path) => home[path] === now[path] || same(home[path], now[path]))) return parent;

    const from = anchor(object);
    const sized = turned(now[rotation]).map((column, axis) => column.map((part) => (part * now[scale][axis]) / home[scale][axis]));
    const turn = joined(sized, undone(turned(home[rotation])));
    const shift = minus(plus(from, minus(now[position], home[position])), swung(turn, from));
    return { turn: joined(parent.turn, turn), shift: stood(parent, shift) };
}
