// The light in the room. The picture shows the room lit one way. To light it another way, every pixel is multiplied by how
// bright that spot would be now, divided by how bright it was when the picture was taken.
//
// The room is worked out as a box with a table in it, seen by the camera that took the picture, and lit by its candles, the Lamp
// and the moon. Nothing here reads the picture, which a browser won't allow for a page opened from disk. The answer goes into two
// canvases that lie over it: one darkens, with CSS's "multiply", and one brightens, with "color-dodge", which divides. Where
// nothing has changed they leave the picture exactly as it is.

// Each flame's point in the picture, then its place in the room. They are in the order they catch when the page opens.
const flames = [
    // On the far end of the table.
    [879, 503, -0.98, 1.08, 3.4], [751, 528, -1.5, 0.98, 3.18], [836, 517, -1.18, 1.03, 3.39], [898, 542, -0.86, 0.93, 3.28],
    [794, 536, -1.36, 0.94, 3.3], [802, 533, -1.31, 0.96, 3.26], [737, 552, -1.51, 0.9, 3.08], [858, 554, -1, 0.89, 3.16],
    // On the window sill.
    [397, 512, -3.1, 1.04, 2.88], [362, 521, -3.1, 1, 2.69], [40, 548, -3.08, 1.12, 1.49],
    // On the floor along the wall.
    [543, 667, -2.68, 0.15, 3.2], [498, 698, -2.74, 0.1, 2.95], [393, 746, -2.55, 0.24, 2.18], [337, 790, -2.63, 0.14, 2], [318, 818, -2.47, 0.17, 1.8],
];
// Where the Lamp stood when the picture was taken, measured from the picture. It is about 30 centimetres from where scene.js says.
const hearth = [-0.78, 1.04, 1.28];

const traced = (name) => objects.find((object) => object.name === name).outline;

// What the box can't account for, painted in the picture's own pixels as one flat colour each. The shader tells them apart by it.
// They are painted in this order. `edge` widens a shape by half that many pixels, to cover the seam where a bright thing meets a
// dark one: a dark pixel lit wrongly doesn't show, and a bright one does.
const cutouts = [
    // The arms and the gun, close to the camera.
    { colour: "#f00", shapes: [
        [838, 642, 846, 624, 880, 606, 916, 593, 936, 598, 950, 614, 1050, 608, 1120, 618, 1160, 640, 1182, 676, 1250, 704, 1325, 690, 1400, 722, 1470, 785,
            1600, 850, 1600, 900, 580, 900, 606, 858, 648, 826, 676, 812, 706, 822, 770, 782, 855, 768, 862, 705, 843, 682],
        ...traced("Revolver"),
    ] },
    // Through the gaps in the boards and through the door there is only moonlight.
    { colour: "#00f", edge: 4, shapes: [
        [0, 72, 355, 169, 355, 177, 0, 88], [0, 107, 357, 193, 357, 213, 0, 164], [44, 235, 358, 265, 358, 279, 100, 240], [106, 293, 358, 320, 358, 337],
        [3, 335, 332, 376, 6, 401], [184, 441, 368, 418, 368, 445], [18, 488, 340, 483, 245, 510, 18, 556], [717, 295, 850, 291, 927, 289, 927, 558, 717, 558],
    ] },
    { colour: "#0f0", edge: 6, shapes: [...traced("Table"), ...traced("Candles")] },
    // The three candles the Lamp stands for. Their wax is lit by the Lamp and nothing else.
    { colour: "#ff0", shapes: [
        [620, 822, 624, 772, 634, 768, 638, 742, 643, 768, 651, 772, 653, 740, 663, 736, 668, 704, 674, 736, 686, 742, 686, 812],
        [707, 812, 709, 783, 717, 780, 721, 747, 726, 780, 738, 784, 736, 800],
    ] },
];

const vertex = `
attribute vec2 corner;
varying vec2 at;
void main() {
    at = vec2(corner.x + 1.0, 1.0 - corner.y) * vec2(800.0, 450.0);
    gl_Position = vec4(corner, 0.0, 1.0);
}`;

