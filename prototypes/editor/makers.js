// The makers: who is here and what each is working on, every change as it lands, and the changes still to come.

// How many changes the feed has shown, so a new one can arrive with a movement.
let told = changes.length;

function roster() {
    const others = makers.filter((maker) => maker.name !== "You");
    document.getElementById("presence").innerHTML = `<span class="dots">${others.map((maker) => dot(maker.name)).join("")}</span>${others.length} makers`;
    document.getElementById("me").innerHTML = `${dot("You")}You<span>${(chosen ?? taken)?.name ?? you.job}</span>`;
    // Each maker is shown by a picture of what they have in hand. A click selects it.
    const list = document.getElementById("roster");
    const focused = [...list.children].findIndex((item) => item.contains(document.activeElement));
    list.innerHTML = others.map((maker) => {
        const object = objects.find((object) => object.name === maker.on);
        return `<li><button class="hand ${tone(maker.name)} ${lit.has(maker.name) ? "lit" : ""}" data-id="${object.id}" title="Select ${object.name}">
            ${portrait(object, 1.5)}<span class="on">${object.name}</span>
            <span class="name">${dot(maker.name)}${maker.name}</span><span class="job">${maker.job}</span>
        </button></li>`;
    }).join("");
    if (focused >= 0) list.children[focused].firstElementChild.focus();
}

document.getElementById("roster").addEventListener("click", (event) => {
    const hand = event.target.closest(".hand");
    if (hand) select(picked(hand));
});

// Brings the makers forward from the pill at the top: opens their side if it's away, then lights the panel for a moment.
let calling;
document.getElementById("presence").addEventListener("click", () => {
    const side = document.querySelector(".makers");
    if (!wanted.right) turn("right");
    document.getElementById("feed").scrollTop = 0;
    side.classList.add("called");
    clearTimeout(calling);
    calling = setTimeout(() => side.classList.remove("called"), 1400);
});

function entry(change, index) {
    const who = `<b>${change.maker}</b>`;
    const on = `<b>${change.on}</b>`;
    const sentences = {
        "object.set": `${who} set ${on} <code>${change.path}</code>`,
        "object.add": `${who} added <code>${change.path}</code> to ${on}`,
        "object.remove": `${who} took <code>${change.path}</code> off ${on}`,
        "timeline.move": `${who} moved a key of <code>${change.path}</code> in ${on}`,
        "object.create": `${who} created ${on}`,
        "object.delete": `${who} deleted ${on}`,
        "undo": `${who} undid <b>${change.of && called(change.of)}</b>`,
        "redo": `${who} redid <b>${change.of && called(change.of)}</b>`,
    };
    // Hiding and locking are said in a word, so there's no value to show.
    const kept = { "editor.hidden": ["showed", "hid"], "editor.locked": ["unlocked", "locked"] }[change.path];
    if (kept) sentences["object.set"] = `${who} ${kept[Number(change.now)]} ${on}`;

    // When one maker's value replaces another's within a minute, the hub tells the maker who lost.
    const before = changes.findLast((other) => other.on === change.on && other.path === change.path && other.time < change.time);
    const replaced = "was" in change && before && before.maker !== change.maker && change.time - before.time < 60;

    // A key is moved in time, whatever its value is measured in.
    const unit = (change.of ?? change).command === "timeline.move" ? " s" : "";

    return `<li>
        ${dot(change.maker)}<span class="what">${sentences[change.command]}</span><time>${index ? clock(change.time).slice(0, 5) : clock(change.time)}</time>
        ${"was" in change && !kept ? `<span class="change"><span class="was">${shown(change.path, change.was)}${unit}</span>${icon("arrow-right", 12)}<span class="now">${shown(change.path, change.now)}${unit}</span></span>` : ""}
        ${replaced ? `<span class="aside">Replaced ${before.maker === "You" ? "your" : before.maker + "'s"} ${shown(change.path, before.now)}, and ${before.maker === "You" ? "you were" : before.maker + " was"} told.</span>` : ""}
    </li>`;
}

function feed() {
    const list = document.getElementById("feed");
    // Somebody reading further down keeps their place when a line arrives at the top.
    const reading = list.scrollTop && list.scrollHeight - list.scrollTop;
    list.innerHTML = changes.toReversed().map(entry).join("");
    if (reading) list.scrollTop = list.scrollHeight - reading;
    if (changes.length > told && !reading) {
        // The new line fades in while the rest moves down by its height to make room.
        list.style.setProperty("--drop", `${list.firstElementChild.offsetHeight}px`);
        list.classList.remove("landing");
        list.offsetHeight;
        list.classList.add("landing");
    }
    told = changes.length;
}

// A slider keeps the focus after it's let go, so focus alone doesn't mean somebody is busy. Typing does.
const busy = () => held || preview.before || document.querySelector(":popover-open") || (panel.contains(document.activeElement) && document.activeElement.matches("input"));

// A maker's change to a number counts through the values between, so the inspector, the marks and the light all go there together.
const crossing = 1300;
let arriving;

function travel(object, path, from, to, lasting) {
    const list = Array.isArray(to);
    const start = performance.now();
    // Whole numbers are counted in whole numbers.
    const finest = [from, to].flat().every(Number.isInteger) ? 1 : 100;
    const between = (one, other, share) => Math.round((one + (other - one) * share) * finest) / finest;
    const set = (share) => {
        object.values[path] = share === 1 ? to : list ? to.map((part, axis) => between(from[axis], part, share)) : between(from, to, share);
        if (object.kind === "light") relight(object);
        if (object === chosen) {
            sync(object, path);
            panel.querySelector(`[data-path="${path}"]`)?.classList.toggle("travelling", share < 1);
        }
        marks();
    };
    const count = (now) => {
        const part = Math.min(1, Math.max(0, (now - start) / lasting));
        set(part * part * (3 - 2 * part));
        if (part < 1) arriving.next = requestAnimationFrame(count);
        else arriving = null;
    };
    set(0);
    arriving = {
        next: requestAnimationFrame(count),
        // A person who takes hold of a value in the inspector gets the one the maker sent, at once.
        finish() {
            cancelAnimationFrame(arriving.next);
            arriving = null;
            set(1);
        },
    };
}

// Takes a value that has just been set through what lies between, when there is anything between and the page moves at all.
function passage(object, path, from, to, lasting = crossing) {
    if ([to].flat().every((part) => typeof part === "number") && !calm.matches) return travel(object, path, from, to, lasting);
    if (object === chosen) sync(object, path);
    marks();
}

for (const kind of ["pointerdown", "keydown"]) panel.addEventListener(kind, (event) => {
    arriving?.finish();
    // Taking hold of a value ends a preview, so what's changed is what it was and not what the timeline made of it.
    const plays = event.key === " " && !event.target.matches("button, input");
    if (event.target.closest(".value") && event.key !== "Tab" && !plays) preview.finish();
}, true);

// One of the changes scene.js holds in `coming` arrives every few seconds. It waits while a person is in the middle of one of their own.
function land() {
    if (!coming.length) return;
    if (busy()) return setTimeout(land, 1000);
    // One still counting gets to its end first, or this one would take a value halfway there for the one it replaces.
    arriving?.finish();

    const next = coming.shift();
    const object = objects.find((object) => object.name === next.on);
    const was = object.values[next.path];
    makers.find((maker) => maker.name === next.maker).on = next.on;
    object.values[next.path] = next.now;
    flash(next.maker);
    record(next.maker, object, next.path, was);
    passage(object, next.path, was, next.now);
    setTimeout(land, 7000);
}
