// The small room that materials and lights are pictured in. A material is worn by a ball under one lamp, up and to the left. A light
// is hung over the same floor with that lamp out, and what's seen is the pool it throws, from a little higher up. The floor and the
// wall are the same for all of them, so they belong together in a row.
//
// Each picture is worked out a pixel at a time and kept, since the next place that needs it wants the same one.

const studio = {
    // Where the camera stands, which way it looks, and how much it sees, as a slope from the middle of the picture.
    ball: { eye: [0, 0.75, 5], ahead: normal([0, -0.168, -1]), tall: 0.265 },
    pool: { eye: [0, 2.3, 4.4], ahead: normal([0, -0.66, -1]), tall: 0.3 },
    floor: -1,
    wall: -2.4,
    lamp: normal([-0.7, 0.68, 0.46]),
    // A cold strip behind on the right, which picks the ball out of the dark.
    edge: normal([0.93, 0.25, -0.3]),
    // How far the edge of the ball's shadow is spread.
    soft: 0.55,
};

// These run several times for every pixel, so they are written out by part. Math.hypot alone took a third of the time.
function normal([x, y, z]) {
    const long = Math.sqrt(x * x + y * y + z * z);
    return [x / long, y / long, z / long];
}
const dotted = (one, other) => one[0] * other[0] + one[1] * other[1] + one[2] * other[2];
const limit = (value, least = 0, most = 1) => Math.min(most, Math.max(least, value));
const blend = (one, other, share) => one + (other - one) * share;
const smooth = (from, to, value) => {
    const share = limit((value - from) / (to - from));
    return share * share * (3 - 2 * share);
};

// A number from 0 to 1 that always comes out the same for the same place.
function chance(x, y) {
    let mixed = Math.imul(Math.floor(x) | 0, 374761393) + Math.imul(Math.floor(y) | 0, 668265263);
    mixed = Math.imul(mixed ^ (mixed >>> 13), 1274126177);
    return ((mixed ^ (mixed >>> 16)) >>> 0) / 4294967296;
}

// Those numbers with smooth slopes between them, and then three sizes of that on top of each other.
function rough(x, y) {
    const left = Math.floor(x);
    const top = Math.floor(y);
    const across = (x - left) * (x - left) * (3 - 2 * (x - left));
    const down = (y - top) * (y - top) * (3 - 2 * (y - top));
    return blend(blend(chance(left, top), chance(left + 1, top), across), blend(chance(left, top + 1), chance(left + 1, top + 1), across), down);
}
const cloudy = (x, y) => rough(x, y) * 0.55 + rough(x * 2.1 + 7, y * 2.1) * 0.29 + rough(x * 4.3, y * 4.3 + 3) * 0.16;

// How near a place is to the closest gap between tiles, where `x` and `y` count tiles. 0 is in the gap, 1 is well inside.
const inset = (x, y, gapX, gapY) => Math.min(smooth(0, gapX, 0.5 - Math.abs(x - Math.floor(x) - 0.5)), smooth(0, gapY, 0.5 - Math.abs(y - Math.floor(y) - 0.5)));