const fragment = `
precision highp float;
varying vec2 at;
uniform sampler2D cutouts;
uniform mat3 axes;
uniform vec3 eye;
uniform vec2 centre;
uniform float lens;
uniform vec2 flame[${flames.length}];
uniform vec3 stand[${flames.length}];
uniform float burn[${flames.length}];
uniform vec3 hearth;
uniform vec3 lamp;
uniform vec3 glow;
uniform vec3 moon;
uniform bool brighten;

// Two opposite corners of the room.
const vec3 low = vec3(-3.24, 0.0, -3.0);
const vec3 high = vec3(1.53, 3.07, 6.01);

const vec3 warm = vec3(1.0, 0.56, 0.24);
const vec3 cold = vec3(0.0022, 0.0037, 0.0066);
const vec3 weight = vec3(0.3, 0.59, 0.11);
const float gamma = 0.4545;

// How strong each source is, and how much of the Lamp's light has bounced round the room before it lands. Set by eye.
const float candle = 0.05;
const float strong = 1.1;
const float bounce = 0.05;
const float wax = 1.2;

// How much of the way to a light the table leaves open. It is a slab at 0.8 metres, turned a little to the left.
float clear(vec3 from, vec3 to) {
    float part = (0.79 - from.y) / (to.y - from.y);
    if (part <= 0.0 || part >= 1.0) return 1.0;
    vec3 meets = mix(from, to, part);
    float side = abs(0.937 * meets.x + 0.35 * meets.z) - 0.41;
    float end = abs(-0.35 * meets.x + 0.937 * meets.z - 2.45) - 1.28;
    // A flame has some size, so a shadow's edge softens the further it falls.
    float soft = 0.03 + 0.1 * part;
    return smoothstep(-soft, soft, max(side, end));
}

// How much of a light reaches a spot. "wrap" lets it creep round, for things that aren't flat.
float reach(vec3 from, vec3 normal, vec3 light, float wrap) {
    vec3 way = light - from;
    float far = dot(way, way) + 0.015;
    return max(0.0, (dot(normal, way) / sqrt(far) + wrap) / (1.0 + wrap)) / far * clear(from, light);
}

// How bright a spot looks for the light on it. Bright things flatten out, as they do on film, so the sheet doesn't burn away.
float look(float light) { return pow(1.0 - exp(-light), gamma); }

void main() {
    vec3 cut = texture2D(cutouts, at / vec2(1600.0, 900.0)).rgb;
    float body = cut.r * (1.0 - cut.g);

    // Which wall, floor or ceiling this pixel shows, and where on it.
    vec3 ray = axes * vec3((at - centre) / lens, 1.0);
    vec3 far = (mix(low, high, step(0.0, ray)) - eye) / ray;
    float hit = min(far.x, min(far.y, far.z));
    vec3 place = eye + ray * hit;
    vec3 normal = hit == far.x ? vec3(-sign(ray.x), 0.0, 0.0) : hit == far.y ? vec3(0.0, -sign(ray.y), 0.0) : vec3(0.0, 0.0, -1.0);
    float wrap = 0.0;
    if (cut.g > 0.5) {
        place = eye + ray * (0.8 - eye.y) / ray.y;
        normal = vec3(0.0, 1.0, 0.0);
        wrap = 0.35;
    }
    if (body > 0.5) {
        place = eye + ray * 0.75;
        normal = normalize(vec3(-0.8, 0.3, 0.1));
        wrap = 0.1;
    }

    float before = 0.0;
    float now = 0.0;
    float own = 0.0;
    for (int index = 0; index < ${flames.length}; index++) {
        // A flame and the wax under it are lit by themselves.
        vec2 off = (at - flame[index] - vec2(0.0, 12.0)) / vec2(9.0, 26.0);
        float self = exp(-dot(off, off));
        float light = reach(place, normal, stand[index], wrap) * candle + self * wax + 0.0022;
        own = max(own, self);
        before += light;
        now += light * burn[index];
    }

    // The Lamp's own candles go dark when it is carried away from them.
    float tallow = cut.r * cut.g * wax;
    vec3 gone = (lamp - hearth) / 0.3;
    float was = reach(place, normal, hearth, wrap) * strong + bounce + tallow;
    float is = reach(place, normal, lamp, wrap) * strong + bounce + tallow * exp(-dot(gone, gone));

    vec3 then = warm * (before + was) + cold;
    vec3 after = warm * (now + is * glow) + cold * moon + 0.00001;

    // How bright a spot is and what colour it is change separately, so more of the same light keeps its colour.
    float full = dot(then, weight);
    float left = dot(after, weight);
    vec3 tint = pow((after / left) / (then / full), vec3(gamma));
    vec3 inside = look(left) / look(full) * min(tint, 2.0);

    float outside = cut.b * (1.0 - smoothstep(0.05, 0.4, own));
    vec3 change = mix(inside, pow(moon, vec3(gamma)), outside);
    gl_FragColor = vec4(brighten ? 1.0 - 1.0 / max(change, 1.0) : min(change, 1.0), 1.0);
}`;

