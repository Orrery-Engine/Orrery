// The view's light on the frame round it. The picture is the only lamp in the window, so the edge of a panel that faces it
// catches what the nearest part of the room gives off: candlelight beside the bright wall, a little moon beside the window,
// next to nothing where the room is dark. It follows the same lights as the picture, so it goes out and changes colour with them.
//
// This file works out the colour along each edge and hands it to the styles as `--lit`. look.css decides how much of it a
// surface shows and how far it reaches.

// How much light each hundredth of the picture gives off, in thousandths, split by where it comes from. The picture was measured
// with the Lamp out and with the moon out, since a page opened from disk can't read it. Each row is 16 squares of 100 pixels.
const given = [
    { from: "lamp", colour: [1, 0.608, 0.307], squares: [
        1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0,
        0, 0, 2, 2, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0,
        1, 1, 1, 1, 3, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0,
        0, 1, 1, 3, 5, 3, 1, 0, 0, 2, 1, 0, 0, 0, 0, 0,
        1, 2, 2, 4, 15, 16, 3, 0, 0, 3, 2, 1, 0, 0, 0, 0,
        1, 4, 13, 16, 40, 36, 5, 12, 6, 30, 4, 0, 0, 0, 0, 1,
        12, 22, 35, 42, 84, 40, 23, 86, 34, 38, 1, 0, 0, 0, 0, 1,
        20, 29, 67, 49, 25, 37, 319, 485, 150, 26, 8, 0, 0, 0, 2, 2,
        25, 33, 19, 19, 37, 35, 66, 11, 0, 0, 13, 1, 0, 0, 0, 3,
    ] },
    { from: "candles", colour: [1, 0.542, 0.221], squares: [
        1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0,
        0, 0, 1, 2, 1, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 1, 1, 3, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0,
        0, 0, 1, 3, 7, 4, 1, 0, 0, 2, 1, 0, 0, 0, 0, 0,
        2, 2, 3, 13, 34, 25, 4, 0, 0, 4, 2, 1, 0, 0, 0, 0,
        8, 7, 25, 125, 141, 66, 6, 173, 127, 10, 1, 0, 0, 0, 0, 1,
        19, 39, 81, 125, 307, 137, 9, 43, 26, 5, 0, 0, 0, 0, 0, 1,
        27, 61, 181, 204, 110, 140, 35, 34, 12, 3, 1, 0, 0, 0, 2, 2,
        35, 65, 54, 153, 73, 33, 4, 1, 0, 0, 2, 0, 0, 0, 0, 1,
    ] },
    { from: "moon", colour: [0.344, 0.615, 1], squares: [
        2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 15, 12, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 3, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        29, 22, 17, 6, 0, 0, 0, 0, 1, 2, 0, 0, 0, 0, 0, 0,
        1, 1, 4, 6, 0, 1, 0, 0, 1, 2, 0, 0, 0, 0, 0, 0,
        1, 1, 0, 0, 1, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 4, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 1, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    ] },
];
const square = 100;
// How far into the room an edge sees, in the picture's pixels. A small number makes the edge a mirror of the nearest square.
const sees = 95;
// The light at which a surface shows half of all it can, and the most of its own colour it can lose. Set by eye. Above the half
// it flattens out, so the edge under the sheet doesn't burn while the one beside the window can still be seen.
const half = 40;
const most = 0.9;
// How many places along an edge the light is worked out for.
const places = 14;

// Every edge that catches light, whether it runs down the side of the view or along the bottom, and what reaches each place on it
// from the Lamp, the candles and the moon as they were in the picture.
const edges = [...document.querySelectorAll("[data-lit]")].map((surface) => ({ surface, down: surface.dataset.lit !== "bottom", places: [], lit: "" }));

// Works out what reaches each place along every edge. It only changes when the frame changes shape.
function survey() {
    const picture = document.querySelector(".picture").getBoundingClientRect();
    // Only the game's own side of the view gives light. The clay room has none to spare.
    const seen = gameSight.pane.getBoundingClientRect();
    const frame = view.getBoundingClientRect();
    const scale = 1600 / picture.width;
    const pane = { left: (seen.left - picture.left) * scale, right: (seen.right - picture.left) * scale, top: (seen.top - picture.top) * scale, bottom: (seen.bottom - picture.top) * scale };

    const spill = document.querySelector(".spill").style;
    for (const side of ["left", "top", "width", "height"]) spill[side] = `${frame[side]}px`;

    for (const edge of edges) {
        const box = edge.surface.getBoundingClientRect();
        const beside = edge.surface.dataset.lit;
        edge.places = Array.from({ length: places }, (_, place) => {
            const share = place / (places - 1);
            const x = edge.down ? (frame[beside] - picture.left) * scale : (box.left + box.width * share - picture.left) * scale;
            const y = edge.down ? (box.top + box.height * share - picture.top) * scale : pane.bottom;
            const sums = given.map(() => 0);
            for (let index = 0; index < given[0].squares.length; index++) {
                const left = (index % 16) * square;
                const top = Math.floor(index / 16) * square;
                // A square that the view cuts off gives only the part of it that shows.
                const wide = Math.max(0, Math.min(left + square, pane.right) - Math.max(left, pane.left));
                const tall = Math.max(0, Math.min(top + square, pane.bottom) - Math.max(top, pane.top));
                const far = ((left + square / 2 - x) ** 2 + (top + square / 2 - y) ** 2) / sees ** 2;
                const sight = (wide * tall) / square ** 2 / (1 + far) ** 2;
                given.forEach((source, which) => (sums[which] += source.squares[index] * sight));
            }
            return sums;
        });
    }
}

// Colours every edge for the light in the room now. `lamp` and `moon` are how strong each is beside the picture, for red, green
// and blue, and `candles` is one number.
function graze(room) {
    for (const edge of edges) {
        const stops = edge.places.map((sums) => {
            const light = [0, 0, 0];
            given.forEach(({ from, colour }, which) => {
                for (let part = 0; part < 3; part++) light[part] += sums[which] * colour[part] * (from === "candles" ? room.candles : room[from][part]);
            });
            const top = Math.max(...light, 0.001);
            const amount = (light[0] + light[1] + light[2]) / 3;
            const strength = (most * amount) / (amount + half);
            return `rgb(${light.map((part) => Math.round(255 * (part / top) ** 0.7)).join(" ")} / ${strength.toFixed(2)})`;
        });
        const lit = `linear-gradient(${edge.down ? "to bottom" : "to right"}, ${stops.join(", ")})`;
        if (lit !== edge.lit) edge.surface.style.setProperty("--lit", lit);
        edge.lit = lit;
    }
}