// What each material is like at a place on the ball. `x` goes round it and `y` up it, both in ball radiuses. `skin` gives the
// colour as red, green and blue before the light falls on it, then the height, which makes the bumps. `shine` is how rough the
// surface is, `metal` whether it takes its light only by reflection, and `glow` how much light passes through it.
const materials = {
    "Brick": { shine: 0.92, skin(x, y) {
        const row = y * 3.4 + 0.4;
        const along = x * 1.65 + (Math.floor(row) % 2) * 0.5 + 0.2;
        const inside = inset(along, row, 0.07, 0.14);
        const own = chance(along, row);
        const wear = cloudy(x * 9, y * 9);
        const tone = (0.7 + own * 0.5) * (0.72 + wear * 0.5);
        return [blend(0.2, 0.36 * tone, inside), blend(0.165, 0.17 * tone, inside), blend(0.125, 0.09 * tone, inside), inside * 0.05 + wear * 0.02];
    } },
    "Red satin": { shine: 0.34, sheen: 0.5, skin(x, y) {
        const folds = Math.sin(x * 3.1 + y * 2.3 + rough(x * 1.6, y * 1.6) * 3) * 0.035;
        const thread = Math.sin((y + x * 0.08) * 190) * 0.00025;
        return [0.42, 0.012, 0.016, folds + thread];
    } },
    "Floor planks": { shine: 0.46, skin(x, y) {
        const row = x * 2.5 + 0.35;
        const board = Math.floor(row);
        const along = y * 0.55 + chance(board, 3) * 5;
        const inside = inset(row, along, 0.035, 0.012);
        const grain = rough(row * 16 + rough(y * 2, board) * 3, y * 1.5 + board * 9) * 0.6 + rough(row * 42, y * 3) * 0.4;
        const tone = (0.72 + chance(board, Math.floor(along)) * 0.6) * (0.55 + grain * 0.75) * blend(0.12, 1, inside);
        return [0.23 * tone, 0.115 * tone, 0.057 * tone, inside * 0.035 + grain * 0.008];
    } },
    "Gunmetal": { shine: 0.27, metal: true, skin(x, y) {
        const scratch = smooth(0.93, 1, rough(x * 3 + y * 40, y * 2 - x * 3)) * 0.12;
        const worn = cloudy(x * 3, y * 3) * 0.08;
        return [0.3 + scratch + worn, 0.32 + scratch + worn, 0.36 + scratch + worn, rough(x * 60, y * 60) * 0.0008];
    } },
    "Wallpaper": { shine: 0.78, skin(x, y) {
        // A stem that sways up each strip of paper, with a leaf to one side and then the other.
        const strip = x * 1.9 + 0.5;
        const sway = Math.sin(y * 5.2 + Math.floor(strip)) * 0.09;
        const across = strip - Math.floor(strip) - 0.5 - sway;
        const step = y * 3.3 + Math.floor(strip) * 0.5;
        const side = Math.floor(step) % 2 ? 1 : -1;
        const leafX = across * side - 0.17;
        const leafY = step - Math.floor(step) - 0.5 - leafX * 0.9;
        const leaf = 1 - smooth(0.7, 1, Math.hypot(leafX / 0.16, leafY / 0.2));
        const stem = 1 - smooth(0.012, 0.03, Math.abs(across));
        const print = Math.max(leaf, stem) * (0.65 + rough(x * 24, y * 24) * 0.35);
        const age = 0.65 + cloudy(x * 2.2, y * 2.2) * 0.65;
        return [0.31 * age * (1 - print * 0.68), 0.2 * age * (1 - print * 0.6), 0.075 * age * (1 - print * 0.45), print * 0.004 + rough(x * 30, y * 30) * 0.002];
    } },
    "Candle wax": { shine: 0.38, glow: 0.6, skin(x, y) {
        return [0.86, 0.72, 0.48, cloudy(x * 2.4, y * 1.3) * 0.045];
    } },
    "Woven linen": { shine: 0.96, sheen: 0.25, skin(x, y) {
        const [warp, weft] = [x * 23, y * 23];
        const over = (Math.floor(warp) + Math.floor(weft)) % 2;
        const thread = over ? Math.sin((warp - Math.floor(warp)) * Math.PI) : Math.sin((weft - Math.floor(weft)) * Math.PI);
        const slub = 0.82 + rough(x * 3, y * 60) * 0.12 + rough(x * 60, y * 3) * 0.12;
        const tone = slub * (0.6 + thread * 0.4);
        return [0.68 * tone, 0.55 * tone, 0.37 * tone, thread * 0.012 + cloudy(x * 1.6, y * 1.6) * 0.07];
    } },
    "Old plaster": { shine: 0.88, skin(x, y) {
        // Cracks run where two slow noises meet, and here and there a flake has come away.
        const drift = rough(x * 5, y * 5) * 0.12;
        const crack = 1 - smooth(0.004, 0.022, Math.abs(cloudy(x * 1.5 + 4, y * 1.5) - 0.5 + drift - 0.06));
        const flake = smooth(0.61, 0.635, cloudy(x * 1.9 + 20, y * 1.9 + 2));
        const stain = 0.75 + cloudy(x * 2.6, y * 1.4) * 0.45;
        const tone = stain * (1 - crack * 0.75);
        return [blend(0.5, 0.25, flake) * tone, blend(0.4, 0.17, flake) * tone, blend(0.25, 0.1, flake) * tone, -crack * 0.03 - flake * 0.045 + rough(x * 22, y * 22) * 0.005];
    } },
    "Painted wood": { shine: 0.5, skin(x, y) {
        const grain = rough(x * 26, y * 1.6) * 0.6 + rough(x * 70, y * 3) * 0.4;
        const chip = smooth(0.6, 0.625, cloudy(x * 4.6 + 2, y * 1.7 + 11) + grain * 0.07);
        const tone = 0.86 + grain * 0.2;
        return [blend(0.56 * tone, 0.12 * tone, chip), blend(0.49 * tone, 0.062 * tone, chip), blend(0.36 * tone, 0.03 * tone, chip), -chip * 0.03 + grain * 0.006];
    } },
};

