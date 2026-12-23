// Everything the editor shows. The game, its makers and their changes are made up for the prototype.

// A candle as a closed outline: the sides of the wax, where the wax stops, the tip of the flame and the foot.
function candle(left, right, top, tip, foot) {
    const middle = (left + right) / 2;
    return [left - 1, foot, left, top, middle - 3, top - 1, middle, tip, middle + 3, top - 1, right, top, right + 1, foot];
}

// `outline` is traced in the picture's own 1600 by 900 pixels, so it stays on the object at any size.
// `plan` is left, near, right, far in metres, seen from above. `label` is where its name goes when the usual place is taken.
const objects = [
    { name: "House", id: "e_2b8d1x0c5h7n", depth: 0, kind: "group", values: { "transform.position": [0, 0, 0], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1] } },
    { name: "Floor", id: "e_9k4t6w2r8m3v", depth: 1, kind: "mesh", outline: [[135, 900, 690, 606, 703, 600, 693, 623, 677, 660, 668, 686, 652, 710, 644, 731, 628, 766, 614, 798, 603, 845, 578, 900]], values: { "transform.position": [0.1, 0, 2.45], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Floor planks", "mesh.shadows": true } },
    { name: "Back wall", id: "e_5c1z8p3j6q0a", depth: 1, kind: "mesh", outline: [[951, 262, 1393, 236, 1378, 480, 1362, 634, 1068, 607, 1070, 580, 1066, 555, 1052, 535, 1053, 512, 1040, 499, 951, 482]], values: { "transform.position": [0.1, 1.35, 4.9], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Wallpaper", "mesh.shadows": true } },
    { name: "Door", id: "e_h3v7n5d2k9s4", depth: 1, kind: "mesh", plan: [-0.45, 4.82, 0.65, 4.98], label: [-0.45, 5.08], outline: [[684, 277, 950, 263, 949, 480, 929, 506, 930, 522, 946, 540, 947, 590, 945, 603, 925, 592, 904, 559, 729, 559, 703, 599, 688, 597]], values: { "transform.position": [0.1, 0, 4.9], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Door frame", "mesh.shadows": true, "script.file": "door.luau", "script.openAngle": 105, "script.sound": "" } },
    { name: "Window", id: "e_x6r0b4y8f1t2", depth: 1, kind: "mesh", plan: [-2.3, 1, -2.1, 3.5], outline: [[0, 11, 454, 162, 455, 184, 459, 290, 462, 355, 465, 410, 466, 445, 467, 522, 475, 522, 475, 529, 0, 642]], values: { "transform.position": [-2.2, 0.9, 2.25], "transform.rotation": [0, 90, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Window sill", "mesh.shadows": true } },
    { name: "Boards", id: "e_m8g2q7w5c3z1", depth: 2, kind: "mesh", outline: [[0, 164, 447, 228, 449, 268, 360, 261, 40, 232, 0, 228], [40, 232, 360, 281, 470, 297, 470, 328, 360, 317, 101, 290, 0, 278], [101, 290, 360, 339, 464, 358, 463, 368, 336, 377, 0, 332], [7, 402, 336, 377, 463, 368, 466, 405, 175, 442, 0, 450], [175, 442, 475, 448, 475, 476, 373, 479, 0, 486], [0, 563, 373, 479, 467, 458, 467, 490, 245, 549, 0, 618]], values: { "transform.position": [-2.12, 1.1, 2.25], "transform.rotation": [0, 90, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Boards", "mesh.shadows": true } },
    { name: "Ceiling beam", id: "e_1j9f4a6u8e5d", depth: 1, kind: "mesh", outline: [[462, 108, 700, 78, 900, 45, 1060, 12, 1390, 0, 1420, 0, 1115, 52, 800, 110, 497, 150]], values: { "transform.position": [0.1, 2.62, 2.9], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Floor planks", "mesh.shadows": true } },
    { name: "Broken plaster", id: "e_t0y5k2h8v6r3", depth: 1, kind: "mesh", plan: [-2.24, 3.7, -2.14, 4.2], outline: [[525, 557, 504, 579, 502, 593, 495, 602, 493, 657, 582, 618, 584, 602, 568, 591, 554, 586, 547, 577, 535, 565]], values: { "transform.position": [-2.19, 0.42, 3.95], "transform.rotation": [0, 90, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Brick", "mesh.shadows": true } },
    { name: "Table", id: "e_p4n1s9x7b6g8", depth: 0, kind: "mesh", plan: [-0.62, 1.05, 0.38, 3.45], label: [0.45, 1.5], outline: [[729, 559, 904, 559, 917, 580, 925, 592, 905, 593, 893, 600, 876, 612, 855, 621, 838, 642, 843, 682, 859, 702, 860, 731, 853, 769, 810, 772, 789, 780, 752, 795, 708, 821, 677, 811, 649, 828, 603, 845, 614, 798, 628, 766, 644, 731, 652, 710, 668, 686, 677, 660, 693, 623, 708, 595, 719, 586]], values: { "transform.position": [-0.12, 0, 2.25], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Floor planks", "mesh.shadows": true } },
    { name: "Sheet", id: "e_w7d3m0c9j2k5", depth: 1, kind: "mesh", outline: [[717, 586, 803, 590, 836, 599, 893, 600, 876, 612, 855, 621, 838, 642, 843, 682, 859, 702, 860, 731, 853, 769, 810, 772, 789, 780, 752, 795, 684, 797, 614, 798, 628, 766, 644, 731, 652, 710, 668, 686, 677, 660, 693, 623, 708, 595]], values: { "transform.position": [-0.12, 0.81, 2.1], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Linen sheet", "mesh.shadows": true } },
    { name: "Candles", id: "e_6q8z4f1u7p0y", depth: 1, kind: "mesh", plan: [-0.5, 3.1, 0.28, 3.4], outline: [candle(732, 746, 559, 545, 574), candle(745, 758, 535, 521, 569), candle(789, 797, 542, 529, 563), candle(797, 807, 540, 526, 571), candle(829, 842, 523, 509, 565), candle(852, 864, 562, 547, 580), candle(872, 885, 511, 496, 568), candle(891, 904, 549, 535, 576)], values: { "transform.position": [-0.11, 0.8, 3.25], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Candle cluster", "mesh.shadows": true } },
    { name: "Lamp", id: "e_7f3k2m9q4d1x", depth: 0, kind: "light", light: [669, 735], values: { "transform.position": [-0.42, 0.98, 1.22], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1], "light.kind": "point", "light.colour": [1, 0.72, 0.4], "light.lumens": 450 } },
    { name: "Floor candles", id: "e_3a5v9t2n8w6h", depth: 0, kind: "mesh", plan: [-1.9, 1.2, -1.55, 3.3], outline: [candle(309, 327, 830, 810, 870), candle(330, 346, 798, 783, 829), candle(385, 402, 753, 738, 810), candle(491, 505, 703, 692, 723), candle(537, 550, 673, 661, 706)], values: { "transform.position": [-1.74, 0, 2.2], "transform.rotation": [0, 12, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Tall candle", "mesh.shadows": true } },
    { name: "Ribbon", id: "e_r2c6e8g0d5m4", depth: 0, kind: "mesh", plan: [-1.15, 1.8, -0.75, 2.2], outline: [[512, 784, 516, 770, 530, 758, 554, 752, 560, 742, 572, 738, 567, 724, 577, 718, 585, 711, 602, 713, 582, 724, 581, 735, 575, 747, 610, 755, 637, 745, 635, 751, 614, 760, 591, 757, 596, 770, 582, 780, 575, 766, 565, 761, 530, 763, 526, 777, 570, 776, 568, 786, 544, 792, 519, 789]], values: { "transform.position": [-0.95, 0.01, 2.02], "transform.rotation": [0, 34, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Ribbon", "mesh.shadows": true } },
    { name: "Moon", id: "e_8s1y7k3x5a9b", depth: 0, kind: "light", values: { "transform.position": [-14, 9, 6], "transform.rotation": [-38, 112, 0], "transform.scale": [1, 1, 1], "light.kind": "sun", "light.colour": [0.62, 0.74, 1], "light.lumens": 900 } },
    { name: "Player", id: "e_4u6h2j8q1f7z", depth: 0, kind: "group", values: { "transform.position": [0.2, 0, 0.3], "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1] } },
    { name: "Camera", id: "e_0b9w5r3g7t1c", depth: 1, kind: "camera", values: { "transform.position": [0, 1.62, 0], "transform.rotation": [-3, -2, 0], "transform.scale": [1, 1, 1], "camera.view": 82 } },
    { name: "Revolver", id: "e_d7x2p8n4v0k6", depth: 1, kind: "mesh", plan: [0.34, 0.6, 0.46, 0.95], outline: [[930, 505, 946, 497, 950, 479, 957, 487, 963, 500, 990, 500, 1005, 493, 1015, 494, 1017, 500, 1027, 493, 1040, 499, 1053, 512, 1052, 535, 1066, 555, 1070, 580, 1062, 605, 1050, 612, 967, 616, 955, 605, 946, 588, 948, 555, 947, 540, 931, 522]], values: { "transform.position": [0.2, -0.26, 0.48], "transform.rotation": [2, -4, 0], "transform.scale": [1, 1, 1], "mesh.asset": "Revolver", "mesh.shadows": false } },
];

// `transform` and `light` are the engine's own. The others are guesses at components it will have.
const components = {
    transform: { position: { type: "vector", start: [0, 0, 0] }, rotation: { type: "vector", unit: "degrees", start: [0, 0, 0] }, scale: { type: "vector", start: [1, 1, 1] } },
    light: { kind: { type: "choice", from: ["point", "spot", "sun"], start: "point" }, colour: { type: "colour", start: [1, 1, 1] }, lumens: { type: "number", unit: "lm", least: 0, most: 1600, start: 800 } },
    mesh: { asset: { type: "text", start: "" }, shadows: { type: "switch", start: true } },
    script: { file: { type: "text", start: "" }, openAngle: { type: "number", unit: "degrees", least: 0, most: 180, start: 90 }, sound: { type: "text", start: "" } },
    camera: { view: { type: "number", unit: "degrees", least: 20, most: 120, start: 70 } },
    sound: { event: { type: "text", start: "" }, volume: { type: "number", unit: "", least: 0, most: 1, start: 1 } },
    trigger: { size: { type: "vector", start: [1, 1, 1] } },
};

// `on` is the object a maker is working on now.
const makers = [
    { name: "Otis", job: "Lighting", on: "Lamp" },
    { name: "Wren", job: "Set dressing", on: "Ribbon" },
    { name: "Halden", job: "Door script", on: "Door" },
    { name: "You", job: "Watching", on: "Lamp" },
];

// Seconds since midnight, for the clock the prototype pretends to run on.
const at = (hours, minutes, seconds) => hours * 3600 + minutes * 60 + seconds;

// Oldest first.
const changes = [
    { time: at(14, 11, 20), maker: "You", command: "object.set", on: "Camera", path: "transform.position", was: [0, 1.7, 0], now: [0, 1.62, 0] },
    { time: at(14, 12, 48), maker: "Wren", command: "object.set", on: "Table", path: "mesh.asset", was: "", now: "Floor planks" },
    { time: at(14, 13, 15), maker: "Halden", command: "object.set", on: "Door", path: "mesh.asset", was: "", now: "Door frame" },
    { time: at(14, 14, 2), maker: "Wren", command: "object.set", on: "Boards", path: "transform.position", was: [-2.2, 1.1, 2.25], now: [-2.12, 1.1, 2.25] },
    { time: at(14, 15, 37), maker: "Otis", command: "object.set", on: "Moon", path: "light.kind", was: "point", now: "sun" },
    { time: at(14, 16, 9), maker: "Otis", command: "object.set", on: "Moon", path: "transform.rotation", was: [0, 0, 0], now: [-38, 112, 0] },
    { time: at(14, 17, 44), maker: "Wren", command: "object.create", on: "Floor candles" },
    { time: at(14, 18, 5), maker: "Wren", command: "object.set", on: "Floor candles", path: "mesh.asset", was: "", now: "Tall candle" },
    { time: at(14, 19, 30), maker: "Otis", command: "object.set", on: "Window", path: "mesh.shadows", was: false, now: true },
    { time: at(14, 20, 51), maker: "Wren", command: "object.set", on: "Sheet", path: "mesh.asset", was: "", now: "Linen sheet" },
    { time: at(14, 21, 38), maker: "Wren", command: "object.set", on: "Candles", path: "mesh.asset", was: "", now: "Candle cluster" },
    { time: at(14, 23, 6), maker: "Wren", command: "object.create", on: "Ribbon" },
    { time: at(14, 23, 40), maker: "Wren", command: "object.set", on: "Ribbon", path: "mesh.asset", was: "", now: "Ribbon" },
    { time: at(14, 24, 18), maker: "Otis", command: "object.set", on: "Moon", path: "light.lumens", was: 1200, now: 900 },
    { time: at(14, 25, 2), maker: "Halden", command: "object.add", on: "Door", path: "script" },
    { time: at(14, 25, 31), maker: "Halden", command: "object.set", on: "Door", path: "script.file", was: "", now: "door.luau" },
    { time: at(14, 26, 12), maker: "Wren", command: "object.set", on: "Floor candles", path: "transform.rotation", was: [0, 0, 0], now: [0, 12, 0] },
    { time: at(14, 26, 47), maker: "Otis", command: "object.set", on: "Moon", path: "light.colour", was: [1, 1, 1], now: [0.62, 0.74, 1] },
    { time: at(14, 27, 20), maker: "You", command: "object.set", on: "Table", path: "transform.position", was: [0.1, 0, 2.25], now: [-0.12, 0, 2.25] },
    { time: at(14, 28, 9), maker: "Wren", command: "object.set", on: "Sheet", path: "transform.position", was: [0.1, 0.81, 2.1], now: [-0.12, 0.81, 2.1] },
    { time: at(14, 28, 50), maker: "Halden", command: "object.set", on: "Door", path: "script.openAngle", was: 90, now: 105 },
    { time: at(14, 29, 33), maker: "Otis", command: "object.add", on: "Lamp", path: "light" },
    { time: at(14, 30, 4), maker: "Wren", command: "object.set", on: "Candles", path: "transform.position", was: [0, 0.8, 3.1], now: [-0.11, 0.8, 3.25] },
    { time: at(14, 30, 12), maker: "Otis", command: "object.set", on: "Lamp", path: "light.colour", was: [1, 1, 1], now: [1, 0.72, 0.4] },
    { time: at(14, 30, 58), maker: "You", command: "object.set", on: "Camera", path: "camera.view", was: 90, now: 82 },
    { time: at(14, 31, 26), maker: "Wren", command: "object.set", on: "Ribbon", path: "transform.position", was: [0, 0, 0], now: [-0.95, 0.01, 2.02] },
    { time: at(14, 31, 52), maker: "Wren", command: "object.set", on: "Lamp", path: "light.lumens", was: 800, now: 300 },
    { time: at(14, 32, 7), maker: "Otis", command: "object.set", on: "Lamp", path: "light.lumens", was: 300, now: 450 },
];

// These arrive one at a time while the page is open, so the makers can be seen working.
const coming = [
    { maker: "Otis", on: "Lamp", path: "light.lumens", now: 880 },
    { maker: "Halden", on: "Door", path: "script.sound", now: "door-creak" },
    { maker: "Wren", on: "Ribbon", path: "transform.rotation", now: [0, 41, 0] },
    { maker: "Otis", on: "Moon", path: "light.lumens", now: 840 },
    { maker: "Halden", on: "Door", path: "script.openAngle", now: 98 },
    { maker: "Wren", on: "Floor candles", path: "transform.position", now: [-1.7, 0, 2.2] },
    { maker: "Otis", on: "Window", path: "mesh.shadows", now: false },
];

// `crop` is a piece of the picture: left, top, width, height.
const assets = [
    { name: "Tall candle", kind: "mesh", used: 5, crop: [346, 733, 108, 81] },
    { name: "Candle cluster", kind: "mesh", used: 1, crop: [742, 488, 128, 96] },
    { name: "Linen sheet", kind: "mesh", used: 1, crop: [690, 618, 148, 111] },
    { name: "Ribbon", kind: "mesh", used: 1, crop: [508, 703, 124, 93] },
    { name: "Boards", kind: "mesh", used: 6, crop: [210, 330, 260, 195] },
    { name: "Door frame", kind: "mesh", used: 1, crop: [676, 258, 284, 213] },
    { name: "Revolver", kind: "mesh", used: 1, crop: [920, 478, 176, 132] },
    { name: "Window sill", kind: "mesh", used: 1, crop: [330, 478, 148, 111] },
    { name: "Wallpaper", kind: "material", used: 3, crop: [500, 350, 148, 111] },
    { name: "Floor planks", kind: "material", used: 3, crop: [446, 782, 140, 105] },
    { name: "Brick", kind: "material", used: 1, crop: [494, 560, 88, 66] },
    { name: "Night sky", kind: "texture", used: 1, crop: [30, 338, 72, 54] },
];

// Key times are in seconds on an eight second timeline.
const timeline = {
    name: "door-opens",
    length: 8,
    marks: [{ name: "knock", time: 1.4 }, { name: "latch", time: 3.2 }, { name: "wide open", time: 5.6 }],
    tracks: [
        { on: "Door", path: "transform.rotation", keys: [3.2, 4.1, 5.6] },
        { on: "Lamp", path: "light.lumens", keys: [0, 1.4, 1.6, 3.4, 4.8] },
        { on: "Camera", path: "transform.rotation", keys: [1.4, 2.1, 5.2, 6.4] },
        { on: "Moon", path: "light.lumens", keys: [3.2, 5.6] },
    ],
};

const messages = [
    { time: at(14, 27, 58), from: "runner", text: "Started front-room with no window." },
    { time: at(14, 28, 3), from: "check", text: "door-opens passed." },
    { time: at(14, 28, 50), from: "hub", text: "Reloaded door.luau for one runner." },
    { time: at(14, 30, 31), from: "hub", level: "error", text: "range: Otis sent -50 for Lamp light.lumens. The least it can be is 0." },
    { time: at(14, 31, 14), from: "runner", level: "warning", text: "Door has no script.sound, so it opens in silence." },
    { time: at(14, 32, 7), from: "hub", text: "Told Wren that Otis set Lamp light.lumens to 450, replacing 300." },
];

const commands = [
    { name: "object.create", about: "Make an object in this scene" },
    { name: "object.delete", about: "Delete an object and what's under it" },
    { name: "object.set", about: "Set one value on an object" },
    { name: "object.add", about: "Add a component to an object" },
    { name: "object.remove", about: "Take a component off an object" },
    { name: "object.get", about: "Read an object" },
    { name: "object.list", about: "List the objects in this scene" },
    { name: "scene.list", about: "List the scenes in this project" },
    { name: "scene.create", about: "Make a new scene" },
    { name: "undo", about: "Take back your last change" },
    { name: "redo", about: "Put back what you last undid" },
];
