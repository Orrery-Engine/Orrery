// The smallest frame everything still fits in. A window below this gets the frame scaled down.
const smallest = { width: 1280, height: 650 };
// The activity lanes cover this many seconds.
const span = 600;
const secondsBetweenChanges = 9;

const state = {
    layout: 1,
    look: 1,
    selected: "Lamp",
    tool: "move",
    view: "game",
    tab: "content",
    open: [],
    maker: "",
    focus: false,
    touch: null,
    adding: false,
    playhead: 3.2,
    command: 0,
};

const find = (selector) => document.querySelector(selector);
const all = (selector) => [...document.querySelectorAll(selector)];
const frame = find("#frame");
const editor = find(".editor");
const palette = find(".palette");
const search = find("#search");

const object = (name) => objects.find((each) => each.name === name);
const escape = (text) => String(text).replace(/[&<>"]/g, (mark) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[mark]);
const same = (one, other) => JSON.stringify(one) === JSON.stringify(other);
const now = () => at(14, 32, 20) + Math.floor(performance.now() / 1000);

function clock(time) {
    return [time / 3600, (time / 60) % 60, time % 60].map((part) => String(Math.floor(part)).padStart(2, "0")).join(":");
}

function show(value) {
    if (value === undefined) return "";
    if (Array.isArray(value)) return value.map((part) => Number(part.toFixed(2))).join(" ");
    if (typeof value === "boolean") return value ? "on" : "off";
    return value === "" ? "empty" : String(value);
}

// Changes

function sentence(change) {
    const words = { "object.create": ["created", ""], "object.add": ["added", "to"], "object.set": ["set", ""] };
    const [verb, join] = words[change.command];
    const path = change.path ? `<span class="path">${change.path}</span>` : "";
    const name = `<span class="object">${change.on}</span>`;
    return `<b>${change.maker}</b> ${verb} ${join ? `${path} ${join} ${name}` : `${name} ${path}`}`;
}

// The change this one replaced, when another maker had made it.
function replaced(change) {
    if (change.command !== "object.set") return;
    const before = changes.slice(0, changes.indexOf(change)).findLast((each) => each.on === change.on && each.path === change.path && !each.undone);
    if (before?.maker !== change.maker && same(before?.now, change.was)) return before;
}

// Undo takes back a maker's own latest change, and leaves a value somebody has changed since.
function undoable(maker) {
    return changes.findLast((change) => {
        if (change.maker !== maker || change.undone) return false;
        return change.command !== "object.set" || same(object(change.on).values[change.path], change.now);
    });
}

function undoName(change) {
    if (!change) return "Nothing to undo";
    if (change.command === "object.create") return `Undo Create ${change.on}`;
    if (change.command === "object.add") return `Undo Add ${change.path} to ${change.on}`;
    return `Undo Set ${change.on} ${change.path}`;
}

function undo(maker) {
    const change = undoable(maker);
    if (!change) return;
    if (change.command === "object.set") object(change.on).values[change.path] = change.was;
    if (change.command === "object.add") {
        const values = object(change.on).values;
        for (const path of Object.keys(values)) if (path.startsWith(change.path + ".")) delete values[path];
    }
    change.undone = true;
    render();
}

function set(maker, on, path, value) {
    const values = object(on).values;
    if (same(values[path], value)) return;
    changes.push({ time: now(), maker, command: "object.set", on, path, was: values[path], now: value });
    values[path] = value;

    const loser = replaced(changes.at(-1));
    if (loser) messages.push({ time: now(), from: "hub", text: `Told ${loser.maker} that ${maker === "You" ? "you" : maker} set ${on} ${path} to ${show(value)}, replacing ${show(loser.now)}.` });
}

function entry(change) {
    const loser = replaced(change);
    const winner = changes.find((each) => !each.undone && replaced(each) === change);
    const note = change.undone ? "Undone" : loser ? `${loser.maker}'s ${escape(show(loser.now))} was replaced, and ${loser.maker} was told` : "";
    const kind = [change.on === state.selected && "current", change.undone && "undone", winner && "beaten"].filter(Boolean).join(" ");
    const values = change.command === "object.set" ? `<span class="now"><i>now</i> ${escape(show(change.now))}</span><span class="was"><i>was</i> ${escape(show(change.was))}</span>` : "";
    return `<button class="entry ${kind}" data-select="${change.on}"><time>${clock(change.time)}</time><span class="what">${sentence(change)}</span>${values}${note && `<span class="note">${note}</span>`}</button>`;
}

function renderActivity() {
    const shown = changes.filter((change) => !state.maker || change.maker === state.maker).reverse();
    find(".activity .body").innerHTML = shown.map(entry).join("");
    find(".filter").innerHTML = ["", ...makers.map((maker) => maker.name)].map((name) => `<button data-maker="${name}" aria-pressed="${name === state.maker}">${name || "All"}</button>`).join("");

    const end = Math.max(now(), changes.at(-1).time);
    const place = (time) => ((time - end + span) / span) * 100;
    const lanes = makers.map((maker) => {
        const ticks = changes
            .filter((change) => change.maker === maker.name && place(change.time) >= 0)
            .map((change) => `<button class="tick ${change.on === state.selected ? "current" : ""}" style="left:${place(change.time)}%" data-select="${change.on}" title="${clock(change.time)} ${change.on} ${change.path ?? ""}" aria-label="${change.on} at ${clock(change.time)}"></button>`);
        const change = undoable(maker.name);
        return `<div class="maker"><button class="name" data-maker="${maker.name}" aria-pressed="${maker.name === state.maker}">${maker.name}</button><span class="job">${maker.job}</span><div class="lane">${ticks.join("")}</div><button class="undo" data-undo="${maker.name}" ${change ? "" : "disabled"}>${undoName(change)}</button></div>`;
    });
    const minutes = [];
    for (let time = Math.ceil((end - span) / 120) * 120; time < end - 20; time += 120) minutes.push(`<span style="left:${place(time)}%">${clock(time).slice(0, 5)}</span>`);
    find(".roster").innerHTML = lanes.join("") + `<div class="maker scale"><div class="lane">${minutes.join("")}</div></div>`;

    const latest = changes.findLast((change) => !change.undone);
    find(".latest").innerHTML = `${sentence(latest)} ${latest.command === "object.set" ? `to ${escape(show(latest.now))}` : ""} <time>${clock(latest.time)}</time>`;
    find("#undo").textContent = undoName(undoable("You"));
    find("#undo").disabled = !undoable("You");
}

// The tree and the inspector

function renderTree() {
    const recent = (name) => changes.findLast((change) => change.on === name && change.maker !== "You" && now() - change.time < 60);
    const rows = objects.map((each) => {
        const change = recent(each.name);
        const side = change ? `<span class="recent">${change.maker}</span>` : `<span class="kind">${each.kind}</span>`;
        return `<button class="row" data-select="${each.name}" aria-current="${each.name === state.selected}" style="--depth:${each.depth}"><span>${each.name}</span>${side}</button>`;
    });
    const body = find(".tree .body");
    const held = body.contains(document.activeElement);
    body.innerHTML = rows.join("");
    if (held) body.querySelector('[aria-current="true"]').focus({ preventScroll: true });
    find(".count").textContent = `${objects.length} objects`;
}

function field(name, about, value, path) {
    const input = (text, more = "") => `<input value="${escape(text)}" data-path="${path}" aria-label="${name}" autocomplete="off" spellcheck="false" ${more}>`;
    const last = changes.findLast((change) => change.on === state.selected && change.path === path && !change.undone);
    const credit = last ? `<span class="credit">${last.maker} at ${clock(last.time)}, was ${escape(show(last.was))}</span>` : "";

    let control;
    if (about.type === "vector" || about.type === "colour") {
        const names = about.type === "colour" ? "rgb" : "xyz";
        const parts = value.map((part, index) => `<label><i>${names[index]}</i>${input(part.toFixed(2), `data-part="${index}"`)}</label>`).join("");
        const swatch = about.type === "colour" ? `<span class="swatch" style="background:rgb(${value.map((part) => Math.round(Math.max(0, Math.min(1, part)) * 255))})"></span>` : "";
        control = `<div class="parts">${parts}${swatch}</div>`;
    } else if (about.type === "choice") {
        control = `<div class="options">${about.from.map((option) => `<button data-path="${path}" data-value="${option}" aria-pressed="${option === value}">${option}</button>`).join("")}</div>`;
    } else if (about.type === "switch") {
        control = `<div class="options">${["on", "off"].map((option) => `<button data-path="${path}" data-value="${option}" aria-pressed="${option === show(value)}">${option}</button>`).join("")}</div>`;
    } else if (about.type === "number") {
        control = `<div class="amount" style="--full:${((value - about.least) / (about.most - about.least)) * 100}%">${input(value)}<i>${about.unit}</i></div>`;
    } else {
        control = `<div class="words">${input(value, 'placeholder="empty"')}</div>`;
    }
    return `<div class="field ${about.type}"><span class="label">${name}</span>${control}${credit}</div>`;
}

function renderInspector() {
    const thing = object(state.selected);
    const has = (component) => Object.keys(thing.values).some((path) => path.startsWith(component + "."));
    const sections = Object.entries(components).filter(([component]) => has(component)).map(([component, fields]) => {
        const rows = Object.entries(fields).map(([name, about]) => field(name, about, thing.values[`${component}.${name}`], `${component}.${name}`));
        return `<section class="component ${component}"><h3>${component}</h3>${rows.join("")}</section>`;
    });
    const free = Object.keys(components).filter((component) => !has(component));
    const add = state.adding
        ? `<div class="add"><input id="filter" placeholder="Find a component" aria-label="Find a component" autocomplete="off" spellcheck="false"><div>${free.map((component) => `<button data-add="${component}">${component}</button>`).join("")}</div></div>`
        : `<div class="add"><button id="add">Add component</button></div>`;
    find(".inspector .body").innerHTML = `<div class="title"><h1>${thing.name}</h1><span>${thing.id}</span></div>${sections.join("")}${add}`;
}

// The strip under the viewport

function renderStrip() {
    const body = find(".strip .body");
    body.dataset.shows = state.tab;
    if (state.tab === "content") {
        body.innerHTML = assets.map((asset) => {
            const [left, top, wide, high] = asset.crop;
            return `<button class="asset"><svg viewBox="${left} ${top} ${wide} ${high}"><image href="${picture.file}" width="${picture.width}" height="${picture.height}"/></svg><span class="name">${asset.name}</span><span class="kind">${asset.kind}</span><span class="used">used ${asset.used === 1 ? "once" : `${asset.used} times`}</span></button>`;
        }).join("");
    }
    if (state.tab === "timeline") {
        const place = (time) => `${(time / timeline.length) * 100}%`;
        const seconds = Array.from({ length: timeline.length }, (_, second) => `<span style="left:${place(second)}">${second} s</span>`);
        const marks = timeline.marks.map((mark) => `<span class="mark" style="left:${place(mark.time)}">${mark.name}</span>`);
        const tracks = timeline.tracks.map((track) => {
            const keys = track.keys.map((time) => `<i style="left:${place(time)}"></i>`).join("");
            const bar = `<b style="left:${place(track.keys[0])};right:${100 - (track.keys.at(-1) / timeline.length) * 100}%"></b>`;
            return `<button class="track ${track.on === state.selected ? "current" : ""}" data-select="${track.on}"><span>${track.on} <span class="path">${track.path}</span></span><div class="keys">${bar}${keys}</div></button>`;
        });
        body.innerHTML = `<div class="track ruler"><span>${timeline.name}</span><div class="keys">${seconds.join("")}</div></div><div class="track marks"><span>marks</span><div class="keys">${marks.join("")}</div></div>${tracks.join("")}<div class="track playhead"><span></span><div class="keys"><em style="left:${place(state.playhead)}"></em></div></div>`;
    }
    if (state.tab === "console") {
        body.innerHTML = messages.map((message) => `<p class="${message.level ?? ""}"><time>${clock(message.time)}</time><span>${message.from}</span><span>${message.level ? `<b>${message.level}</b> ` : ""}${escape(message.text)}</span></p>`).join("");
        body.scrollTop = body.scrollHeight;
    }
}

function render() {
    editor.dataset.layout = state.layout;
    editor.dataset.view = state.view;
    editor.dataset.open = state.open.join(" ");
    document.documentElement.dataset.look = state.look;

    for (const button of all("#chooser [data-layout]")) button.setAttribute("aria-pressed", Number(button.dataset.layout) === state.layout);
    for (const button of all("#chooser [data-look]")) button.setAttribute("aria-pressed", Number(button.dataset.look) === state.look);
    for (const button of all("[data-tool]")) button.setAttribute("aria-pressed", button.dataset.tool === state.tool);
    for (const button of all(".tabs [data-view]")) button.setAttribute("aria-selected", button.dataset.view === state.view);
    for (const button of all("[data-tab]")) button.setAttribute("aria-selected", button.dataset.tab === state.tab);
    for (const button of all("[data-open]").filter((each) => each !== editor)) button.setAttribute("aria-pressed", shown(button.dataset.open));
    find("#focus").setAttribute("aria-pressed", state.focus);
    find(".camera").textContent = { game: "Through the player's camera", scene: "From above", both: "Player's camera, and from above" }[state.view];
    find("#choice").value = `layout ${state.layout}, look ${state.look}`;

    renderTree();
    const held = document.activeElement;
    if (!held.matches(".inspector input")) renderInspector();
    else if (held.dataset.path && held.value === held.defaultValue) {
        // Nothing typed yet, so the field can be redrawn and handed back. One with typing in it is left alone.
        const { path, part } = held.dataset;
        renderInspector();
        find(`.inspector input[data-path="${path}"]${part ? `[data-part="${part}"]` : ""}`)?.select();
    }
    renderActivity();
    renderStrip();
    renderGame();
    renderPlan();
}

// Redrawing between a press and its release would lose the click, so a change nobody clicked for waits its turn.
let pressed = false;
let waiting = false;

function renderSoon() {
    waiting = true;
    setTimeout(() => {
        if (!waiting || pressed) return;
        waiting = false;
        render();
    });
}

// What a person can do

const lower = ["content", "timeline", "console"];
const shown = (panel) => (lower.includes(panel) ? state.open.includes("strip") && state.tab === panel : state.open.includes(panel));

function select(name) {
    state.selected = name;
    state.adding = false;
    // Leaving the inspector first, so it's redrawn for the new object.
    if (find(".inspector").contains(document.activeElement)) document.activeElement.blur();
    render();
    find('.row[aria-current="true"]').scrollIntoView({ block: "nearest" });
}

// In layout 2 this opens a panel or puts it away. In the others the panel is already there and takes the keyboard.
function reveal(panel) {
    const inside = lower.includes(panel) ? "strip" : panel;
    const was = shown(panel);
    if (inside === "strip") state.tab = panel;
    // The inspector and the activity share the right side.
    const others = state.open.filter((each) => each !== inside && !(["inspector", "activity"].includes(inside) && ["inspector", "activity"].includes(each)));
    state.open = was ? others : [...others, inside];
    render();
    if (state.layout !== 2 || !was) find(`.${inside === "scene" ? "tree" : inside}`).focus();
}

function openPalette() {
    palette.hidden = false;
    search.value = "";
    state.command = 0;
    renderPalette();
    search.focus();
}

const matching = () => commands.filter((command) => `${command.name} ${command.about}`.toLowerCase().includes(search.value.trim().toLowerCase()));

function renderPalette() {
    const found = matching();
    find(".found").innerHTML = found.length
        ? found.map((command, index) => `<button data-run="${command.name}" aria-current="${index === state.command}" tabindex="-1"><b>${command.name}</b><span>${command.about}</span></button>`).join("")
        : `<p>No command has that name. Try object or scene.</p>`;
    find('.found [aria-current="true"]')?.scrollIntoView({ block: "nearest" });
}

function run(name) {
    palette.hidden = true;
    if (name === "undo") return undo("You");
    messages.push({ time: now(), from: "editor", text: `${name} was picked. The prototype only lists it.` });
    if (shown("console") || state.layout === 2) {
        state.open = [...state.open.filter((each) => each !== "strip"), "strip"];
    }
    state.tab = "console";
    render();
}

function choose(part) {
    Object.assign(state, part);
    history.replaceState(null, "", `#layout=${state.layout}&look=${state.look}`);
    render();
}

function readAddress() {
    const address = new URLSearchParams(location.hash.slice(1));
    const pick = (name) => (["1", "2", "3"].includes(address.get(name)) ? Number(address.get(name)) : state[name]);
    choose({ layout: pick("layout"), look: pick("look") });
}

document.addEventListener("click", (event) => {
    const button = event.target.closest("button, [data-select]");
    if (!event.target.closest(".palette, #commands")) palette.hidden = true;
    if (!button) return;
    const { layout, look, select: name, tool, view, tab, open, maker, undo: whose, path, value, add, run: command } = button.dataset;

    if (button.closest("#chooser")) {
        if (layout) choose({ layout: Number(layout) });
        if (look) choose({ look: Number(look) });
        if (button.id === "copy") {
            find("#choice").select();
            document.execCommand("copy");
            find("#choice").blur();
            button.textContent = "Copied";
            setTimeout(() => (button.textContent = "Copy"), 1500);
        }
    } else if (name) select(name);
    else if (command) run(command);
    else if (open) reveal(open);
    else if (whose) undo(whose);
    else if (path) {
        set("You", state.selected, path, value === "on" ? true : value === "off" ? false : value);
        render();
    } else if (add) {
        const values = object(state.selected).values;
        for (const [field, about] of Object.entries(components[add])) values[`${add}.${field}`] = about.start;
        changes.push({ time: now(), maker: "You", command: "object.add", on: state.selected, path: add });
        state.adding = false;
        render();
    } else if (tool || view || tab || maker !== undefined) {
        if (tool) state.tool = tool;
        if (view) state.view = view;
        if (tab) state.tab = tab;
        if (maker !== undefined) state.maker = maker === state.maker ? "" : maker;
        render();
    } else if (button.id === "commands") openPalette();
    else if (button.id === "undo") undo("You");
    else if (button.id === "focus") {
        state.focus = !state.focus;
        render();
    } else if (button.id === "add") {
        state.adding = true;
        renderInspector();
        find("#filter").focus();
    } else if (button.id === "snap" || button.id === "play") {
        const on = button.getAttribute("aria-pressed") !== "true";
        button.setAttribute("aria-pressed", on);
        if (button.id === "play") button.textContent = on ? "Stop" : "Play";
    }
});

document.addEventListener("change", (event) => {
    const { path, part } = event.target.dataset;
    if (!path) return;
    const [component, name] = path.split(".");
    const about = components[component][name];
    const was = object(state.selected).values[path];

    let value = event.target.value;
    if (about.type !== "text") {
        const number = Number(value);
        const allowed = value.trim() !== "" && Number.isFinite(number) && number >= (about.least ?? -Infinity);
        if (!allowed) {
            event.target.value = part ? was[part].toFixed(2) : was;
            return;
        }
        value = part ? was.with(Number(part), number) : number;
    }
    set("You", state.selected, path, value);
    renderSoon();
});

addEventListener("pointerdown", () => (pressed = true), true);
for (const release of ["pointerup", "pointercancel"]) {
    addEventListener(release, () => {
        pressed = false;
        if (waiting) renderSoon();
    }, true);
}

document.addEventListener("input", (event) => {
    if (event.target === search) {
        state.command = 0;
        renderPalette();
    }
    if (event.target.id === "filter") {
        for (const button of all("[data-add]")) button.hidden = !button.dataset.add.includes(event.target.value.trim().toLowerCase());
    }
});

document.addEventListener("keydown", (event) => {
    const key = event.key.toLowerCase();
    if ((event.ctrlKey || event.metaKey) && key === "k") {
        event.preventDefault();
        if (palette.hidden) openPalette();
        else palette.hidden = true;
        return;
    }

    if (!palette.hidden) {
        const found = matching();
        const step = { arrowdown: 1, arrowup: -1 }[key];
        if (step && found.length) {
            event.preventDefault();
            state.command = (state.command + step + found.length) % found.length;
            renderPalette();
        }
        if (key === "enter" && found.length) {
            event.preventDefault();
            run(found[state.command].name);
        }
        if (key === "escape") palette.hidden = true;
        return;
    }

    if (event.target.tagName === "INPUT") {
        if (key === "enter" || key === "escape") event.target.blur();
        return;
    }
    if ((event.ctrlKey || event.metaKey) && key === "z") {
        event.preventDefault();
        undo("You");
        return;
    }
    if (event.ctrlKey || event.metaKey || event.altKey) return;

    const tool = { q: "select", w: "move", e: "rotate", r: "scale" }[key];
    const panel = ["scene", "inspector", "activity", "content", "timeline", "console"][Number(key) - 1];
    if (tool) {
        state.tool = tool;
        render();
    } else if (key === "f") {
        state.focus = !state.focus;
        render();
    } else if (panel) reveal(panel);
    else if (key === "escape") {
        state.open = [];
        render();
    }
});

find(".strip .body").addEventListener("pointerdown", (event) => {
    const keys = event.target.closest(".ruler .keys, .marks .keys");
    if (!keys) return;
    const box = keys.getBoundingClientRect();
    state.playhead = ((event.clientX - box.left) / box.width) * timeline.length;
    renderStrip();
});

function fit() {
    const high = innerHeight - find("#chooser").offsetHeight;
    const scale = Math.min(1, innerWidth / smallest.width, high / smallest.height);
    frame.style.width = `${innerWidth / scale}px`;
    frame.style.height = `${high / scale}px`;
    frame.style.transform = `scale(${scale})`;
    renderGame();
}

setInterval(() => {
    const next = coming.shift();
    if (!next) return;
    set(next.maker, next.on, next.path, next.now);
    state.touch = next;
    renderSoon();
    setTimeout(() => {
        state.touch = null;
        renderGame();
    }, 3000);
}, secondsBetweenChanges * 1000);

addEventListener("resize", fit);
addEventListener("hashchange", readAddress);
readAddress();
fit();