// What a shiny surface sees when it looks one way: the lamp, the cold strip and the dim room. The rougher it is, the
// more the lamp spreads and the fainter it gets.
function seen(way, blur) {
    const wide = 0.02 + blur * blur * 0.7;
    const lamp = Math.exp((dotted(way, studio.lamp) - 1) / wide) * (0.09 / wide);
    const edge = Math.exp((dotted(way, studio.edge) - 1) / (wide * 0.5 + 0.03)) * 0.35;
    const room = 0.05 + 0.16 * smooth(-0.3, 1, way[1]);
    return [lamp * 1 + edge * 0.6 + room, lamp * 0.94 + edge * 0.78 + room, lamp * 0.85 + edge + room * 1.06];
}

function ball(material, point, way) {
    const { shine, metal, glow = 0, sheen = 0 } = material;
    const round = Math.atan2(point[0], point[2]);
    const up = Math.asin(limit(point[1], -1, 1));
    const step = 0.006;
    const [red, green, blue, height] = material.skin(round, up);

    // The bumps tip the surface toward wherever they fall away.
    const east = normal([point[2], 0, -point[0]]);
    const north = [point[1] * -Math.sin(round), Math.cos(up), point[1] * -Math.cos(round)];
    const tipX = (material.skin(round + step, up)[3] - height) / step;
    const tipY = (material.skin(round, up + step)[3] - height) / step;
    const facing = normal([point[0] - east[0] * tipX - north[0] * tipY, point[1] - east[1] * tipX - north[1] * tipY, point[2] - east[2] * tipX - north[2] * tipY]);

    const lit = dotted(facing, studio.lamp);
    const falls = limit((lit + glow) / (1 + glow)) ** 1.25 * 1.55;
    const above = 0.05 + 0.045 * facing[1];
    const back = Math.max(0, dotted(facing, studio.edge)) * 0.16;
    // Close to the floor the room is darker.
    const close = 0.4 + 0.6 * smooth(-1, 0.25, point[1]);

    const turned = dotted(way, facing);
    const mirror = seen([way[0] - 2 * turned * facing[0], way[1] - 2 * turned * facing[1], way[2] - 2 * turned * facing[2]], shine);
    const glance = (1 - limit(-turned)) ** 5;
    const gleam = metal ? 1 : (0.04 + glance * 0.5 * (1 - shine)) * 1.6;
    const fuzz = sheen * (1 - limit(-turned)) ** 3 * (0.25 + limit(lit));

    return [red, green, blue].map((colour, part) => {
        const soft = metal ? 0 : colour * (falls * [1, 0.94, 0.85][part] + above + back * [0.6, 0.8, 1.1][part] + glow * 0.12);
        return (soft + mirror[part] * gleam * (metal ? colour * 2.4 : 1) + fuzz * colour) * close;
    });
}

// How much of the lamp reaches a place on the floor or the wall, past the ball.
function shadow(point) {
    const along = -dotted(point, studio.lamp);
    if (along > 0) return 1;
    const { lamp } = studio;
    const off = Math.sqrt((point[0] + along * lamp[0]) ** 2 + (point[1] + along * lamp[1]) ** 2 + (point[2] + along * lamp[2]) ** 2);
    return smooth(1 - studio.soft * 0.5, 1 + studio.soft * 0.6, off);
}