function silhouettes() {
    const canvas = Object.assign(document.createElement("canvas"), { width: 1600, height: 900 });
    const pen = canvas.getContext("2d");
    pen.fillRect(0, 0, 1600, 900);
    pen.lineJoin = "round";
    for (const { colour, edge, shapes } of cutouts) {
        pen.fillStyle = pen.strokeStyle = colour;
        pen.lineWidth = edge ?? 0;
        for (const shape of shapes) {
            const path = new Path2D(`M${shape.join(" ")}Z`);
            pen.fill(path);
            if (edge) pen.stroke(path);
        }
    }
    return canvas;
}

// Gets one canvas ready and returns a function that draws the light into it, or nothing where the browser has no WebGL.
function ready(canvas, brighten) {
    const gl = canvas.getContext("webgl", { alpha: false, antialias: false });
    if (!gl) return;

    const program = gl.createProgram();
    for (const [kind, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
        const shader = gl.createShader(kind);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        gl.attachShader(program, shader);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(`The light's shader didn't build. ${gl.getProgramInfoLog(program)}`);
    gl.useProgram(program);

    // One triangle large enough to cover the canvas.
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    const corner = gl.getAttribLocation(program, "corner");
    gl.enableVertexAttribArray(corner);
    gl.vertexAttribPointer(corner, 2, gl.FLOAT, false, 0, 0);

    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, silhouettes());
    // WebGL refuses a picture whose sides aren't powers of two unless it's told not to repeat or shrink it.
    for (const side of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, side, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);

    const spot = (name) => gl.getUniformLocation(program, name);
    gl.uniform1i(spot("brighten"), brighten);
    gl.uniformMatrix3fv(spot("axes"), false, [0, 1, 2].flatMap((part) => camera.axes.map((axis) => axis[part])));
    gl.uniform3fv(spot("eye"), camera.place);
    gl.uniform2fv(spot("centre"), camera.centre);
    gl.uniform1f(spot("lens"), camera.lens);
    gl.uniform2fv(spot("flame"), flames.flatMap((flame) => flame.slice(0, 2)));
    gl.uniform3fv(spot("stand"), flames.flatMap((flame) => flame.slice(2)));
    gl.uniform3fv(spot("hearth"), hearth);

    const spots = { lamp: spot("lamp"), glow: spot("glow"), moon: spot("moon"), burn: spot("burn") };
    return ({ lamp, glow, moon, burn }) => {
        gl.uniform3fv(spots.lamp, lamp);
        gl.uniform3fv(spots.glow, glow);
        gl.uniform3fv(spots.moon, moon);
        gl.uniform1fv(spots.burn, burn);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
    };
}

// The shortest time between two drawings, in milliseconds. A flame moves slowly, and drawing it at every refresh of a fast screen
// takes the graphics card away from the frame while that is moving.
const rest = 24;
// The same while the frame slides, when nobody can see a flame waver and the slide needs the graphics card more.
const sliding = 80;
// How long the light takes to follow a change, in milliseconds. A flame has a little weight to it.
const lag = 90;
// When each flame catches after the page opens, in milliseconds. The Lamp's own comes last.
const caught = flames.map((flame, index) => 150 + index * 62);
const catchesLast = 1150;
// How long the opening takes, until the last of them burns steadily.
const opening = 2200;

const lampObject = objects.find((object) => object.name === "Lamp");
const moonObject = objects.find((object) => object.name === "Moon");

// A light's strength and colour beside what they were in the picture, in linear light.
function gain(object) {
    const home = homes.get(object);
    return object.values["light.colour"].map((part, index) => (object.values["light.lumens"] / home["light.lumens"]) * (part / home["light.colour"][index]) ** 2.2);
}

// A flame leaps as it catches and then settles.
function kindled(since) {
    if (since <= 0) return 0;
    return 1 - Math.exp(-since / 160) + 0.45 * Math.exp(-(((since - 260) / 150) ** 2));
}

// Slow and uneven, a little different for every flame. The waves never line up, and now and then one gutters.
function breath(index, seconds) {
    const sway = Math.sin(seconds * 1.3 + index * 2.1) + 0.6 * Math.sin(seconds * 2.9 + index * 5.3) + 0.3 * Math.sin(seconds * 7.1 + index * 3.7);
    const gutter = Math.max(0, Math.sin(seconds * 0.43 + index * 1.9) - 0.94) / 0.06;
    return 1 + 0.055 * sway - 0.14 * gutter;
}

// When the candles were lit. Forgetting it puts the room in the dark, and they catch again.
let struck;
const strike = () => (struck = undefined);

function burning() {
    const canvases = [...document.querySelectorAll(".light")];
    const draws = canvases.map((canvas, index) => ready(canvas, index === 1));
    // Without the canvases the picture stands as it was taken.
    const without = () => {
        canvases.forEach((canvas) => canvas.remove());
        graze({ lamp: [1, 1, 1], moon: [1, 1, 1], candles: 1 });
    };
    if (draws.includes(undefined)) return without();
    for (const canvas of canvases) canvas.addEventListener("webglcontextlost", without);

    const wish = () => ({ lamp: lampObject.values["transform.position"].map((part, index) => hearth[index] + part - homes.get(lampObject)["transform.position"][index]), glow: gain(lampObject), moon: gain(moonObject) });
    const shown = wish();
    const nobody = flames.map(() => 0);
    let last;

    if (!calm.matches) for (const draw of draws) draw({ ...shown, glow: [0, 0, 0], burn: nobody });

    requestAnimationFrame(function frame(time) {
        requestAnimationFrame(frame);
        const settled = time - struck > opening;
        // While the light comes over the frame the browser shows a picture of how the room was beside the room as it is. The flames hold
        // still for that half second, so the two are the same, and then go on from where they were.
        if (daylight.running) {
            struck += time - last;
            last = time;
            return;
        }
        if (time - last < (moving && settled ? sliding : rest)) return;
        struck ??= time;
        const follow = calm.matches ? 1 : 1 - Math.exp(-(time - (last ?? time)) / lag);
        last = time;
        const goal = wish();
        for (const name of Object.keys(goal)) shown[name] = shown[name].map((part, index) => part + (goal[name][index] - part) * follow);

        const since = time - struck;
        const life = (index, from) => (calm.matches ? 1 : kindled(since - from) * breath(index, since / 1000));
        const flare = life(flames.length, catchesLast);
        const light = { ...shown, glow: shown.glow.map((part) => part * flare), burn: caught.map((from, index) => life(index, from)) };
        // Nobody sees it while the scene view has the whole room to itself.
        if (springs.game.at) for (const draw of draws) draw(light);
        // The panels keep the light they have while they slide, as painting it again would cost the slide its smoothness.
        if (!moving || !settled) graze({ lamp: light.glow, moon: light.moon, candles: light.burn.reduce((sum, part) => sum + part, 0) / flames.length });
    });
}
