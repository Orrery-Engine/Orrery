// Draws the clay room for the scene view. Four steps go into a picture: the shadows, which are kept until something moves; how the
// room lies, as depth and direction; how much each corner is closed in by what's near it; and then the clay itself with its light.
// The outlines are drawn last, round each object's own shape. Nothing is drawn while nothing changes.

// How many lights the clay can be lit by at once.
const lightLimit = 9;

const sources = {
    // Every shape goes through here.
    solid: [`
        in vec3 spot; in vec3 way; in vec2 stuff;
        uniform mat4 stand; uniform mat3 facing; uniform mat4 sight;
        out vec3 place; out vec3 normal; out vec2 made;
        void main() {
            vec4 at = stand * vec4(spot, 1.0);
            place = at.xyz; normal = facing * way; made = stuff;
            gl_Position = sight * at;
        }`, `
        in vec3 place; in vec3 normal; in vec2 made;
        uniform vec3 eye; uniform float clear; uniform vec3 glow; uniform vec2 whole;
        uniform vec4 lamp[LIGHTS]; uniform vec3 shine[LIGHTS]; uniform vec4 beam[LIGHTS]; uniform int lamps;
        uniform vec3 moonWay; uniform vec3 moon; uniform mat4 moonSight; uniform mat4 keySight;
        uniform mediump sampler2DShadow moonShade; uniform mediump sampler2DShadow keyShade; uniform sampler2D closed;
        uniform mat4 table; uniform float day;
        out vec4 colour;

        const vec3 keyWay = normalize(vec3(0.5, 1.0, -0.62));

        // How much of a far light gets here, softened by looking at a small disc of its shadow.
        float open(mediump sampler2DShadow shade, mat4 sight, float wide, vec3 way) {
            vec4 at = sight * vec4(place + normalize(normal) * 0.012 + way * 0.006, 1.0);
            vec3 spot = at.xyz * 0.5 + 0.5;
            if (any(lessThan(spot, vec3(0.0))) || any(greaterThan(spot, vec3(1.0)))) return 1.0;
            float sum = 0.0;
            for (int index = 0; index < 20; index++) {
                float turn = float(index) * 2.39996;
                sum += texture(shade, vec3(spot.xy + sqrt((float(index) + 0.5) / 20.0) * wide * vec2(cos(turn), sin(turn)), spot.z));
            }
            return sum / 20.0;
        }

        // How much of the way to a light the table leaves open. It works in the table's own space, so it holds when the table is moved.
        float over(vec3 from, vec3 to) {
            vec3 start = (table * vec4(from, 1.0)).xyz, end = (table * vec4(to, 1.0)).xyz;
            float part = (0.79 - start.y) / (end.y - start.y);
            if (part <= 0.0 || part >= 1.0) return 1.0;
            vec3 meets = mix(start, end, part);
            vec2 off = abs(meets.xz - vec2(-0.12, 2.25)) - vec2(0.5, 1.2);
            float soft = 0.02 + 0.12 * part;
            return smoothstep(-soft, soft, max(off.x, off.y));
        }

        void main() {
            vec3 look = normalize(eye - place);
            vec3 n = normalize(normal);
            if (made.y == 2.0 && dot(n, look) < 0.0) n = -n;
            if (made.y == 1.0) { colour = vec4(glow, 1.0); return; }

            float pale = made.x;
            if (made.y == 3.0) {
                // The floor's boards run away from the door side, each a shade of its own, with a thin gap between them.
                float board = place.x / 0.19;
                float gap = abs(fract(board) - 0.5) * 2.0;
                float width = fwidth(board) * 2.0;
                float row = floor(board);
                float end = (place.z + fract(sin(row * 91.7) * 437.5) * 2.4) / 2.4;
                float across = abs(fract(end) - 0.5) * 2.0;
                float line = max(smoothstep(0.965 - width, 0.985, gap), smoothstep(0.997 - fwidth(end) * 2.0, 0.999, across)) * smoothstep(0.7, 0.1, width);
                pale *= (0.94 + 0.12 * fract(sin(row * 12.9 + floor(end) * 4.1) * 43758.5)) * (1.0 - 0.3 * line);
            }

            float shut = texture(closed, gl_FragCoord.xy / whole).r;
            // The even light a clay room is looked at by: a pale sky, a darker floor, and one soft lamp up behind the eye.
            // By day there is more of it.
            vec3 light = mix(vec3(0.045, 0.045, 0.047), vec3(0.180, 0.182, 0.192), n.y * 0.5 + 0.5) * shut * mix(1.0, 3.6, day);
            float key = max(0.0, dot(n, keyWay));
            if (key > 0.0) light += vec3(0.235, 0.232, 0.228) * mix(1.0, 2.6, day) * key * open(keyShade, keySight, 0.0075, keyWay) * mix(1.0, shut, 0.4);
            float night = max(0.0, dot(n, moonWay));
            if (night > 0.0) light += moon * night * open(moonShade, moonSight, 0.0022, moonWay);

            for (int index = 0; index < lamps; index++) {
                vec3 way = lamp[index].xyz - place;
                float far = dot(way, way) + 0.03;
                vec3 toward = way / sqrt(far);
                float reach = max(0.0, (dot(n, toward) + 0.12) / 1.12) / far;
                float cone = beam[index].w > 0.0 ? smoothstep(0.80, 0.90, dot(-toward, beam[index].xyz)) * 3.0 : 1.0;
                // A light's reach is let go gently past a few metres, so each one is a pool.
                float pool = pow(max(0.0, 1.0 - far / lamp[index].w), 2.0);
                if (reach * pool > 0.0) light += shine[index] * reach * cone * pool * over(place + n * 0.01, lamp[index].xyz) * mix(1.0, shut, 0.7);
            }

            vec3 lit = pale * light;
            // Clay has a faint sheen where it turns away from the eye.
            lit += 0.02 * pow(1.0 - max(0.0, dot(n, look)), 4.0) * shut;
            lit = 1.0 - exp(-lit * 1.75);
            lit = pow(lit, vec3(0.4545));
            lit += (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
            colour = vec4(lit, clear);
        }`],
    // Only how deep a shape is and which way it faces.
    lay: [`
        in vec3 spot; in vec3 way;
        uniform mat4 stand; uniform mat3 facing; uniform mat4 sight; uniform mat3 seen;
        out vec3 normal;
        void main() { normal = seen * (facing * way); gl_Position = sight * (stand * vec4(spot, 1.0)); }`, `
        in vec3 normal; out vec4 colour;
        void main() { vec3 n = normalize(normal); if (n.z > 0.0) n = -n; colour = vec4(n * 0.5 + 0.5, 1.0); }`],
    // How closed in each spot is, found by looking at a handful of places round it.
    closing: [null, `
        uniform sampler2D depth; uniform sampler2D ways; uniform vec2 whole; uniform vec2 size; uniform vec2 slope; uniform vec2 range;
        out vec4 colour;
        float far(vec2 at) { return 2.0 * range.x * range.y / (range.y + range.x - (texture(depth, at / whole).r * 2.0 - 1.0) * (range.y - range.x)); }
        void main() {
            float deep = far(gl_FragCoord.xy);
            if (deep > range.y * 0.9) { colour = vec4(1.0); return; }
            vec3 here = vec3((gl_FragCoord.xy / size * 2.0 - 1.0) * slope * deep, deep);
            vec3 n = texture(ways, gl_FragCoord.xy / whole).xyz * 2.0 - 1.0;
            float spin = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;
            float sum = 0.0;
            const float wide = 0.42;
            for (int index = 0; index < 16; index++) {
                float part = (float(index) + 0.5) / 16.0;
                float turn = float(index) * 2.39996 + spin;
                vec3 way = vec3(cos(turn) * sqrt(1.0 - part * part), sin(turn) * sqrt(1.0 - part * part), part);
                way *= sign(dot(way, n));
                vec3 spot = here + n * 0.012 + way * wide * mix(0.08, 1.0, part * part);
                vec2 at = (spot.xy / (slope * spot.z) * 0.5 + 0.5) * size;
                float met = far(clamp(at, vec2(0.5), size - 0.5));
                sum += step(met, spot.z - 0.008) * smoothstep(1.0, 0.0, abs(deep - met) / (wide * 1.6)) * max(0.25, dot(normalize(way), n));
            }
            colour = vec4(vec3(pow(max(0.0, 1.0 - sum / 16.0 * 1.9), 1.25)), 1.0);
        }`],
    // Smooths the speckle that leaves, but never across an edge.
    smoothing: [null, `
        uniform sampler2D rough; uniform sampler2D depth; uniform vec2 whole; uniform vec2 range;
        out vec4 colour;
        float far(ivec2 at) { return 2.0 * range.x * range.y / (range.y + range.x - (texelFetch(depth, at, 0).r * 2.0 - 1.0) * (range.y - range.x)); }
        void main() {
            ivec2 at = ivec2(gl_FragCoord.xy);
            float deep = far(at), sum = 0.0, total = 0.0;
            for (int across = -3; across <= 3; across++) for (int down = -3; down <= 3; down++) {
                ivec2 near = clamp(at + ivec2(across, down), ivec2(0), ivec2(whole) - 1);
                float share = max(0.0, 1.0 - abs(far(near) - deep) / 0.06);
                sum += texelFetch(rough, near, 0).r * share; total += share;
            }
            colour = vec4(vec3(total > 0.0 ? sum / total : 1.0), 1.0);
        }`],
    // What is behind the room: a sweep of paper, dark or pale as the frame is, with the shadow of the room on it, and the grid when it's asked for.
    paper: [null, `
        uniform vec2 size; uniform vec2 slope; uniform mat3 axes; uniform vec3 eye; uniform vec4 room; uniform float ruled; uniform bool only; uniform vec2 range; uniform float day;
        out vec4 colour;
        float rule(vec2 at, float each) {
            vec2 off = abs(fract(at / each - 0.5) - 0.5) * each, width = fwidth(at);
            vec2 line = 1.0 - smoothstep(width * 0.4, width * 1.4, off);
            return max(line.x, line.y) * smoothstep(0.35, 0.08, max(width.x, width.y) / each);
        }
        void main() {
            vec2 at = gl_FragCoord.xy / size * 2.0 - 1.0;
            vec3 ray = axes * vec3(at * slope, 1.0);
            float grey = mix(mix(0.150, 0.092, smoothstep(0.0, 1.5, length(at * vec2(0.8, 1.0)))), mix(0.915, 0.800, smoothstep(0.1, 1.6, length(at * vec2(0.8, 1.0)))), day);
            float drop = (only ? 0.0 : -0.1) - eye.y;
            float far = drop / ray.y;
            vec2 spot = eye.xz + ray.xz * far;
            float lines = 0.0;
            if (far > 0.0) {
                vec2 off = max(max(room.xy - spot, spot - room.zw), 0.0);
                grey *= 1.0 - mix(0.5, 0.3, day) * exp(-length(off) * 1.5);
                lines = max(rule(spot, 0.25) * 0.22, rule(spot, 1.0)) * exp(-length(spot - vec2(0.1, 2.0)) * 0.2) * ruled;
            }
            grey += (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
            // The grid is as deep as the floor it lies on, a hair nearer, so whatever stands on the floor hides it.
            gl_FragDepth = only && far > 0.0 ? 0.49995 + 0.5 * ((range.y + range.x) - 2.0 * range.x * range.y / far) / (range.y - range.x) : 1.0;
            colour = only ? vec4(vec3(1.0 - day), lines * 0.34) : vec4(vec3(grey) * vec3(1.0, 1.0, 1.02), 1.0);
        }`],
    // A soft halo round a flame.
    halo: [`
        uniform mat4 sight; uniform vec3 centre; uniform vec3 right; uniform vec3 up; uniform float wide;
        out vec2 off;
        void main() { off = vec2(gl_VertexID % 2, gl_VertexID / 2) * 2.0 - 1.0; gl_Position = sight * vec4(centre + (right * off.x + up * off.y) * wide, 1.0); }`, `
        in vec2 off; uniform vec3 glow; out vec4 colour;
        void main() { float near = max(0.0, 1.0 - length(off)); colour = vec4(glow * near * near * near, 0.0); }`],
    // Up to four objects at once, a colour channel for each.
    shape: [`in vec3 spot; uniform mat4 stand; uniform mat4 sight; void main() { gl_Position = sight * (stand * vec4(spot, 1.0)); }`, `uniform vec4 which; out vec4 colour; void main() { colour = which; }`],
    // The line just outside each of those shapes, over a soft dark one, as in the game's view.
    line: [null, `
        uniform sampler2D shapes; uniform vec2 whole; uniform vec2 size; uniform vec4 thick; uniform vec4 ink[4]; uniform vec3 drawn; uniform float scale;
        out vec4 colour;
        // The sheet is larger than the view, and past the view's edge it still holds what was drawn when the view was larger.
        vec4 there(vec2 spot) { return texture(shapes, clamp(spot, vec2(0.5), size - 0.5) / whole); }
        void main() {
            vec2 at = gl_FragCoord.xy;
            vec4 inside = there(at), line = vec4(0.0), under = vec4(0.0);
            for (int index = 0; index < 16; index++) {
                float turn = float(index) * 0.392699;
                vec2 way = vec2(cos(turn), sin(turn)) * scale;
                line = max(line, there(at + way));
                vec4 two = there(at + way * 2.0);
                line = max(line, two * step(1.9, thick));
                under = max(under, max(two, there(at + way * 3.0) * step(1.9, thick)));
            }
            line *= 1.0 - inside; under *= 1.0 - inside;
            // The selected object's line runs round it as it's drawn.
            float sweep = atan(at.x - drawn.x, at.y - drawn.y) / 6.2832 + 0.5;
            float shown = drawn.z >= 1.0 ? 1.0 : smoothstep(0.0, 0.02, drawn.z - sweep);
            vec4 paint = vec4(0.0);
            for (int index = 3; index >= 0; index--) {
                float solid = ink[index].a * (index == 0 ? shown : 1.0);
                paint = mix(paint, vec4(0.0, 0.0, 0.0, 1.0), under[index] * 0.45 * solid);
                paint = mix(paint, vec4(ink[index].rgb, 1.0), line[index] * solid);
            }
            colour = vec4(paint.rgb, paint.a);
        }`],
};

