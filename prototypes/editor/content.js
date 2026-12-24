// The content area: a card for everything the game is made of, a way to pick a kind, and a search that narrows what's showing.
// Every card is made once. Picking and searching only choose which are there, so a card can travel from its old place to its new one.

const strip = document.getElementById("assets");
const picks = document.getElementById("kinds");
const finder = document.getElementById("finder");

// The kind being shown, or "all".
let showing = "all";

const titled = (text) => text[0].toUpperCase() + text.slice(1);

// All takes the first of each kind, then the second of each, and so on. One of everything is there before anybody scrolls.
const mixture = [];
for (let turn = 0; mixture.length < assets.length; turn++) for (const { kind } of sorts) mixture.push(...assets.filter((asset) => asset.kind === kind).slice(turn, turn + 1));

const cards = new Map();

function shelf() {
    const choices = [{ kind: "all", label: "All", count: assets.length }, ...sorts.map(({ kind, one, many }) => ({ kind, label: many ?? `${titled(one)}s`, count: assets.filter((asset) => asset.kind === kind).length }))];
    picks.innerHTML = `<i class="thumb"></i>${choices.map(({ kind, label, count }) => `<button role="radio" data-kind="${kind}" aria-checked="${kind === showing}" tabindex="${kind === showing ? 0 : -1}">${label}<span>${count}</span></button>`).join("")}`;

    strip.innerHTML = mixture.map((asset) => `<li class="card" role="option" aria-selected="false" aria-label="${asset.name}, ${sort(asset).one}" tabindex="-1">${still(asset)}<span class="name">${asset.name}</span></li>`).join("");
    mixture.forEach((asset, index) => cards.set(asset, strip.children[index]));
    ring();
    develop(strip);
}

// Rings the selected card. Tab stops once in the shelf: at the selected card if it is showing, or at the first one.
function ring() {
    for (const [asset, card] of cards) card.setAttribute("aria-selected", asset === taken);
    const there = [...cards].filter(([asset]) => fits(asset));
    const stop = there.find(([asset]) => asset === taken) ?? there[0];
    for (const [asset, card] of cards) card.tabIndex = asset === stop?.[0] ? 0 : -1;
}

function fits(asset) {
    const typed = finder.value.trim().toLowerCase();
    return (showing === "all" || asset.kind === showing) && `${asset.name} ${sort(asset).one}`.toLowerCase().includes(typed);
}

// How the cards change places, in milliseconds. Leaving is quick, and those that arrive start a moment after one another, before
// the leaving is over.
const passing = { leave: 140, travel: 260, apart: 16, ease: "cubic-bezier(0.2, 0.8, 0.2, 1)" };

// Shows the cards that fit what's been picked and typed. `toward` is an asset to bring into sight, or the strip goes back to its start.
function narrow(toward) {
    const frame = strip.getBoundingClientRect();
    const place = (card) => {
        const box = card.getBoundingClientRect();
        return box.width && box.right > frame.left && box.left < frame.right ? { left: box.left, clear: getComputedStyle(card).opacity } : null;
    };

    // A card caught halfway goes on from where it is.
    const before = new Map([...cards.values()].map((card) => [card, place(card)]));
    for (const movement of strip.getAnimations({ subtree: true })) if (movement.id === "passing") movement.cancel();
    for (const [asset, card] of cards) {
        card.classList.remove("leaving");
        card.hidden = !fits(asset);
    }
    heading = null;
    strip.scrollLeft = toward ? middle(cards.get(toward)) : 0;
    ring();
    say();
    develop(strip);
    if (calm.matches) return;

    const after = new Map([...cards.values()].map((card) => [card, place(card)]));
    let arrived = 0;
    for (const card of cards.values()) {
        const [from, to] = [before.get(card), after.get(card)];
        const move = (frames, options) => card.animate(frames, { id: "passing", easing: passing.ease, ...options });
        if (from && to) move([{ transform: `translateX(${from.left - to.left}px)`, opacity: from.clear }, { transform: "none", opacity: 1 }], { duration: passing.travel });
        else if (to) move([{ transform: "translateX(28px) scale(0.96)", opacity: 0 }, { transform: "none", opacity: 1 }], { duration: passing.travel, delay: 40 + passing.apart * arrived++, fill: "backwards" });
        else if (from) {
            // It fades where it was, though its place in the row may be gone or far off by now.
            const gone = card.hidden;
            if (gone) {
                card.hidden = false;
                card.classList.add("leaving");
            }
            const stay = `translateX(${from.left - card.getBoundingClientRect().left}px)`;
            const leaving = move([{ transform: stay, opacity: from.clear }, { transform: `${stay} scale(0.94)`, opacity: 0 }], { duration: passing.leave, fill: "forwards" });
            leaving.onfinish = () => {
                card.classList.remove("leaving");
                card.hidden = gone;
                leaving.cancel();
            };
        }
    }
}

// Says so when nothing fits.
function say() {
    const typed = finder.value.trim();
    const none = assets.some(fits) ? "" : `No ${showing === "all" ? "content" : `${sorts.find((sort) => sort.kind === showing).one}s`} called “${typed}”.`;
    document.getElementById("missing").textContent = none;
}

