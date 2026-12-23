// Light or dark, and which accent. Both are remembered, and until somebody chooses the page is dark whatever Windows says, since dark
// comes first in the design. It is read in the page's head, so the page is never drawn in the wrong one.
//
// Going from one to the other is a movement of light. It spreads over the frame from whatever was pressed, and goes back into it when
// the room is made dark. The browser keeps a picture of the frame as it was, the page changes under it at once, and the light one of
// the two is laid on top and shown only as far as the light has got. So nothing is laid out or worked out again on the way.

const looks = {
    system: matchMedia("(prefers-color-scheme: light)"),
    appearance: "dark",
    accent: "blue",
    get light() {
        return this.appearance === "system" ? this.system.matches : this.appearance === "light";
    },
};
const accents = ["blue", "cyan", "amber", "graphite"];

// A browser can refuse a page opened from disk its storage. Then the choice lasts until the page is closed.
try {
    looks.appearance = ["system", "light", "dark"].find((name) => name === localStorage.getItem("appearance")) ?? "dark";
    looks.accent = accents.find((name) => name === localStorage.getItem("accent")) ?? "blue";
} catch {}

const page = document.documentElement;
const wear = (light) => {
    page.classList.toggle("day", light);
    page.dataset.accent = looks.accent;
};
wear(looks.light);

// Puts the page in one or the other at once, with the clay room, which takes its colours from the styles.
function dress(light) {
    wear(light);
    inks.clear();
    if (paintRoom && roomShown()) paintScene();
}

// How far the light has got, from 0, dark, to 1, light. It's a spring like the frame's, so it can be turned round on the way.
const daylight = { at: 0, speed: 0, pull: 7.5, running: null };
// How wide the soft edge of the light is, in pixels. look.css draws it.
const penumbra = 420;
// The spring's slow start and its long finish are cut off by this much at each end, since the light is out of sight for both.
const ends = 0.07;

// Brings the page to what's been chosen. `from` is the button the light comes out of.
function turnOver(from) {
    const before = page.classList.contains("day");
    // Light that's on its way sees for itself that it has been told to turn round.
    if (daylight.running || looks.light === before) return;
    if (calm.matches || !document.startViewTransition) return dress(looks.light);
    // The command box goes back into its pill first, and the light comes out of the pill.
    if (palette.open.at > 0.01) return requestAnimationFrame(() => turnOver(from));

    // Colours that ease under the pointer would ease here as well, and trail behind the light.
    page.classList.add("turning");
    daylight.running = document.startViewTransition(() => dress(!before));

    daylight.running.ready.then(() => {
        const box = from.getBoundingClientRect();
        const [x, y] = [box.left + box.width / 2, box.top + box.height / 2];
        const far = Math.hypot(Math.max(x, innerWidth - x), Math.max(y, innerHeight - y)) + penumbra;
        page.style.setProperty("--source", `${x}px ${y}px`);
        Object.assign(daylight, { at: before ? 1 - ends : ends, speed: 0 });
        const spread = page.animate({ "--lightAt": ["0px", `${far}px`] }, { duration: 1000, fill: "both", pseudoElement: `::view-transition-${before ? "old" : "new"}(root)` });
        spread.pause();

        const step = (time, last) => {
            // The browser gives up on its pictures when the window changes size.
            if (!daylight.running) return;
            const goal = Number(looks.light);
            pulled(daylight, goal, Math.min(0.05, (time - last) / 1000));
            // It is over once the light is past the furthest corner, and not when the spring has settled, which nobody would see.
            const share = limit((daylight.at - ends) / (1 - 2 * ends));
            spread.currentTime = share * 1000;
            if (share !== goal) return requestAnimationFrame((next) => step(next, time));
            // Turned round, it has ended where it began.
            if (page.classList.contains("day") !== looks.light) dress(looks.light);
            daylight.running.skipTransition();
        };
        // The browser takes a frame or two to paint the two pictures, and the light sets off once they're there.
        requestAnimationFrame(() => requestAnimationFrame((time) => step(time, time)));
    }, () => {
        // The browser won't draw it, as when the window is hidden. The page has changed all the same.
    });
    daylight.running.finished.finally(() => {
        page.classList.remove("turning");
        daylight.running = null;
        turnOver(from);
    });
}

// Until the light has arrived the browser sends every press to the page itself, as what's under the pointer is only a picture. A press
// on a button is passed on to it, or nobody could turn the light round. An open panel takes such a press for one outside it and shuts,
// so when the press was inside it is opened again before anybody sees.
const spans = (box, event) => event.clientX > box.left && event.clientX < box.right && event.clientY > box.top && event.clientY < box.bottom;
let panelled = null;
page.addEventListener("pointerdown", (event) => {
    const open = document.querySelector("#settings:popover-open");
    panelled = open && spans(open.getBoundingClientRect(), event) ? open : null;
});
page.addEventListener("click", (event) => {
    if (!daylight.running || event.target !== page) return;
    panelled?.showPopover();
    [...(panelled ?? document).querySelectorAll("button")].find((button) => spans(button.getBoundingClientRect(), event) && !button.closest("[inert]"))?.click();
});

// Remembers a choice, marks its button and brings the page to it.
function decide(name, choice, from) {
    looks[name] = choice;
    try {
        localStorage.setItem(name, choice);
    } catch {}
    tick();
    if (name === "appearance") return turnOver(from);
    // An accent is a small change in many places, so it crosses over where it is.
    if (calm.matches || daylight.running || !document.startViewTransition) return dress(page.classList.contains("day"));
    document.startViewTransition(() => dress(looks.light)).ready.catch(() => {});
}

function tick() {
    for (const name of ["appearance", "accent"]) for (const button of document.querySelectorAll(`#settings [data-${name}]`)) button.setAttribute("aria-checked", button.dataset[name] === looks[name]);
    glide(document.querySelector("#settings [aria-label='Appearance']"));
}

looks.system.addEventListener("change", () => turnOver(document.querySelector("[popovertarget='settings']")));

document.addEventListener("DOMContentLoaded", () => {
    tick();
    document.getElementById("settings").addEventListener("click", (event) => {
        const button = event.target.closest("button");
        for (const name of ["appearance", "accent"]) if (button?.dataset[name]) decide(name, button.dataset[name], button);
    });
});