// A look from one place toward another as a matrix: `wide` and `tall` are how many metres it takes in at a straight look, and with
// `lens` it narrows with distance as an eye does.
function gaze({ eye, right, up, ahead, near, far, wide, tall, lens }) {
    const rows = [right.map((part) => part / wide), up.map((part) => part / tall)];
    const depth = lens ? (far + near) / (far - near) : 2 / (far - near);
    const shift = lens ? (-2 * far * near) / (far - near) : -(far + near) / (far - near);
    const off = (row) => -dotted(row, eye);
    const straight = -dotted(ahead, eye);
    return [
        ...[0, 1, 2].flatMap((axis) => [rows[0][axis], rows[1][axis], ahead[axis] * depth, lens ? ahead[axis] : 0]),
        off(rows[0]), off(rows[1]), straight * depth + shift, lens ? straight : 1,
    ];
}

// Which way is right and up for somebody looking along `ahead`.
function eyesAlong(ahead) {
    const right = normal(crossed(Math.abs(ahead[1]) > 0.999 ? [0, 0, 1] : [0, 1, 0], ahead));
    return { ahead, right, up: crossed(ahead, right) };
}

// The way a light like the moon shines, from its rotation.
const shines = (object) => turned(object.values["transform.rotation"])[2];

// Gets the canvas ready and returns a function that draws the room on it, or nothing where the browser has no WebGL 2.
function scenery(canvas) {
    const gl = canvas.getContext("webgl2", { alpha: false, antialias: true });
    if (!gl) return;

    const slots = { spot: 0, way: 1, stuff: 2 };
    const cover = "void main() { gl_Position = vec4(vec2(gl_VertexID % 2, gl_VertexID / 2) * 4.0 - 1.0, 0.0, 1.0); }";
    const programs = {};
    for (const [name, [vertex, fragment]] of Object.entries(sources)) {
        const program = gl.createProgram();
        for (const [kind, source] of [[gl.VERTEX_SHADER, vertex ?? cover], [gl.FRAGMENT_SHADER, fragment]]) {
            const shader = gl.createShader(kind);
            gl.shaderSource(shader, `#version 300 es\nprecision highp float;\nprecision highp int;\n${source.replaceAll("LIGHTS", lightLimit)}`);
            gl.compileShader(shader);
            gl.attachShader(program, shader);
        }
        for (const [slot, index] of Object.entries(slots)) gl.bindAttribLocation(program, index, slot);
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(`The scene view's ${name} shader didn't build. ${gl.getAttachedShaders(program).map((shader) => gl.getShaderInfoLog(shader)).join("")}`);
        programs[name] = { program, spots: {} };
    }

    // Sets a program's numbers by name. What a value is tells which call it needs.
    let using;
    const use = (name) => gl.useProgram((using = programs[name]).program);
    const send = (values) => {
        for (const [name, value] of Object.entries(values)) {
            const spot = (using.spots[name] ??= gl.getUniformLocation(using.program, name));
            if (typeof value === "number") gl.uniform1f(spot, value);
            else if (typeof value === "boolean") gl.uniform1i(spot, value);
            else if (value.whole !== undefined) gl.uniform1i(spot, value.whole);
            else if (value.length === 16 && !value.list) gl.uniformMatrix4fv(spot, false, value);
            else if (value.length === 9 && !value.list) gl.uniformMatrix3fv(spot, false, value);
            else if (value.list) gl[`uniform${value.list}fv`](spot, value.flat());
            else gl[`uniform${value.length}fv`](spot, value);
        }
    };
    const listed = (size, values) => Object.assign(values, { list: size });

    const empty = gl.createVertexArray();
    const load = (shape) => {
        const array = gl.createVertexArray();
        gl.bindVertexArray(array);
        gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(shape.corners), gl.STATIC_DRAW);
        for (const [index, size, start] of [[0, 3, 0], [1, 3, 12], [2, 2, 24]]) {
            gl.enableVertexAttribArray(index);
            gl.vertexAttribPointer(index, size, gl.FLOAT, false, 32, start);
        }
        return { array, count: shape.corners.length / 8 };
    };
    const loaded = new Map(Object.values(clay).flat().map((part) => [part, load(part.shape())]));
    // Never seen: the ceiling, which keeps the moon out of everywhere but the window and the door.
    const ceiling = load(new Shape().box([walls.left - 0.2, walls.high, walls.near - 0.2], [walls.right + 0.2, walls.high + 0.1, walls.far + 0.2]));

    const texture = (inside, format, kind, wide, high, compare) => {
        const made = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, made);
        gl.texImage2D(gl.TEXTURE_2D, 0, inside, wide, high, 0, format, kind, null);
        const smooth = compare || inside === gl.RGBA8 ? gl.LINEAR : gl.NEAREST;
        for (const [side, value] of [[gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_MIN_FILTER, smooth], [gl.TEXTURE_MAG_FILTER, smooth]]) gl.texParameteri(gl.TEXTURE_2D, side, value);
        if (compare) gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE);
        return made;
    };
    const target = (colour, depth) => {
        const made = gl.createFramebuffer();
        gl.bindFramebuffer(gl.FRAMEBUFFER, made);
        if (colour) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, colour, 0);
        else gl.drawBuffers([gl.NONE]);
        if (depth) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, depth, 0);
        return made;
    };
    const shade = (size) => {
        const map = texture(gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, size, size, true);
        return { map, size, target: target(null, map) };
    };
    const shades = { moon: shade(2048), key: shade(1024) };

    // Everything that is as large as the view. It is made again only when the view outgrows it.
    let sheets;
    const enlarge = (wide, high) => {
        for (const made of sheets?.textures ?? []) gl.deleteTexture(made);
        for (const made of sheets?.targets ?? []) gl.deleteFramebuffer(made);
        if (sheets) gl.deleteRenderbuffer(sheets.smooth);
        canvas.width = wide;
        canvas.height = high;
        const depth = texture(gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, wide, high);
        const [ways, rough, closed, shapes] = [0, 1, 2, 3].map(() => texture(gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, wide, high));
        const smooth = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, smooth);
        gl.renderbufferStorageMultisample(gl.RENDERBUFFER, 4, gl.RGBA8, wide, high);
        const drawn = gl.createFramebuffer();
        gl.bindFramebuffer(gl.FRAMEBUFFER, drawn);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, smooth);
        sheets = { depth, ways, rough, closed, shapes, smooth, laid: target(ways, depth), roughly: target(rough), smoothly: target(closed), drawn, resolved: target(shapes) };
        sheets.textures = [depth, ways, rough, closed, shapes];
        sheets.targets = [sheets.laid, sheets.roughly, sheets.smoothly, drawn, sheets.resolved];
    };

    const stand = ({ turn, shift }) => [...turn[0], 0, ...turn[1], 0, ...turn[2], 0, ...shift, 1];
    // Faces of something stretched don't turn the way its corners do.
    const facing = ({ turn }) => {
        const back = undone(turn);
        return [0, 1, 2].flatMap((column) => back.map((other) => other[column]));
    };
    const bind = (slot, made) => (gl.activeTexture(gl.TEXTURE0 + slot), gl.bindTexture(gl.TEXTURE_2D, made), { whole: slot });
    const wash = () => (gl.bindVertexArray(empty), gl.drawArrays(gl.TRIANGLES, 0, 3));
    const put = (part) => {
        gl.bindVertexArray(loaded.get(part.part).array);
        gl.drawArrays(gl.TRIANGLES, 0, loaded.get(part.part).count);
    };

    // The two far lights' eyes. Both take in the whole room.
    const cast = (way, wide) => ({ ...eyesAlong(way), eye: plus([0.1, 1.2, 2], way, -9), near: 1, far: 20, wide, tall: wide });
    const keyLook = gaze(cast(normal([-0.5, -1, 0.62]), 4.6));
    let castFor;

    // `parts` are the shapes to draw with how each stands and how clear it is, `look` is the eye, and `size` the view in pixels.
    return function draw({ parts, look, size, scale, lights, moon, outlines, drawn, ruled, table, halos, day }) {
        const [wide, high] = size;
        if (!sheets || wide > canvas.width || high > canvas.height) {
            const roomy = (side, had) => Math.max(had, Math.ceil(side / 128) * 128);
            enlarge(roomy(wide, sheets ? canvas.width : 0), roomy(high, sheets ? canvas.height : 0));
        }
        canvas.style.width = `${canvas.width / scale}px`;
        canvas.style.height = `${canvas.height / scale}px`;
        const whole = [canvas.width, canvas.height];
        const sight = gaze(look);
        const slope = [look.wide, look.tall];
        const range = [look.near, look.far];
        const seen = parts.filter((part) => part.clear > 0.01);
        const solid = seen.filter((part) => part.clear > 0.99);
        const fading = seen.filter((part) => part.clear <= 0.99);
        const moonLook = gaze(cast(moon.way, 4.4));

        gl.enable(gl.DEPTH_TEST);
        gl.disable(gl.BLEND);
        gl.depthMask(true);

        const casting = JSON.stringify([moon.way, parts.map((part) => [part.name, part.stance])]);
        if (casting !== castFor) {
            castFor = casting;
            use("shape");
            gl.enable(gl.POLYGON_OFFSET_FILL);
            gl.polygonOffset(1.5, 2);
            for (const [map, sight, casts] of [[shades.moon, moonLook, () => true], [shades.key, keyLook, (part) => !part.part.wall]]) {
                gl.bindFramebuffer(gl.FRAMEBUFFER, map.target);
                gl.viewport(0, 0, map.size, map.size);
                gl.clear(gl.DEPTH_BUFFER_BIT);
                send({ sight });
                for (const part of parts) {
                    // What burns throws no shadow.
                    if (!casts(part) || ["Lamp", "Moon", "Camera", "Player"].includes(part.name)) continue;
                    send({ stand: stand(part.stance) });
                    put(part);
                }
                if (map !== shades.moon) continue;
                send({ stand: stand(unmoved) });
                gl.bindVertexArray(ceiling.array);
                gl.drawArrays(gl.TRIANGLES, 0, ceiling.count);
            }
            gl.disable(gl.POLYGON_OFFSET_FILL);
        }

        gl.viewport(0, 0, wide, high);
        gl.bindFramebuffer(gl.FRAMEBUFFER, sheets.laid);
        gl.clearColor(0.5, 0.5, 0, 1);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        use("lay");
        send({ sight, seen: [0, 1, 2].flatMap((axis) => [look.right[axis], look.up[axis], look.ahead[axis]]) });
        for (const part of seen) {
            if (part.clear < 0.5) continue;
            send({ stand: stand(part.stance), facing: facing(part.stance) });
            put(part);
        }

        gl.disable(gl.DEPTH_TEST);
        gl.bindFramebuffer(gl.FRAMEBUFFER, sheets.roughly);
        use("closing");
        send({ depth: bind(0, sheets.depth), ways: bind(1, sheets.ways), whole, size, slope, range });
        wash();
        gl.bindFramebuffer(gl.FRAMEBUFFER, sheets.smoothly);
        use("smoothing");
        send({ rough: bind(0, sheets.rough), depth: bind(1, sheets.depth), whole, range });
        wash();

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.clear(gl.DEPTH_BUFFER_BIT);
        const axes = [...look.right, ...look.up, ...look.ahead];
        const paper = { size, slope, axes, eye: look.eye, room: [walls.left - 0.12, walls.near - 0.12, walls.right + 0.12, walls.far + 0.12], ruled, range, day };
        use("paper");
        send({ ...paper, only: false });
        wash();

        gl.enable(gl.DEPTH_TEST);
        use("solid");
        send({
            sight, eye: look.eye, whole, lamps: { whole: lights.length }, moonWay: moon.way.map((part) => -part), moon: moon.shine, moonSight: moonLook, keySight: keyLook,
            moonShade: bind(0, shades.moon.map), keyShade: bind(1, shades.key.map), closed: bind(2, sheets.closed), table: stand(table), day,
        });
        if (lights.length) send({ lamp: listed(4, lights.map((light) => [...light.place, light.reach])), shine: listed(3, lights.map((light) => light.shine)), beam: listed(4, lights.map((light) => light.beam ? [...light.beam, 1] : [0, 0, 0, 0])) });
        const clayed = (part) => {
            send({ stand: stand(part.stance), facing: facing(part.stance), clear: part.clear, glow: part.glow });
            put(part);
        };
        solid.forEach(clayed);

        gl.enable(gl.BLEND);
        gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
        fading.forEach(clayed);

        gl.depthMask(false);
        if (ruled) {
            use("paper");
            send({ ...paper, only: true });
            wash();
        }

        gl.blendFunc(gl.ONE, gl.ONE);
        gl.bindVertexArray(empty);
        use("halo");
        send({ sight, right: look.right, up: look.up });
        for (const { place, wide, glow } of halos) {
            send({ centre: place, wide, glow });
            gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
        }
        gl.depthMask(true);
        gl.disable(gl.DEPTH_TEST);

        for (let start = 0; start < outlines.length; start += 4) {
            const four = outlines.slice(start, start + 4);
            gl.disable(gl.BLEND);
            gl.bindFramebuffer(gl.FRAMEBUFFER, sheets.drawn);
            gl.clearColor(0, 0, 0, 0);
            gl.clear(gl.COLOR_BUFFER_BIT);
            use("shape");
            send({ sight });
            four.forEach(({ names }, index) => {
                gl.colorMask(...[0, 1, 2, 3].map((channel) => channel === index));
                send({ which: [1, 1, 1, 1] });
                for (const part of parts) {
                    if (!names.includes(part.name) || part.clear < 0.05) continue;
                    send({ stand: stand(part.stance) });
                    put(part);
                }
            });
            gl.colorMask(true, true, true, true);
            gl.bindFramebuffer(gl.READ_FRAMEBUFFER, sheets.drawn);
            gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, sheets.resolved);
            gl.blitFramebuffer(0, 0, wide, high, 0, 0, wide, high, gl.COLOR_BUFFER_BIT, gl.NEAREST);
            gl.bindFramebuffer(gl.FRAMEBUFFER, null);
            gl.enable(gl.BLEND);
            // The line's colours come out already multiplied by how solid they are.
            gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            use("line");
            const inks = [0, 1, 2, 3].map((index) => four[index]?.ink ?? [0, 0, 0, 0]);
            send({ shapes: bind(0, sheets.shapes), whole, size, scale, thick: [0, 1, 2, 3].map((index) => four[index]?.thick ?? 0), ink: listed(4, inks), drawn: start ? [0, 0, 1] : [drawn.at[0] * scale, high - drawn.at[1] * scale, drawn.part] });
            wash();
        }
        gl.disable(gl.BLEND);
    };
}
