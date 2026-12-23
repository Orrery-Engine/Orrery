// The picture on each asset's card, one way of drawing for each kind, so a thing is known by its picture before its name is read.
// They share one frame, three wide by two tall, and one light, which comes from up and to the left. What isn't lit by it, such as a
// waveform, lies on a face that is. The inspector shows the same picture larger, and a prefab holds small ones.

// The size the pictures are drawn at. A larger one is the same drawing scaled up.
const sheet = { wide: 144, high: 96 };

// The game's own colours, for what the game draws.
const tinted = (name) => hex(assets.find((asset) => asset.kind === "colour" && asset.name === name).colour);

// Cuts a piece of the game's picture to a shape, by widening it or making it taller. No smaller than `least` pixels, or it blurs.
function piece([left, top, width, height], shape, least = 0) {
    const across = Math.max(width, height * shape, least);
    const down = across / shape;
    const held = (at, most) => Math.min(most, Math.max(0, at));
    return cut([held(left + (width - across) / 2, 1600 - across), held(top + (height - down) / 2, 900 - down), across, down]);
}

const drawing = (inside, look = "") => `<svg class="${look}" viewBox="0 0 ${sheet.wide} ${sheet.high}" aria-hidden="true">${inside}</svg>`;

// How loud a sound is at a moment, from 0 to 1. Each beat starts at once and dies away, stuttering if it is that sort of sound.
function loudness(sound, time) {
    const bed = sound.bed * (0.4 + rough(time * 5, 1) * 1.2);
    return sound.beats.reduce((loudest, [start, loud, fade, stutter]) => {
        const since = time - start;
        if (since < 0) return loudest;
        // A slow sound swells before it fades. A knock doesn't.
        const swell = stutter ? smooth(0, fade * 0.35, since) : 1;
        const shake = stutter ? 0.3 + 0.7 * Math.abs(Math.sin(Math.PI * stutter * since)) : 1;
        return Math.max(loudest, loud * swell * shake * Math.exp(-((since / fade) ** 2) * 1.6) * (0.72 + rough(time * 60, 4) * 0.36));
    }, bed);
}

function waveform(sound, bars) {
    const edge = 8;
    const gap = (sheet.wide - edge * 2) / bars;
    const strokes = Array.from({ length: bars }, (_, bar) => {
        // The loudest of a few moments inside the bar, as a single one could fall between two stutters.
        const loud = Math.max(...[0.1, 0.3, 0.5, 0.7, 0.9].map((part) => loudness(sound, ((bar + part) / bars) * sound.length)));
        const tall = Math.max(0.5, loud * 35);
        return `M${(edge + gap * (bar + 0.5)).toFixed(2)} ${(48 - tall).toFixed(1)}V${(48 + tall).toFixed(1)}`;
    });
    return `<path d="${strokes.join("")}" stroke-width="${(gap * 0.52).toFixed(2)}"/>`;
}

// The HUD as the game draws it, in the game's own lettering and colours.
const hud = {
    "Points": () => `<text x="14" y="42" class="small" fill="#${tinted("Candle")}">+130</text><text x="13" y="72" class="figure" font-size="33">128,450</text>`,
    "Hold prompt": () => `<text x="30" y="47" class="word" text-anchor="end">Hold</text>
        <rect x="36" y="32" width="22" height="22" rx="4" fill="rgb(0 0 0 / 0.55)"/><path d="M36 44h22v6a4 4 0 0 1-4 4h-14a4 4 0 0 1-4-4z" fill="#${tinted("Candle")}" opacity="0.5"/><rect x="36.5" y="32.5" width="21" height="21" rx="3.5" class="line"/>
        <text x="47" y="48" class="word" text-anchor="middle" font-weight="700">E</text><text x="64" y="47" class="word">to open door</text>
        <text x="72" y="72" class="word" text-anchor="middle" fill="#${tinted("Candle")}">750</text>`,
    "Ammo": () => `<text x="72" y="61" class="figure" font-size="50" text-anchor="end">5</text><text x="80" y="61" class="figure" font-size="25" opacity="0.6">/ 24</text>
        ${[0, 1, 2, 3, 4, 5].map((round) => `<path d="M${40 + round * 11} 80v-6q0-4 3-6 3 2 3 6v6z" class="${round < 5 ? "full" : "line"}"/>`).join("")}`,
    "Round": () => `<text x="72" y="26" class="small" text-anchor="middle" opacity="0.75">Round</text><text x="72" y="80" class="figure" font-size="64" text-anchor="middle" fill="#D2302F">12</text>`,
    "Health": () => `<path d="M14 45h6v-6h6v6h6v6h-6v6h-6v-6h-6z" class="full"/><text x="40" y="57" class="figure" font-size="25">64</text>
        ${[0, 1, 2, 3, 4].map((part) => `<rect x="${14 + part * 24}" y="67" width="21" height="6" rx="1.5" class="full" opacity="${part < 3 ? 1 : 0.2}"/>`).join("")}<rect x="86" y="67" width="5" height="6" rx="1.5" class="full"/>`,
    "Crosshair": () => `<path d="M72 24v12M72 60v12M48 48h12M84 48h12" class="line" stroke-width="2.5"/><circle cx="72" cy="48" r="1.7" class="full"/>`,
};

