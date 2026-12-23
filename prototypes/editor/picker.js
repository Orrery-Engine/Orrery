// The colour picker: a square of every strength and brightness of one hue, and a strip to choose the hue.
// It changes the selected object's colour as the pointer moves and records one change when it closes.

const picker = document.getElementById("picker");
// The colour being changed: whose it is, its path, what it was, and its hue, which a grey can't remember.
let painting;

// A colour as its hue in degrees, then how strong and how bright it is, each from 0 to 1.
function tint([red, green, blue]) {
    const most = Math.max(red, green, blue);
    const spread = most - Math.min(red, green, blue);
    let hue = 0;
    if (spread && most === red) hue = ((green - blue) / spread) % 6;
    else if (spread && most === green) hue = (blue - red) / spread + 2;
    else if (spread) hue = (red - green) / spread + 4;
    return [(hue * 60 + 360) % 360, most ? spread / most : 0, most];
}

function mixed(hue, strength, bright) {
    const part = (shift) => {
        const place = (shift + hue / 60) % 6;
        return Number((bright - bright * strength * Math.max(0, Math.min(place, 4 - place, 1))).toFixed(3));
    };
    return [part(5), part(3), part(1)];
}

function pick(swatch) {
    const { path } = aim(swatch);
    painting = { object: chosen, path, was: chosen.values[path], hue: tint(chosen.values[path])[0] };
    shade();
    place(picker, swatch);
}

function shade() {
    const [, strength, bright] = tint(chosen.values[painting.path]);
    picker.style.setProperty("--hue", painting.hue);
    picker.style.setProperty("--across", `${strength * 100}%`);
    picker.style.setProperty("--down", `${(1 - bright) * 100}%`);
}

picker.addEventListener("pointerdown", (press) => {
    const area = press.target.closest(".shade, .hue");
    if (!area) return;
    const box = area.getBoundingClientRect();
    const share = (at, start, size) => Math.min(1, Math.max(0, (at - start) / size));
    const to = (event) => {
        const [, strength, bright] = tint(chosen.values[painting.path]);
        const across = share(event.clientX, box.left, box.width);
        if (area.matches(".hue")) painting.hue = across * 360;
        const colour = area.matches(".hue") ? mixed(painting.hue, strength, bright) : mixed(painting.hue, across, 1 - share(event.clientY, box.top, box.height));
        chosen.values[painting.path] = colour;
        sync(chosen, painting.path);
        shade();
    };
    to(press);
    follow(press, area, (across, event) => to(event), () => {});
});

// Closing the picker is what makes the change, so a long drag through many colours is still one change. The press that closed it may
// have selected something else by now.
picker.addEventListener("toggle", (event) => {
    if (event.newState === "closed") record("You", painting.object, painting.path, painting.was);
});