// The floor runs up into the wall in a curve, so no line shows where they meet. This is where a way out from the camera ends.
function room(eye, way) {
    const { floor, wall } = studio;
    const down = way[1] < 0 ? (floor - eye[1]) / way[1] : Infinity;
    const back = (wall - eye[2]) / way[2];
    const far = Math.min(down, back);
    const point = [eye[0] + way[0] * far, eye[1] + way[1] * far, eye[2] + way[2] * far];
    const bend = smooth(-0.9, 0.9, (point[1] - floor) - (point[2] - wall));
    return { point, facing: normal([0, 1 - bend, bend]) };
}

// The room behind a ball, bright enough round it to show where it stands and dark by the picture's edge. In light mode the same room is
// papered white.
function behind(eye, way, pale) {
    const { point, facing } = room(eye, way);
    const near = 1 / (1 + (point[0] + 0.5) ** 2 * 0.3 + (point[2] - 0.2) ** 2 * 0.16);
    const lamp = near * limit(dotted(facing, studio.lamp)) * shadow(point);
    const lit = pale ? 0.42 + 1.5 * lamp : 0.0035 + 0.024 * lamp;
    // The ball keeps the last of the light from the floor it touches.
    const touch = point[1] < studio.floor + 0.01 ? blend(pale ? 0.25 : 0, 1, smooth(0.05, 0.75, Math.hypot(point[0], point[2]))) : 1;
    return [lit * touch, lit * 0.985 * touch, lit * 0.98 * touch];
}

// What a light throws on the empty floor. Through boards it falls in slanted bars, and out of a lantern in a round with an edge.
function thrown(light, eye, way) {
    const { point, facing } = room(eye, way);
    const to = light.place.map((part, axis) => part - point[axis]);
    const far = Math.sqrt(dotted(to, to));
    const strength = shine({ values: { "light.colour": light.colour, "light.lumens": light.lumens } })["--power"] * 2.3;
    // The wall is a darker stuff than the floor, or it would take the eye off the pool.
    let falls = (limit(dotted(to, facing) / far) / (0.12 + far ** 3)) * strength * (1 - facing[2] * 0.6);

    if (light.shape === "cone") {
        const off = Math.hypot(point[0] - light.place[0], point[2] - light.place[2]) / (light.place[1] - point[1]);
        falls = falls * 13 * (1 - smooth(0.36, 0.47, off)) * (point[1] > studio.floor + 0.6 ? 0 : 1) + falls * 0.1;
    }
    if (light.shape === "boards") {
        // Where the ray crossed the boarded window on its way here. The moon is too far off to be any weaker for the distance.
        const share = (-1.75 - point[0]) / to[0];
        const [high, deep] = [point[1] + to[1] * share, point[2] + to[2] * share];
        const slat = high * 4.6 + deep * 0.5;
        const gap = smooth(0.34, 0.46, Math.abs(slat - Math.floor(slat) - 0.5) * 2);
        const pane = smooth(-0.75, -0.65, deep) * (1 - smooth(0.95, 1.05, deep)) * smooth(-0.5, -0.44, high) * (1 - smooth(0.5, 0.56, high));
        falls = strength * (1.1 * gap * pane + 0.002);
    }
    const grain = 0.94 + 0.12 * rough(point[0] * 26, point[2] * 26);
    return light.colour.map((part) => 0.003 + falls * grain * part ** 2.6);
}

// How light becomes what a screen shows, looked up and not worked out for every pixel. The steps are finer in the dark, where the eye
// would see them.
const film = Uint8ClampedArray.from({ length: 4096 }, (_, step) => 255 * (1 - Math.exp(-6 * (step / 4095) ** 2)) ** 0.4545);
const developed = (light) => film[Math.min(4095, (Math.sqrt(Math.max(0, light) / 4) * 4095 + 0.5) | 0)];

