// Everything the game is made of, as the content area shows it. Like scene.js, it is made up for the prototype.
//
// Which objects use an asset is worked out wherever it can be, from the objects' own values and from `uses`, the assets that one is
// made with. `on` names the objects for what no value in the scene says yet, such as which prefab the Table came from.

// The kinds of asset, in the order the picker lists them. `many` is for a kind whose name isn't made longer by an s.
const sorts = [
    { kind: "model", one: "model" },
    { kind: "material", one: "material" },
    { kind: "light", one: "light" },
    { kind: "colour", one: "colour" },
    { kind: "hud", one: "HUD piece", many: "HUD" },
    { kind: "sound", one: "sound" },
    { kind: "prefab", one: "prefab" },
    { kind: "script", one: "script" },
    { kind: "timeline", one: "timeline" },
];

const assets = [
    // `crop` is a piece of the game's picture: left, top, width, height.
    { kind: "model", name: "Tall candle", crop: [348, 722, 144, 96], uses: ["Candle wax"], facts: { Triangles: "1,240", Size: "0.09 × 0.31 × 0.09 m", Material: "Candle wax", Collision: "Capsule" } },
    { kind: "model", name: "Ribbon", crop: [508, 703, 124, 93], uses: ["Red satin"], facts: { Triangles: "3,860", Size: "0.42 × 0.03 × 0.37 m", Material: "Red satin", Collision: "None" } },
    { kind: "model", name: "Linen sheet", crop: [690, 618, 148, 111], uses: ["Woven linen"], facts: { Triangles: "18,400", Size: "1.12 × 0.34 × 2.05 m", Material: "Woven linen", Collision: "None" } },
    { kind: "model", name: "Revolver", crop: [920, 478, 176, 132], uses: ["Gunmetal"], facts: { Triangles: "24,150", Size: "0.04 × 0.14 × 0.29 m", Material: "Gunmetal", Collision: "None" } },
    { kind: "model", name: "Candle cluster", crop: [742, 488, 128, 96], uses: ["Candle wax"], facts: { Triangles: "9,920", Size: "0.78 × 0.29 × 0.30 m", Material: "Candle wax", Collision: "Box" } },
    { kind: "model", name: "Boards", crop: [210, 330, 260, 195], uses: ["Floor planks"], facts: { Triangles: "2,310", Size: "0.06 × 1.38 × 2.62 m", Material: "Floor planks", Collision: "Box" } },
    { kind: "model", name: "Window sill", crop: [330, 478, 148, 111], uses: ["Painted wood"], facts: { Triangles: "860", Size: "0.24 × 0.05 × 2.50 m", Material: "Painted wood", Collision: "Box" } },
    { kind: "model", name: "Door frame", crop: [676, 258, 284, 213], uses: ["Painted wood"], facts: { Triangles: "1,680", Size: "1.10 × 2.14 × 0.16 m", Material: "Painted wood", Collision: "Mesh" } },

    // How each of these looks is in studio.js, under its name.
    { kind: "material", name: "Brick", facts: { Roughness: "0.92", Metallic: "0", Textures: "Colour, normal, roughness", Resolution: "2048 × 2048" } },
    { kind: "material", name: "Red satin", uses: ["Ribbon red"], facts: { Roughness: "0.34", Metallic: "0", Textures: "Normal", Colour: "Ribbon red" } },
    { kind: "material", name: "Floor planks", facts: { Roughness: "0.48", Metallic: "0", Textures: "Colour, normal, roughness", Resolution: "4096 × 4096" } },
    { kind: "material", name: "Gunmetal", facts: { Roughness: "0.27", Metallic: "1", Textures: "Roughness", Resolution: "1024 × 1024" } },
    { kind: "material", name: "Wallpaper", uses: ["Old gold"], facts: { Roughness: "0.78", Metallic: "0", Textures: "Colour, roughness", Colour: "Old gold" } },
    { kind: "material", name: "Candle wax", uses: ["Tallow"], facts: { Roughness: "0.38", Metallic: "0", "Light through": "12 mm", Colour: "Tallow" } },
    { kind: "material", name: "Woven linen", uses: ["Linen"], facts: { Roughness: "0.96", Metallic: "0", Textures: "Normal", Colour: "Linen" } },
    { kind: "material", name: "Old plaster", on: ["Broken plaster"], facts: { Roughness: "0.88", Metallic: "0", Textures: "Colour, normal", Resolution: "2048 × 2048" } },
    { kind: "material", name: "Painted wood", facts: { Roughness: "0.55", Metallic: "0", Textures: "Colour, normal, roughness", Resolution: "2048 × 2048" } },

    // `place` is where the light hangs over the floor it is shown on, and `shape` is what gets in its way. studio.js draws the pool.
    { kind: "light", name: "Candle flame", on: ["Lamp"], colour: [1, 0.72, 0.4], lumens: 450, place: [-0.1, 0.02, 0.1], shape: "round", facts: { Kind: "Point", Lumens: "450 lm", Reach: "6 m", Shadows: "Soft" } },
    { kind: "light", name: "Moonbeam", on: ["Moon"], colour: [0.62, 0.74, 1], lumens: 900, place: [-5, 2.4, 1.2], shape: "boards", facts: { Kind: "Sun", Lumens: "900 lm", Reach: "Everywhere", Shadows: "Sharp" } },
    { kind: "light", name: "Hall lantern", colour: [1, 0.84, 0.62], lumens: 620, place: [0.05, 1.9, 0], shape: "cone", facts: { Kind: "Spot, 48°", Lumens: "620 lm", Reach: "9 m", Shadows: "Soft" } },
    { kind: "light", name: "Muzzle flash", colour: [1, 0.9, 0.74], lumens: 1600, place: [0.75, -0.5, 0.3], shape: "round", facts: { Kind: "Point", Lumens: "1,600 lm", Reach: "4 m", Lasts: "0.06 s" } },
    { kind: "light", name: "Power-up glow", colour: [0.42, 1, 0.6], lumens: 380, place: [0.1, -0.6, 0], shape: "round", facts: { Kind: "Point", Lumens: "380 lm", Reach: "3 m", Shadows: "None" } },

    { kind: "colour", name: "Ribbon red", colour: [0.663, 0.114, 0.125], facts: { Meant: "Danger, and what to follow" } },
    { kind: "colour", name: "Candle", colour: [1, 0.72, 0.4], facts: { Meant: "Any flame" } },
    { kind: "colour", name: "Moonlight", colour: [0.62, 0.74, 1], facts: { Meant: "Whatever comes from outside" } },
    { kind: "colour", name: "Linen", colour: [0.847, 0.776, 0.651], facts: { Meant: "Cloth, and words on the HUD" } },
    { kind: "colour", name: "Old gold", colour: [0.443, 0.333, 0.157], facts: { Meant: "Walls" } },
    { kind: "colour", name: "Night", colour: [0.153, 0.224, 0.306], facts: { Meant: "The sky past the boards" } },
    { kind: "colour", name: "Tallow", colour: [0.941, 0.882, 0.757], facts: { Meant: "Wax" } },
    { kind: "colour", name: "Soot", colour: [0.106, 0.094, 0.086], facts: { Meant: "The darkest dark" } },

    // `crop` is the part of the game a piece sits over. pictures.js draws the piece, under its name.
    { kind: "hud", name: "Points", on: ["Player"], crop: [410, 770, 190, 126], facts: { Shows: "player.points", Sits: "Bottom left", Appears: "Always" } },
    { kind: "hud", name: "Hold prompt", on: ["Door"], crop: [690, 374, 264, 176], facts: { Shows: "door.cost", Sits: "Under the middle", Appears: "Within 1.5 m of a door" } },
    { kind: "hud", name: "Ammo", on: ["Player", "Revolver"], crop: [930, 560, 330, 220], facts: { Shows: "weapon.loaded, weapon.spare", Sits: "Bottom right", Appears: "With a weapon in hand" } },
    { kind: "hud", name: "Round", on: ["Player"], crop: [470, 236, 210, 140], facts: { Shows: "match.round", Sits: "Top left", Appears: "Always" } },
    { kind: "hud", name: "Health", on: ["Player"], crop: [170, 590, 320, 213], facts: { Shows: "player.health", Sits: "Bottom left", Appears: "Below 100" } },
    { kind: "hud", name: "Crosshair", on: ["Player", "Revolver"], crop: [474, 330, 180, 120], facts: { Shows: "weapon.spread", Sits: "Middle", Appears: "When not aiming" } },

    // `length` is in seconds. `beats` are the moments something is heard: when, how loud from 0 to 1, how long it takes to die away,
    // and how fast it stutters, in times a second. `bed` is the noise under all of it.
    { kind: "sound", name: "door-creak", length: 2.4, bed: 0.04, beats: [[0.1, 0.45, 0.5, 17], [0.62, 0.9, 0.7, 26], [1.45, 0.6, 0.4, 34], [2.02, 0.35, 0.16, 0]], facts: { Channels: "Mono", Loudness: "−21 LUFS", Plays: "Once, from where the object stands" } },
    { kind: "sound", name: "revolver-shot", length: 1.8, bed: 0.01, on: ["Revolver"], beats: [[0.06, 1, 0.13, 0], [0.12, 0.6, 0.5, 0], [0.5, 0.2, 0.7, 0]], facts: { Channels: "Stereo", Loudness: "−9 LUFS", Plays: "Once, in the player's ears" } },
    { kind: "sound", name: "wind-in-boards", length: 14, bed: 0.16, on: ["Boards"], beats: [[1, 0.45, 3.4, 0.9], [5.6, 0.7, 3.8, 1.2], [10.4, 0.4, 2.6, 0.8]], facts: { Channels: "Stereo", Loudness: "−32 LUFS", Plays: "Over and over" } },
    { kind: "sound", name: "candle-flutter", length: 3.2, bed: 0.07, on: ["Candles", "Floor candles"], beats: [[0.3, 0.3, 0.2, 11], [0.95, 0.5, 0.26, 13], [1.4, 0.26, 0.2, 9], [2.2, 0.42, 0.36, 12]], facts: { Channels: "Mono", Loudness: "−38 LUFS", Plays: "Over and over, now and then" } },
    { kind: "sound", name: "door-latch", length: 0.7, bed: 0.01, beats: [[0.07, 0.62, 0.05, 0], [0.3, 1, 0.07, 0], [0.41, 0.34, 0.12, 0]], facts: { Channels: "Mono", Loudness: "−18 LUFS", Plays: "Once, from where the object stands" } },
    { kind: "sound", name: "floor-groan", length: 2.9, bed: 0.03, on: ["Floor"], beats: [[0.3, 0.75, 1.1, 7], [1.7, 0.4, 0.8, 5]], facts: { Channels: "Mono", Loudness: "−26 LUFS", Plays: "Once, under a step" } },
    { kind: "sound", name: "round-start", length: 6, bed: 0.03, beats: [[0.2, 0.5, 1.2, 0], [1.4, 0.66, 1.2, 0], [2.6, 1, 2.8, 5]], facts: { Channels: "Stereo", Loudness: "−14 LUFS", Plays: "Once, everywhere" } },

    // `holds` is the assets inside, the biggest first.
    { kind: "prefab", name: "Laid table", on: ["Table"], holds: ["Linen sheet", "Candle cluster", "Candle flame"], facts: { Objects: "4" } },
    { kind: "prefab", name: "Locked door", on: ["Door"], holds: ["Door frame", "door.luau", "Hold prompt"], facts: { Objects: "2" } },
    { kind: "prefab", name: "Boarded window", on: ["Window"], holds: ["Boards", "Moonbeam", "wind-in-boards"], facts: { Objects: "8" } },
    { kind: "prefab", name: "First player", on: ["Player"], holds: ["Revolver", "Ammo", "revolver-shot"], facts: { Objects: "3" } },
    { kind: "prefab", name: "Lit candle", on: ["Floor candles"], holds: ["Tall candle", "Candle wax", "Candle flame"], facts: { Objects: "2" } },

    { kind: "script", name: "door.luau", facts: { Lines: "64", Listens: "use, round.started", Values: "openAngle, sound" }, lines: [
        "-- Opens when it's paid for.",
        "local door = script.object",
        "local cost = 750",
        "",
        "function door.use(player)",
        "    if player.points < cost then",
        "        return refuse(player)",
        "    end",
        "    player.points -= cost",
        "    timeline.play(\"door-opens\")",
        "end",
    ] },
    { kind: "script", name: "candle.luau", on: ["Lamp"], facts: { Lines: "22", Listens: "step", Values: "None" }, lines: [
        "-- A flame is never still.",
        "local light = script.object.light",
        "local steady = light.lumens",
        "",
        "function script.step(time)",
        "    local sway = noise(time * 3)",
        "    light.lumens = steady",
        "        * (1 + sway * 0.03)",
        "end",
    ] },
    { kind: "script", name: "rounds.luau", facts: { Lines: "118", Listens: "zombie.died, player.died", Values: "None" }, lines: [
        "local round = 0",
        "local left = 0",
        "",
        "local function start()",
        "    round += 1",
        "    left = 6 + round * 4",
        "    sound.play(\"round-start\")",
        "    event.send(\"round.started\")",
        "end",
        "",
        "event.on(\"zombie.died\", count)",
    ] },
    { kind: "script", name: "revolver.luau", on: ["Revolver"], facts: { Lines: "91", Listens: "fire, reload", Values: "None" }, lines: [
        "local gun = script.object",
        "local loaded, spare = 6, 24",
        "",
        "function gun.fire(player)",
        "    if loaded == 0 then",
        "        return gun.reload()",
        "    end",
        "    loaded -= 1",
        "    sound.play(\"revolver-shot\")",
        "    hit(player.look, 40)",
        "end",
    ] },

    // Key times are in seconds. The objects on its tracks are the ones that use a timeline.
    { kind: "timeline", ...timeline, facts: { Plays: "When door.luau opens the door" } },
    { kind: "timeline", name: "candles-catch", length: 5, marks: [{ name: "first flame", time: 0.6 }], tracks: [
        { on: "Floor candles", path: "light.lumens", keys: [0.6, 1.1, 1.5] },
        { on: "Candles", path: "light.lumens", keys: [1.4, 1.8, 2.3, 2.9] },
        { on: "Lamp", path: "light.lumens", keys: [2.8, 3.3, 4.4] },
    ], facts: { Plays: "When the match starts" } },
    { kind: "timeline", name: "table-shakes", length: 3, marks: [{ name: "thud", time: 0.9 }], tracks: [
        { on: "Table", path: "transform.position", keys: [0.9, 1, 1.12, 1.26, 1.45] },
        { on: "Sheet", path: "transform.position", keys: [1, 1.3, 2.1] },
        { on: "Candles", path: "light.lumens", keys: [0.9, 1.05, 1.9, 2.6] },
        { on: "Camera", path: "transform.rotation", keys: [0.9, 1.1, 1.6] },
    ], facts: { Plays: "At round 5" } },
];

const sort = (asset) => sorts.find((sort) => sort.kind === asset.kind);

// Whether an object names this asset in one of its values, wears its colour, is moved by it, or is listed as using it.
function holds(object, asset) {
    if (asset.on?.includes(object.name) || asset.tracks?.some((track) => track.on === object.name)) return true;
    if (asset.kind === "colour") return hex(asset.colour) === (object.values["light.colour"] && hex(object.values["light.colour"]));
    return Object.values(object.values).includes(asset.name);
}

// The objects in the scene that use an asset, either themselves or through another asset that is made with it.
function users(asset) {
    const makes = assets.filter((other) => other.uses?.includes(asset.name));
    return objects.filter((object) => holds(object, asset) || makes.some((other) => users(other).includes(object)));
}