// Enough of Luau's look to read a few lines by: notes stand back, its own words come forward, and quoted names are warm.
const luau = (line) => safe(line)
    .replace(/&#34;.*?&#34;/g, (quoted) => `<q>${quoted}</q>`)
    .replace(/^\s*--.*/, (note) => `<i>${note}</i>`)
    .replace(/\b(local|function|if|then|return|end)\b(?![^<]*<\/[iq]>)/g, "<b>$1</b>");

// The keys of each track on their moments, under a ruler in seconds. The larger one has room for whose track it is.
function tracks(timeline, large) {
    const left = large ? 40 : 10;
    const at = (time) => left + (time / timeline.length) * (sheet.wide - left - 9);
    const ticks = Array.from({ length: timeline.length + 1 }, (_, second) => `<path class="tick" d="M${at(second)} 9v${second % 2 ? 3 : 5}"/>`);
    const marks = timeline.marks.map((mark) => `<path class="mark" d="M${at(mark.time)} 14V90"/><circle class="mark" cx="${at(mark.time)}" cy="14" r="1.6"/>`);
    const rows = timeline.tracks.map((track, index) => {
        const y = 21 + (index + 0.5) * (68 / timeline.tracks.length);
        const [first, last] = [at(track.keys[0]), at(track.keys.at(-1))];
        const keys = track.keys.map((time) => `<path class="key" d="M${at(time)} ${y - 3.6}l3.6 3.6-3.6 3.6-3.6-3.6z"/>`);
        return `${large ? `<text x="5" y="${y + 1.8}">${track.on}</text>` : ""}<path class="track" d="M${left} ${y}H${sheet.wide - 9}"/><rect class="span" x="${first - 6}" y="${y - 6}" width="${last - first + 12}" height="12" rx="3"/>${keys.join("")}`;
    });
    return ticks.join("") + marks.join("") + rows.join("");
}

// `shape` is how many times as wide as it is tall the frame is, for the pieces of the game's picture. `large` is for the inspector.
function still(asset, { shape = 1.5, large = false } = {}) {
    const exposure = (halves = 1) => `<canvas width="${large ? 660 : 288}" height="${(large ? 440 : 192) * halves}" data-expose="${asset.name}"></canvas>`;
    const frame = (inside, style = "") => `<span class="still" data-kind="${asset.kind}" style="${style}" aria-hidden="true">${inside}</span>`;
    const draw = {
        model: () => frame("", piece(asset.crop, shape, large ? 230 : 0)),
        material: () => frame(exposure(2)),
        light: () => frame(exposure()),
        colour: () => frame(`<span class="code ${asset.colour[0] * 0.3 + asset.colour[1] * 0.59 + asset.colour[2] * 0.11 > 0.45 ? "pale" : ""}">#${hex(asset.colour)}</span>`, `--paint: ${paint(asset.colour)}`),
        hud: () => frame(drawing(hud[asset.name]()), piece(asset.crop, shape)),
        sound: () => frame(`${drawing(waveform(asset, large ? 92 : 46), "wave")}${drawing(waveform(asset, large ? 92 : 46), "wave heard")}<i class="head"></i>`, `--length: ${asset.length}s`),
        prefab: () => frame(`<span class="inside">${asset.holds.map((name) => still(assets.find((other) => other.name === name), { shape: 1 })).join("")}</span>`),
        script: () => frame(`<code>${asset.lines.map(luau).join("\n")}</code>`),
        timeline: () => frame(drawing(tracks(asset, large))),
    };
    return draw[asset.kind]();
}
