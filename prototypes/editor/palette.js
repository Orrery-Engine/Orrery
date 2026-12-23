// The command box. It grows out of the pill at the top on a spring of the same kind as the frame's, and goes back into it. What it
// can find is in offers.js. This file asks the questions one after another, moves the highlight and runs what is chosen.

const palette = {
    box: document.getElementById("palette"),
    pill: document.getElementById("command"),
    // 0 in the pill and 1 open. `tall` is the height it's going to when open, in pixels, which follows what's in it.
    open: { at: 0, speed: 0, pull: 20 },
    tall: { at: 0, speed: 0, pull: 20 },
    wanted: false,
    moving: false,
    // The questions asked so far, the present one last, and the offers showing with the one that Enter takes.
    steps: [everything],
    offers: [],
    at: 0,
    refusal: null,
    // What had the focus before, which gets it back.
    from: null,
};
palette.sheet = palette.box.querySelector(".sheet");
palette.ask = palette.box.querySelector(".ask");
palette.input = palette.box.querySelector("input");
palette.answers = palette.box.querySelector(".answers");
palette.list = palette.box.querySelector("ul");

// The height of the line that's typed in, and the size its words have in the pill beside the size they have here.
const line = 56;
const smaller = 13 / 17;

function summon() {
    if (held || wanted.playing) return;
    if (palette.wanted) return dismiss(true);
    preview.finish();
    document.querySelector(":popover-open")?.hidePopover();
    palette.from = document.activeElement;
    palette.wanted = true;
    palette.box.showPopover();
    palette.steps = [everything];
    palette.input.value = "";
    consider();
    // It opens at the height it needs, and only changes height once it's there.
    if (palette.open.at < 0.05) Object.assign(palette.tall, { at: tallness(), speed: 0 });
    palette.input.focus();
    unfold();
}

// Sends the box back into the pill. It lets go of the page at once, and what was run goes on while the box is still leaving.
function dismiss(back) {
    if (!palette.wanted) return;
    palette.wanted = false;
    palette.input.blur();
    palette.box.hidePopover();
    if (back && palette.from?.isConnected && palette.from !== palette.pill) palette.from.focus({ preventScroll: true });
    // Somebody who pressed the pill by keyboard goes on from it.
    if (back && palette.from === palette.pill && keyed) palette.pill.focus();
    unfold();
}

const tallness = () => line + palette.answers.offsetHeight;

function unfold() {
    if (palette.moving) return;
    palette.moving = true;
    const frame = (time, before) => {
        const seconds = Math.min(0.05, (time - before) / 1000);
        // Both springs are always moved, whether or not the first has arrived.
        const arrived = [pulled(palette.open, Number(palette.wanted), seconds), pulled(palette.tall, tallness(), seconds)];
        spread();
        palette.moving = arrived.includes(false);
        if (palette.moving) requestAnimationFrame((next) => frame(next, time));
    };
    requestAnimationFrame((time) => frame(time, time));
    spread();
}

// Places the box between the pill and where it opens to. The pill may itself be moving, as when the panels are put away.
function spread() {
    const { at } = palette.open;
    const { sheet, ask, answers, box, pill } = palette;
    const from = pill.getBoundingClientRect();
    const wide = answers.offsetWidth;
    const between = (one, other) => blend(one, other, at);
    const top = between(from.top, Math.max(64, innerHeight * 0.115));
    const height = between(from.height, line);
    sheet.style.width = `${between(from.width, wide)}px`;
    sheet.style.height = `${between(from.height, palette.tall.at)}px`;
    sheet.style.transform = `translate(${between(from.left, from.left + (from.width - wide) / 2)}px, ${top}px)`;
    sheet.style.borderRadius = `${between(from.height / 2, 18)}px`;
    // It takes over from the pill at once, while the two still lie on each other.
    sheet.style.opacity = limit(at * 20);
    pill.style.opacity = at ? 1 - limit(at * 20) : "";
    ask.style.height = `${height}px`;
    ask.style.setProperty("--grown", between(smaller, 1));
    ask.style.setProperty("--inset", `${between(12, 20)}px`);
    answers.style.top = `${height}px`;
    answers.style.opacity = smooth(0.3, 0.95, at);
    box.style.setProperty("--open", at);
}

const typedNow = () => palette.input.value.trim();

// Works out what fits what's been typed, and shows it with the first of it lit.
function consider() {
    const step = palette.steps.at(-1);
    palette.refusal = null;
    palette.offers = step.list(typedNow());
    palette.at = 0;
    palette.input.placeholder = step.hint;
    palette.box.querySelector(".chips").innerHTML = palette.steps.slice(1).map((step) => `<span class="chip">${step.chip}</span>`).join("");
    palette.box.querySelector(".aside").innerHTML = step.aside || "<kbd>Esc</kbd>";
    lay();
    palette.answers.scrollTop = 0;
}

// The letters that matched stand out from the rest of the name.
function marked(text, places) {
    if (!places) return safe(text);
    const lit = new Set(places);
    return `<span class="rest">${[...text].map((letter, index) => (lit.has(index) ? `<mark>${safe(letter)}</mark>` : safe(letter))).join("").replaceAll("</mark><mark>", "")}</span>`;
}

