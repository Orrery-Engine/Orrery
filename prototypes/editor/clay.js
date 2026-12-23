// The room and what's in it as plain clay shapes, for the scene view. Everything is built where scene.js says it stands, in metres.
// A shape is a list of triangles. Each corner has a place, the way it faces, how pale its clay is, and what it is made of:
// 0 is clay, 1 burns, 2 is cloth, which is seen from both sides, and 3 is the floor, which has boards.

class Shape {
    corners = [];
    low = [Infinity, Infinity, Infinity];
    high = [-Infinity, -Infinity, -Infinity];

    // Where what's added next is put: a turn, and the place it turns about.
    turn = level;
    about = [0, 0, 0];

    corner(place, way, pale, stuff = 0) {
        const at = plus(swung(this.turn, minus(place, this.about)), this.about);
        this.corners.push(...at, ...swung(this.turn, way), pale, stuff);
        for (let axis = 0; axis < 3; axis++) {
            this.low[axis] = Math.min(this.low[axis], at[axis]);
            this.high[axis] = Math.max(this.high[axis], at[axis]);
        }
    }

    leaning(angles, about, build) {
        [this.turn, this.about] = [turned(angles), about];
        build(this);
        [this.turn, this.about] = [level, [0, 0, 0]];
        return this;
    }

    // A box whose edges are rounded off a little, so they catch the light the way a real thing's do.
    box([left, bottom, near], [right, top, far], pale = 0.6, edge = 0.008) {
        const low = [left, bottom, near];
        const high = [right, top, far];
        const soft = Math.min(edge, ...high.map((side, axis) => (side - low[axis]) / 2.01));
        // The corner of one face. The face looks along `axis`, and the corner is on the side each of `signs` says.
        const spot = (axis, signs) => ({
            place: signs.map((sign, other) => (sign > 0 ? high[other] : low[other]) - (other === axis ? 0 : sign * soft)),
            way: signs.map((sign, other) => (other === axis ? sign : 0)),
        });
        const three = (...spots) => spots.forEach(({ place, way }) => this.corner(place, way, pale));
        const four = (one, two, third, last) => (three(one, two, third), three(one, third, last));

        for (let axis = 0; axis < 3; axis++) {
            const [next, last] = [(axis + 1) % 3, (axis + 2) % 3];
            for (const side of [-1, 1]) {
                const signs = (one, two) => Object.assign([0, 0, 0], { [axis]: side, [next]: one, [last]: two });
                four(spot(axis, signs(-1, -1)), spot(axis, signs(1, -1)), spot(axis, signs(1, 1)), spot(axis, signs(-1, 1)));
                // The strip between this face and the next one round.
                for (const other of [-1, 1]) {
                    const run = (end) => Object.assign([0, 0, 0], { [axis]: side, [next]: other, [last]: end });
                    four(spot(axis, run(-1)), spot(next, run(-1)), spot(next, run(1)), spot(axis, run(1)));
                }
            }
        }
        for (const across of [-1, 1]) for (const up of [-1, 1]) for (const away of [-1, 1]) three(...[0, 1, 2].map((axis) => spot(axis, [across, up, away])));
        return this;
    }

    // A round thing: `profile` is a list of how wide it is at each height, from the bottom.
    round([x, y, z], profile, pale = 0.8, stuff = 0, sides = 18) {
        const slopes = profile.map((_, index) => {
            const [before, after] = [profile[Math.max(0, index - 1)], profile[Math.min(profile.length - 1, index + 1)]];
            const [wide, tall] = [after[0] - before[0], after[1] - before[1]];
            const long = Math.hypot(wide, tall) || 1;
            return [tall / long, -wide / long];
        });
        const spot = (index, side) => {
            const turn = (side / sides) * 2 * Math.PI;
            const [wide, high] = profile[index];
            const [out, up] = slopes[index];
            this.corner([x + Math.cos(turn) * wide, y + high, z + Math.sin(turn) * wide], [Math.cos(turn) * out, up, Math.sin(turn) * out], pale, stuff);
        };
        for (let index = 0; index + 1 < profile.length; index++) for (let side = 0; side < sides; side++) for (const [up, on] of [[0, 0], [0, 1], [1, 1], [0, 0], [1, 1], [1, 0]]) spot(index + up, side + on);
        return this;
    }

    // A sheet of cloth or ribbon: `where` turns two numbers from 0 to 1 into a place.
    sheet(where, across, down, pale) {
        const small = 0.002;
        const spot = (one, two) => {
            const [x, y] = [one / across, two / down];
            const way = crossed(minus(where(x, y + small), where(x, y - small)), minus(where(x + small, y), where(x - small, y)));
            this.corner(where(x, y), normal(way), pale, 2);
        };
        for (let one = 0; one < across; one++) for (let two = 0; two < down; two++) for (const [on, along] of [[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]]) spot(one + on, two + along);
        return this;
    }