function choosing(kind) {
    if (kind === showing) return;
    showing = kind;
    for (const button of picks.querySelectorAll("button")) {
        button.setAttribute("aria-checked", button.dataset.kind === kind);
        button.tabIndex = button.dataset.kind === kind ? 0 : -1;
    }
    glide(picks);
    picks.querySelector('[aria-checked="true"]').scrollIntoView({ block: "nearest", inline: "nearest" });
    narrow();
}

// How far the strip has to be scrolled to put a card in the middle.
const middle = (card) => card.offsetLeft - (strip.clientWidth - card.offsetWidth) / 2;

// Scrolls a card into sight if any of it is cut off.
function bring(card) {
    const [left, right] = [card.offsetLeft - 16, card.offsetLeft + card.offsetWidth + 16];
    const to = left < strip.scrollLeft ? left : right > strip.scrollLeft + strip.clientWidth ? right - strip.clientWidth : null;
    if (to !== null) sweep(to);
}

// Where the strip is being scrolled to and how far it has got, or nothing while it is still. A browser's own smooth scrolling jumps
// when Windows has animations off, even for somebody who has asked this page to move.
let heading = null;
function sweep(to) {
    const still = !heading;
    heading = { at: heading?.at ?? strip.scrollLeft, to: Math.max(0, Math.min(strip.scrollWidth - strip.clientWidth, to)) };
    if (calm.matches) heading.at = heading.to;
    if (still) requestAnimationFrame((time) => drift(time, time));
}

function drift(time, before) {
    if (!heading) return;
    heading.at = heading.to + (heading.at - heading.to) * Math.exp((before - time) / 60);
    if (Math.abs(heading.at - heading.to) < 0.5) heading.at = heading.to;
    strip.scrollLeft = heading.at;
    if (heading.at === heading.to) heading = null;
    else requestAnimationFrame((next) => drift(next, time));
}

// Runs a sound's playhead across every picture of it that's showing. It takes as long as the sound does and makes no noise.
function hear(asset) {
    for (const playing of document.querySelectorAll(".still.playing")) playing.classList.remove("playing");
    if (asset.kind !== "sound" || calm.matches) return;
    for (const picture of [cards.get(asset).querySelector(".still"), panel.querySelector(".shown .still")]) {
        picture.offsetWidth;
        picture.classList.add("playing");
    }
}

// A sound that has played to its end goes back to rest.
document.addEventListener("animationend", (event) => event.animationName === "across" && event.target.parentElement.classList.remove("playing"));

function take(asset) {
    select(null, asset);
    bring(cards.get(asset));
    hear(asset);
}

// Leads from somewhere else in the editor to an asset's card, whatever the shelf was showing.
function reveal(asset) {
    tabs.show("content");
    if (!fits(asset)) {
        finder.value = "";
        if (showing !== asset.kind) choosing("all");
        narrow(asset);
    }
    take(asset);
    cards.get(asset).focus({ preventScroll: true });
}

const carded = (element) => mixture[[...strip.children].indexOf(element.closest(".card"))];

strip.addEventListener("click", (event) => {
    const asset = carded(event.target);
    if (asset) take(asset);
});

// The one timeline that can be played opens from its card.
strip.addEventListener("dblclick", (event) => carded(event.target)?.name === timeline.name && tabs.show("timeline"));

// The next of a row's buttons or cards for a key, or nothing if the key isn't one that moves.
function neighbour(row, from, key) {
    const at = row.indexOf(from);
    return row[{ ArrowLeft: Math.max(0, at - 1), ArrowRight: Math.min(row.length - 1, at + 1), Home: 0, End: row.length - 1 }[key]];
}

// Left and right move along the cards and select as they go, as up and down do in the scene list.
strip.addEventListener("keydown", (event) => {
    const card = event.target.closest(".card");
    if (!card) return;
    const next = ["Enter", " "].includes(event.key) ? card : neighbour([...cards].filter(([asset]) => fits(asset)).map(([, card]) => card), card, event.key);
    if (!next) return;
    event.preventDefault();
    next.focus({ preventScroll: true });
    take(carded(next));
});

picks.addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (button) choosing(button.dataset.kind);
});
picks.addEventListener("keydown", (event) => {
    const next = neighbour([...picks.querySelectorAll("button")], event.target, event.key);
    if (!next) return;
    event.preventDefault();
    next.focus();
    choosing(next.dataset.kind);
});

// A narrower window sets the kinds closer together, and the thumb goes with the one it is under.
matchMedia("(max-width: 1600px)").addEventListener("change", () => document.querySelectorAll(".shelf .segments").forEach((segments) => glide(segments, true)));

finder.addEventListener("input", () => narrow());
finder.addEventListener("keydown", (event) => {
    if (event.key !== "Escape") return;
    if (!finder.value) return finder.blur();
    finder.value = "";
    narrow();
});

// A wheel turns up and down and the strip runs across. A mouse's wheel comes in big steps, which are smoothed. A touchpad's are small
// already, and one that is moved sideways scrolls the strip by itself.
const notch = 50;
strip.addEventListener("wheel", (event) => {
    if (event.ctrlKey || Math.abs(event.deltaX) > Math.abs(event.deltaY)) return;
    event.preventDefault();
    if (Math.abs(event.deltaY) >= notch) return sweep((heading?.to ?? strip.scrollLeft) + event.deltaY);
    heading = null;
    strip.scrollLeft += event.deltaY;
}, { passive: false });
// Somebody who takes hold of the scrollbar has the strip to themselves.
strip.addEventListener("pointerdown", () => (heading = null));