// Draws one picture onto `canvas`. It stops after every few rows, so a long one can be spread over many frames.
// A ball is drawn twice, in the dark room and under it in the pale one, and content.css shows the half that goes with the frame. Nearly
// all of the work is in the ball itself, which is the same in both.
function* expose(asset, canvas) {
    const material = materials[asset.name];
    const width = canvas.width;
    const height = material ? canvas.height / 2 : canvas.height;
    const context = canvas.getContext("2d");
    const { eye, ahead, tall } = material ? studio.ball : studio.pool;
    const over = [0, -ahead[2], ahead[1]];
    const rows = 4;

    for (let top = 0; top < height; top += rows) {
        const pixels = context.createImageData(width, Math.min(rows, height - top));
        const paler = material && context.createImageData(pixels);
        for (let index = 0; index < pixels.width * pixels.height; index++) {
            const across = (((index % width) + 0.5) * 2 - width) / height * tall;
            const upward = (1 - ((top + Math.floor(index / width) + 0.5) * 2) / height) * tall;
            const way = normal([across, ahead[1] + over[1] * upward, ahead[2] + over[2] * upward]);

            const put = (into, colour) => {
                for (let part = 0; part < 3; part++) into.data[index * 4 + part] = developed(colour[part]);
                into.data[index * 4 + 3] = 255;
            };
            if (!material) {
                put(pixels, thrown(asset, eye, way));
                continue;
            }

            // Where the way out from the camera passes the ball, and how much of this pixel the ball's edge covers.
            const middle = -dotted(eye, way);
            const off = Math.sqrt(dotted(eye, eye) - middle * middle);
            const covers = limit(((1 - off) * height) / (2 * tall * middle) + 0.5);
            let worn = [0, 0, 0];
            if (covers) {
                const near = middle - Math.sqrt(Math.max(0, 1 - off * off));
                worn = ball(material, normal([eye[0] + way[0] * near, eye[1] + way[1] * near, eye[2] + way[2] * near]), way);
            }
            for (const into of [pixels, paler]) put(into, covers === 1 ? worn : behind(eye, way, into === paler).map((part, axis) => blend(part, worn[axis], covers)));
        }
        context.putImageData(pixels, 0, top);
        if (paler) context.putImageData(paler, 0, height + top);
        yield;
    }
}

// The pictures being drawn and the ones that are finished, by name and size. `wanted` is the canvases waiting for each.
const prints = new Map();
let queue = [];

// Fills every canvas in `root` that asks for a picture. They are drawn while the page has nothing better to do, the latest asked for
// first, so the opening and a press on a card are never held up by them.
function develop(root) {
    const asked = [];
    for (const canvas of root.querySelectorAll("canvas[data-expose]")) {
        const name = canvas.dataset.expose;
        const key = `${name} ${canvas.width}`;
        if (!prints.has(key)) {
            const print = { canvas: Object.assign(document.createElement("canvas"), { width: canvas.width, height: canvas.height }), wanted: new Set() };
            print.drawing = expose(assets.find((asset) => asset.name === name), print.canvas);
            prints.set(key, print);
        }
        const print = prints.get(key);
        print.wanted.add(canvas);
        if (print.done) hang(print);
        else asked.push(print);
        // A larger one starts out as the card's picture and sharpens.
        const card = prints.get(`${name} 288`);
        if (!print.done && card?.done) show(canvas, card.canvas);
    }
    if (!queue.length && asked.length) requestIdleCallback(draw, { timeout: 60 });
    queue = [...new Set([...asked, ...queue])];
}

function show(canvas, picture) {
    canvas.getContext("2d").drawImage(picture, 0, 0, canvas.width, canvas.height);
    canvas.classList.add("developed");
}

function hang(print) {
    for (const canvas of print.wanted) {
        show(canvas, print.canvas);
        canvas.removeAttribute("data-expose");
    }
    print.wanted.clear();
}

function draw(idle) {
    // A page that is never idle still gives up a few milliseconds now and then.
    const until = performance.now() + Math.max(5, idle.timeRemaining());
    while (queue.length && performance.now() < until) {
        const [print] = queue;
        if (!print.drawing.next().done) continue;
        print.done = true;
        hang(print);
        queue.shift();
    }
    if (queue.length) requestIdleCallback(draw, { timeout: 60 });
}