    candle(x, y, z, high, wide = 0.022) {
        const soft = 0.006;
        this.round([x, y, z], [[wide * 1.25, 0], [wide * 1.1, 0.01], [wide, 0.03], [wide, high - soft], [wide - soft, high], [0, high - 0.004]], 0.86);
        this.round([x, y + high, z], [[0.002, 0], [0.002, 0.012]], 0.2, 0, 5);
        return this.round([x, y + high + 0.008, z], [[0.001, 0], [0.007, 0.008], [0.0085, 0.017], [0.006, 0.032], [0.002, 0.048], [0, 0.056]], 1, 1, 10);
    }
}

// The inside of the room, taken from where scene.js puts its walls. It has no ceiling, and a wall between the eye and the room fades.
const walls = { left: -2.2, right: 2.4, near: -0.9, far: 4.9, high: 2.7, thick: 0.12 };

// The candles, as x, height above what they stand on, and z.
const tableCandles = [[-0.44, 0.09, 3.14], [-0.36, 0.15, 3.24], [-0.22, 0.13, 3.3], [-0.16, 0.14, 3.2], [-0.05, 0.19, 3.33], [0.06, 0.09, 3.16], [0.13, 0.23, 3.34], [0.23, 0.12, 3.22]];
const floorCandles = [[-1.62, 0.2, 1.26], [-1.8, 0.15, 1.52], [-1.68, 0.27, 1.95], [-1.86, 0.13, 2.75], [-1.74, 0.17, 3.12]];
const sillCandles = [[-2.12, 0.14, 1.35], [-2.13, 0.1, 2.92], [-2.11, 0.16, 3.12]];

// A shape is worked out the first time it's asked for and kept.
const shaped = (build) => {
    let shape;
    return () => {
        if (!shape) build((shape = new Shape()));
        return shape;
    };
};

