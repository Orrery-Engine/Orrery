// Small pictures of things: a piece of the game's picture for whatever can be seen in it, a pool of its own colour for a light.

// Shows only one piece of the picture, given as left, top, width and height in its own pixels.
const cut = ([left, top, width, height]) => `background-size: ${(1600 / width) * 100}% ${(900 / height) * 100}%; background-position: ${(left / (1600 - width || 1)) * 100}% ${(top / (900 - height || 1)) * 100}%`;

// The piece of the picture round an object, `shape` times as wide as it is tall. No smaller than 72 pixels, or it blurs.
function around(object, shape) {
    const points = object.outline.flat();
    const across = points.filter((_, index) => index % 2 === 0);
    const down = points.filter((_, index) => index % 2);
    const [left, right, top, bottom] = [Math.min(...across), Math.max(...across), Math.min(...down), Math.max(...down)];

    const height = Math.min(900, 1600 / shape, 1.12 * Math.max(bottom - top, (right - left) / shape, 64));
    const width = height * shape;
    const held = (at, most) => Math.min(most, Math.max(0, at));
    return [held((left + right - width) / 2, 1600 - width), held((top + bottom - height) / 2, 900 - height), width, height];
}

// How a light looks from outside: its colour, and how strong it is from 0 to 1. The eye sees strength by its square root.
const shine = (object) => ({ "--paint": paint(object.values["light.colour"]), "--power": Math.min(1, Math.sqrt(object.values["light.lumens"] / 1600)).toFixed(3) });
const shining = (object) => `data-light="${object.id}" style="${Object.entries(shine(object)).map((pair) => pair.join(": ")).join("; ")}"`;

// Every pool and bulb on the page that stands for this light follows it, without being drawn again.
function relight(object) {
    for (const mark of document.querySelectorAll(`[data-light="${object.id}"]`)) for (const [name, value] of Object.entries(shine(object))) mark.style.setProperty(name, value);
}

function portrait(object, shape = 1) {
    if (object.kind === "light") return `<span class="portrait pool" ${shining(object)}></span>`;
    if (object.outline) return `<span class="portrait" style="${cut(around(object, shape))}"></span>`;
    // A camera's portrait is what it sees.
    if (object.kind === "camera") return `<span class="portrait" style="${cut([(1600 - 900 * shape) / 2, 0, 900 * shape, 900])}"></span>`;
    return `<span class="portrait bare">${icon(glyph(object), 20)}</span>`;
}