function lay() {
    const { list, offers, refusal } = palette;
    let group;
    list.innerHTML = (refusal ? `<li class="refusal" role="alert"><code>${refusal.code}</code><span>${safe(refusal.why)}</span></li>` : "") + (offers.map((offer, index) => {
        const heading = offer.group && offer.group !== group ? `<li class="group" role="presentation">${offer.group}</li>` : "";
        group = offer.group;
        const name = offer.html || marked(offer.name, offer.places);
        return `${heading}<li class="offer" id="offer${index}" role="option" aria-selected="${index === palette.at}">
            <span class="face">${offer.picture ?? ""}</span><span class="name">${offer.code && !offer.html ? mono(name) : name}</span>
            <span class="about">${offer.about ? marked(offer.about, offer.aboutPlaces) : ""}</span>
            <span class="worth">${offer.side || offer.kind || ""}</span>${(offer.keys ?? []).map((key) => `<kbd>${key}</kbd>`).join("")}<kbd class="enter">↵</kbd>
        </li>`;
    }).join("") || (refusal ? "" : `<li class="none">${typedNow() ? `Nothing here fits “${safe(typedNow())}”.` : "Type a name, then press Enter."}</li>`));
    develop(list);
    light(palette.at, true);
    unfold();
}

// Lights an offer. The light slides to it, unless the list under it has only now been drawn.
function light(at, still) {
    const { list, answers, input } = palette;
    list.querySelector('[aria-selected="true"]')?.setAttribute("aria-selected", false);
    palette.at = at;
    const row = document.getElementById(`offer${at}`);
    const lit = answers.querySelector(".lit");
    lit.hidden = !row;
    input.setAttribute("aria-activedescendant", row?.id ?? "");
    if (!row) return;
    row.setAttribute("aria-selected", true);
    if (still) lit.style.transition = "none";
    lit.style.transform = `translateY(${row.offsetTop}px)`;
    lit.style.height = `${row.offsetHeight}px`;
    if (still) {
        lit.offsetHeight;
        lit.style.transition = "";
    }
    // Keeps a little of the next line in sight, so the list doesn't look as if it ended there.
    const [above, under] = [at ? row.offsetTop - 28 : 0, row.offsetTop + row.offsetHeight + 28];
    if (above < answers.scrollTop) answers.scrollTop = above;
    else if (under > answers.scrollTop + answers.clientHeight) answers.scrollTop = under - answers.clientHeight;
}

// Goes on to the next question, or back to the one before, with the list coming in from that side.
function ask(step) {
    if (step) palette.steps.push(step);
    else palette.steps.pop();
    palette.input.value = "";
    consider();
    if (calm.matches) return;
    const how = { duration: 220, easing: "cubic-bezier(0.2, 0.8, 0.2, 1)" };
    palette.list.animate([{ opacity: 0, transform: `translateX(${step ? 24 : -24}px)` }, {}], how);
    if (step) palette.box.querySelector(".chip:last-child").animate([{ opacity: 0, transform: "translateX(12px) scale(0.9)" }, {}], how);
}

function settleOn(offer) {
    if (!offer) return;
    if (offer.next) return ask(offer.next());

    const refusal = offer.check?.();
    if (refusal) {
        messages.push({ time: present(), from: "hub", level: "error", text: `${refusal.code}: ${refusal.asked} ${refusal.why}`, on: refusal.on, path: refusal.path });
        palette.refusal = refusal;
        palette.offers = refusal.instead ? [{ ...refusal.instead, about: "instead" }] : [];
        palette.at = 0;
        lay();
        if (!calm.matches) palette.ask.animate([{}, { transform: "translateX(-6px)" }, { transform: "translateX(4px)" }, { transform: "translateX(-2px)" }, {}], 260);
        return;
    }
    remember(offer);
    // The box has to let go first, as nothing lands and nothing can be undone while it's open.
    dismiss(!offer.focuses && !palette.from?.matches("input"));
    offer.run();
}

palette.input.addEventListener("input", consider);
palette.input.addEventListener("keydown", (event) => {
    const last = palette.offers.length - 1;
    const moves = { ArrowDown: () => (palette.at === last ? 0 : palette.at + 1), ArrowUp: () => (palette.at ? palette.at - 1 : last), PageDown: () => Math.min(last, palette.at + 8), PageUp: () => Math.max(0, palette.at - 8) };
    const offer = palette.offers[palette.at];

    if (moves[event.key]) {
        if (last >= 0) light(moves[event.key]());
    } else if (event.key === "Enter") settleOn(offer);
    // Tab goes on to the next question when there is one. There is nowhere else in the box for it to go.
    else if (event.key === "Tab") offer?.next && !event.shiftKey && ask(offer.next());
    else if (event.key === "Escape") palette.steps.length > 1 ? ask() : dismiss(true);
    else if (event.key === "Backspace" && !palette.input.value && palette.steps.length > 1) ask();
    else return;
    event.preventDefault();
});

palette.box.addEventListener("pointerdown", (event) => {
    if (event.target === palette.input) return;
    // A press anywhere else in the box leaves the typing where it is.
    event.preventDefault();
    if (event.target === palette.box) dismiss(true);
});
const rowAt = (event) => Number(event.target.closest(".offer")?.id.replace("offer", "") ?? -1);
palette.list.addEventListener("click", (event) => rowAt(event) >= 0 && settleOn(palette.offers[rowAt(event)]));
// A row that arrives under a pointer at rest isn't pointed at, though the browser sends a move for it all the same.
palette.list.addEventListener("pointermove", (event) => {
    if (!event.movementX && !event.movementY) return;
    if (rowAt(event) >= 0 && rowAt(event) !== palette.at) light(rowAt(event));
});

palette.pill.addEventListener("click", summon);

// The browser has uses of its own for Ctrl+K, so it's taken before anything else sees it, whatever the page is doing.
document.addEventListener("keydown", (event) => {
    if (event.key.toLowerCase() !== "k" || !(event.ctrlKey || event.metaKey) || event.altKey || event.shiftKey) return;
    event.preventDefault();
    event.stopPropagation();
    if (!event.repeat) summon();
}, true);