// Each object's parts. `wall` is the wall a part belongs to, and `swing` moves a part by one of its object's own values.
const clay = {
    House: [
        { wall: "left", shape: shaped((it) => {
            const { left, near, far, high, thick } = walls;
            it.box([left - thick, -0.1, near - thick], [left, 0.9, far + thick], 0.62, 0.004).box([left - thick, 2.1, near - thick], [left, high, far + thick], 0.62, 0.004);
            it.box([left - thick, 0.89, near - thick], [left, 2.11, 1], 0.62, 0.004).box([left - thick, 0.89, 3.5], [left, 2.11, far + thick], 0.62, 0.004);
            it.box([left, 0, near], [left + 0.025, 0.13, far], 0.7, 0.008);
        }) },
        { wall: "right", shape: shaped((it) => it.box([walls.right, -0.1, walls.near - walls.thick], [walls.right + walls.thick, walls.high, walls.far + walls.thick], 0.62, 0.004).box([walls.right - 0.025, 0, walls.near], [walls.right, 0.13, walls.far], 0.7)) },
        { wall: "near", shape: shaped((it) => it.box([walls.left, -0.1, walls.near - walls.thick], [walls.right, walls.high, walls.near], 0.62, 0.004).box([walls.left, 0, walls.near], [walls.right, 0.13, walls.near + 0.025], 0.7)) },
    ],
    Floor: [{ shape: shaped((it) => {
        const { left, right, near, far } = walls;
        it.box([left, -0.1, near], [right, -0.001, far], 0.5, 0.002);
        for (const [x, z] of [[left, near], [right, near], [right, far], [left, near], [right, far], [left, far]]) it.corner([x, 0, z], [0, 1, 0], 0.5, 3);
    }) }],
    "Back wall": [{ wall: "far", shape: shaped((it) => {
        const { left, right, far, high, thick } = walls;
        it.box([left, -0.1, far], [-0.45, high, far + thick], 0.62, 0.004).box([0.65, -0.1, far], [right, high, far + thick], 0.62, 0.004).box([-0.46, 2.1, far], [0.66, high, far + thick], 0.62, 0.004);
        it.box([left, 0, far - 0.025], [-0.53, 0.13, far], 0.7).box([0.73, 0, far - 0.025], [right, 0.13, far], 0.7);
    }) }],
    Door: [
        { wall: "far", shape: shaped((it) => it.box([-0.53, 0, 4.87], [-0.41, 2.14, 5.05], 0.74).box([0.61, 0, 4.87], [0.73, 2.14, 5.05], 0.74).box([-0.53, 2.06, 4.86], [0.73, 2.2, 5.06], 0.76)) },
        // The door itself, hung on the left. It opens into the hall by its script's own angle.
        { wall: "far", swing: (object) => ({ about: [-0.41, 0, 5], turn: turned([0, -(object.values["script.openAngle"] ?? 0), 0]) }), shape: shaped((it) => {
            it.box([-0.41, 0.01, 4.98], [0.61, 2.05, 5.02], 0.66);
            for (const [low, high] of [[0.2, 0.85], [1.05, 1.9]]) for (const [left, right] of [[-0.29, 0.05], [0.15, 0.49]]) it.box([left, low, 4.965], [right, high, 5.035], 0.72, 0.012);
            it.round([0.54, 0.96, 5.05], [[0, -0.03], [0.022, -0.02], [0.03, 0], [0.022, 0.02], [0, 0.03]], 0.4);
        }) },
    ],
    Window: [{ wall: "left", shape: shaped((it) => {
        const { left, thick } = walls;
        it.box([left - thick, 0.84, 0.9], [left + 0.14, 0.9, 3.6], 0.76);
        it.box([left - thick, 2.08, 0.92], [left + 0.03, 2.18, 3.58], 0.74).box([left - thick, 0.88, 0.92], [left + 0.03, 2.1, 1.02], 0.74).box([left - thick, 0.88, 3.48], [left + 0.03, 2.1, 3.58], 0.74);
        it.box([left - 0.08, 0.88, 2.22], [left - 0.04, 2.1, 2.28], 0.74);
        for (const [x, high, z] of sillCandles) it.candle(x, 0.9, z, high, 0.019);
    }) }],
    Boards: [{ wall: "left", shape: shaped((it) => {
        for (const [high, tilt, from, to, deep] of [[1.96, -3.5, 0.82, 3.66, 0], [1.68, 2.6, 0.9, 3.7, 0.022], [1.5, -5, 0.8, 3.62, 0.044], [1.24, 3.2, 0.86, 3.72, 0], [1.02, -4.4, 0.84, 3.6, 0.022]]) {
            it.leaning([tilt, 0, 0], [0, high, 2.25], () => it.box([-2.165 + deep, high - 0.075, from], [-2.143 + deep, high + 0.075, to], 0.58, 0.005));
        }
    }) }],
    "Ceiling beam": [{ shape: shaped((it) => it.box([walls.left, 2.52, 2.81], [walls.right, 2.72, 2.99], 0.52, 0.015)) }],
    "Broken plaster": [{ wall: "left", shape: shaped((it) => {
        // The bricks behind the plaster, showing where it has come away.
        const rows = [[3.86, 4.06], [3.78, 4.14], [3.72, 4.2], [3.7, 4.18], [3.74, 4.12], [3.8, 4.06], [3.84, 3.98]];
        rows.forEach(([from, to], row) => {
            for (let z = 3.6 + (row % 2) * 0.11; z < 4.3; z += 0.22) {
                const [start, end] = [Math.max(from, z), Math.min(to, z + 0.208)];
                if (end - start > 0.03) it.box([-2.21, 0.17 + row * 0.077, start], [-2.176 - (row % 3) * 0.004, 0.17 + row * 0.077 + 0.065, end], 0.44, 0.006);
            }
        });
    }) }],
    Table: [{ shape: shaped((it) => {
        for (const plank of [0, 1, 2, 3]) it.box([-0.62 + plank * 0.25, 0.755, 1.05], [-0.374 + plank * 0.25, 0.8, 3.45], 0.6, 0.006);
        it.box([-0.55, 0.66, 1.13], [0.31, 0.756, 3.37], 0.54);
        for (const x of [-0.58, 0.26]) for (const z of [1.1, 3.32]) it.box([x, 0, z], [x + 0.08, 0.756, z + 0.08], 0.56, 0.012);
    }) }],
    Sheet: [{ shape: shaped((it) => {
        // Laid along the table and hanging over both sides, with a crease wherever it has been pushed.
        const half = 0.512;
        it.sheet((x, y) => {
            const long = 1.16 + y * 1.86;
            const hang = 0.27 + 0.035 * Math.sin(y * 9 + 1) + 0.02 * Math.sin(y * 23);
            const run = (x * 2 - 1) * (half + hang);
            const over = Math.max(0, Math.abs(run) - half + 0.03);
            const side = Math.sign(run) || 1;
            const crease = 0.011 * Math.sin(y * 31 + x * 5) + 0.009 * Math.sin(y * 17 - x * 9 + 2) + 0.006 * Math.sin(y * 53 + x * 14);
            if (!over) return [-0.12 + run, 0.817 + Math.max(0, crease) * 1.5, long + 0.02 * Math.sin(x * 7)];
            // It turns the table's edge on a small curve, then falls in folds that deepen toward the hem.
            const bend = 0.045;
            const turn = Math.min(Math.PI / 2, over / bend);
            const fall = Math.max(0, over - (bend * Math.PI) / 2);
            const fold = (0.02 + 0.075 * fall) * (Math.sin(y * 38 + side) + 0.5 * Math.sin(y * 71 + side * 2)) * Math.min(1, fall * 9);
            return [-0.12 + side * (half - 0.03 + Math.sin(turn) * bend + fall * 0.08 + fold * 0.55 + 0.012 * Math.min(1, fall * 9)), 0.817 - (1 - Math.cos(turn)) * bend - fall + Math.max(0, crease) * 1.5 * (1 - Math.min(1, turn)), long + 0.02 * Math.sin(x * 7)];
        }, 72, 150, 0.84);
    }) }],
    Candles: [{ shape: shaped((it) => tableCandles.forEach(([x, high, z]) => it.candle(x, 0.8, z, high))) }],
    Lamp: [{ shape: shaped((it) => it.round([-0.42, 0.98, 1.22], Array.from({ length: 13 }, (_, step) => [0.042 * Math.sin((step / 12) * Math.PI), -0.042 * Math.cos((step / 12) * Math.PI)]), 1, 1, 24)) }],
    "Floor candles": [{ shape: shaped((it) => floorCandles.forEach(([x, high, z]) => it.candle(x, 0, z, high, 0.03))) }],
    Ribbon: [{ shape: shaped((it) => {
        const spine = (part) => {
            const turn = part * 9.2;
            return [-0.95 + 0.2 * Math.sin(turn * 0.62 + 0.4) + 0.07 * Math.sin(turn * 1.9), 0.012 + 0.03 * Math.sin(turn * 1.3) ** 2, 2.02 + 0.2 * Math.cos(turn * 0.47) + 0.08 * Math.sin(turn * 1.35)];
        };
        it.sheet((x, y) => {
            const at = spine(y);
            const ahead = normal(minus(spine(y + 0.004), spine(y - 0.004)));
            const lean = 0.7 * Math.sin(y * 12);
            const side = plus(normal(crossed([0, 1, 0], ahead)).map((part) => part * Math.cos(lean)), [0, 1, 0], Math.abs(Math.sin(lean)) * (x - 0.5) * 2 * Math.sign(x - 0.5));
            return plus(at, side, (x - 0.5) * 0.06);
        }, 4, 150, 0.4);
    }) }],
    Moon: [{ shape: shaped((it) => it.round([-14, 9, 6], Array.from({ length: 17 }, (_, step) => [0.4 * Math.sin((step / 16) * Math.PI), -0.4 * Math.cos((step / 16) * Math.PI)]), 1, 1, 64)) }],
    // Where the player stands.
    Player: [{ shape: shaped((it) => it.round([0.2, 0, 0.3], [[0.17, 0], [0.17, 0.01], [0.163, 0.016], [0.137, 0.016], [0.13, 0.01], [0.13, 0.002]], 0.8, 0, 48)) }],
    Camera: [{ shape: shaped((it) => it.box([-0.06, 1.55, -0.24], [0.06, 1.69, -0.02], 0.5, 0.016).round([0, 1.735, -0.18], [[0, -0.045], [0.045, -0.045], [0.052, -0.036], [0.052, 0.036], [0.045, 0.045], [0, 0.045]], 0.46).leaning([-90, 0, 0], [0, 1.62, -0.02], () => it.round([0, 1.62, -0.02], [[0.03, -0.01], [0.03, 0.02], [0.05, 0.075], [0.046, 0.08], [0, 0.06]], 0.36))) }],
    Revolver: [{ shape: shaped((it) => {
        it.box([0.385, 1.375, 0.68], [0.415, 1.4, 0.94], 0.34, 0.01).box([0.39, 1.352, 0.72], [0.41, 1.372, 0.9], 0.34, 0.008).box([0.382, 1.335, 0.62], [0.418, 1.41, 0.72], 0.34, 0.01);
        it.leaning([-90, 0, 0], [0.4, 1.368, 0.665], () => it.round([0.4, 1.368, 0.665], [[0, -0.032], [0.026, -0.032], [0.03, -0.026], [0.03, 0.026], [0.026, 0.032], [0, 0.032]], 0.42));
        it.leaning([24, 0, 0], [0.4, 1.34, 0.62], () => it.box([0.384, 1.22, 0.58], [0.416, 1.36, 0.632], 0.46, 0.014));
    }) }],
};

// Where an object's own point is in the scene view. The revolver's position is written from the camera, so it uses its middle.
const middles = { Revolver: [0.4, 1.365, 0.76] };
const footing = (object) => middles[object.name] ?? homes.get(object)["transform.position"];
