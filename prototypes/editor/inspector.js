// The inspector: the selected object's components and values, and the controls that change them.
// It is built once for each selection. After that a change only touches the row it belongs to, so a slider can glide to a
// value a maker has just sent and a field being typed in is left alone.

const panel = document.getElementById("inspector");
// The panel itself, which holds the part that scrolls.
const shell = panel.parentElement;
const adder = document.getElementById("adder");

const axes = ["x", "y", "z"];
// How far a value moves for each pixel the pointer travels. Anything without a unit here is in metres or is a plain number.
const steps = { degrees: 1, lm: 5 };

const folded = new Set();
// Scale is one number for all three axes until somebody unlinks it.
let together = true;
// The button beside Scale says with its shape whether the axes are linked.
const chain = () => icon(together ? "link-simple-horizontal" : "link-simple-horizontal-break", 14);
// True while the pointer is holding a control, so a maker's change waits its turn.
let held = false;

const schema = (path) => components[path.split(".")[0]][path.split(".")[1]];
const even = (vector) => vector[0] === vector[1] && vector[1] === vector[2];
const inside = (field, number) => Math.min(field.most ?? Infinity, Math.max(field.least ?? -Infinity, Number(number.toFixed(2))));

// A small clock face for an angle. Its hand points up at nought and turns the way the value does.
const dial = (angle) => `<svg class="dial" width="14" height="14" viewBox="0 0 14 14" style="--turn: ${angle}deg" aria-hidden="true"><circle cx="7" cy="7" r="5.5"/><line x1="7" y1="7" x2="7" y2="2.5"/></svg>`;

function control(object, path) {
    const field = schema(path);
    const value = object.values[path];
    const label = words(path.split(".")[1]);
    const degrees = field.unit === "degrees" ? "°" : "";

    if (field.type === "vector" && path === "transform.scale" && together && even(value)) {
        const letters = axes.map((axis) => `<b class="${axis}">${axis.toUpperCase()}</b>`).join("");
        return `<div class="trio"><label class="field all" data-index="all"><span class="axis">${letters}</span><input class="number" value="${figure(value[0])}" aria-label="${label}"></label></div>`;
    }
    if (field.type === "vector") {
        const fields = axes.map((axis, index) => {
            const mark = degrees ? dial(value[index]) : `<span class="axis">${axis.toUpperCase()}</span>`;
            return `<label class="field ${axis}" data-index="${index}">${mark}<input class="number" value="${figure(value[index])}${degrees}" aria-label="${label} ${axis}"></label>`;
        });
        return `<div class="trio">${fields.join("")}</div>`;
    }
    if (field.type === "choice") {
        const choices = field.from.map((choice) => `<button role="radio" data-choice="${choice}" aria-checked="${choice === value}">${words(choice)}</button>`);
        return `<div class="segments" role="radiogroup" aria-label="${label}"><i class="thumb"></i>${choices.join("")}</div>`;
    }
    if (field.type === "colour") {
        return `<div class="colour"><button class="swatch" style="--paint: ${paint(value)}" title="Choose a colour" aria-label="Choose a colour"></button><label class="field"><span class="axis">#</span><input class="hex" value="${hex(value)}" maxlength="7" spellcheck="false" aria-label="${label} as hex"></label></div>`;
    }
    if (field.type === "switch") return `<button class="toggle" role="switch" aria-checked="${value}" aria-label="${label}"></button>`;
    if (field.type === "text") return `<label class="field"><input class="text" value="${safe(value)}" placeholder="None" spellcheck="false" aria-label="${label}"></label>`;

    const number = `<label class="field"><input class="number" value="${figure(value)}${degrees}" aria-label="${label}">${field.unit && !degrees ? `<span class="unit">${field.unit}</span>` : ""}</label>`;
    if (!("most" in field)) return number;
    const at = ((value - field.least) / (field.most - field.least)) * 100;
    return `<div class="range"><div class="slider" role="slider" tabindex="0" aria-label="${label}" aria-valuemin="${field.least}" aria-valuemax="${field.most}" aria-valuenow="${value}" style="--at: ${at}%"><i></i></div>${number}</div>`;
}

function section(object, component) {
    const rows = Object.keys(components[component]).map((name) => {
        const path = `${component}.${name}`;
        let link = "";
        if (path === "transform.scale") link = `<button class="link" aria-pressed="${together}" title="Keep the three axes the same" aria-label="Keep the three axes the same">${chain()}</button>`;
        if (schema(path).type === "text") link = `<button class="lead" title="Show it in the shelf" aria-label="Show it in the shelf" ${named(object.values[path]) ? "" : "hidden"}>${icon("sidebar-simple", 14, "turned")}</button>`;
        return `<div class="value" data-path="${path}"><span class="name">${words(name)}<span class="who"></span>${link}</span>${control(object, path)}</div><p class="note"></p>`;
    });
    const open = !folded.has(component);
    return `<section class="part" data-component="${component}">
        <button class="fold" aria-expanded="${open}">${words(component)}${icon("caret-down", 12)}</button>
        <div class="rows" ${open ? "" : "inert"}><div>${rows.join("")}</div></div>
    </section>`;
}

const owned = (object) => Object.keys(components).filter((component) => Object.keys(object.values).some((path) => path.startsWith(component + ".")));

function inspector(object, arrive) {
    const before = shell.offsetHeight;

    panel.innerHTML = object
        ? `<div class="title">
            ${portrait(object)}
            <div><h2>${object.name}</h2><code>${object.id}</code></div>
            <button class="tool copy" title="Copy the ID" aria-label="Copy the ID">${icon("copy")}</button>
        </div>
        ${owned(object).map((component) => section(object, component)).join("")}
        <button class="add">${icon("plus", 14)}Add component</button>`
        : `<div class="nothing"><h2>Nothing selected</h2><p>Click an object in the scene list or in the view.</p></div>`;

    if (object) credits(object);
    for (const segments of panel.querySelectorAll(".segments")) glide(segments, true);
    if (arrive) grow(before);
}

// The panel grows or shrinks to its new height, from the one it had before, while what's in it rises into place.
function grow(before) {
    if (calm.matches) return;
    panel.classList.add("arriving");
    const sizing = shell.animate([{ height: `${before}px` }, { height: `${shell.offsetHeight}px` }], { duration: 200, easing: "cubic-bezier(0.2, 0.8, 0.2, 1)" });
    sizing.finished.then(() => panel.classList.remove("arriving"));
}

// Who last set each value. The one that changed most recently also gets a line saying what it was before.
function credits(object) {
    const fresh = changes.findLast((change) => change.on === object.name && "was" in change && !change.path.startsWith("editor."));
    for (const row of panel.querySelectorAll(".value")) {
        const set = latest(object, row.dataset.path);
        row.querySelector(".who").innerHTML = set ? dot(set.maker, `${set.maker} set this at ${clock(set.time)}`) : "";
        row.nextElementSibling.innerHTML = set && set === fresh ? `${set.maker} set this at ${clock(set.time)}. It was ${shown(row.dataset.path, set.was)}.` : "";
    }
}

// Moves a segmented control's thumb under its chosen button. `still` places it with no movement, for when it is first drawn.
function glide(segments, still) {
    const thumb = segments.querySelector(".thumb");
    const button = segments.querySelector('[aria-checked="true"], [aria-selected="true"]');
    if (still) thumb.style.transition = "none";
    thumb.style.width = `${button.offsetWidth}px`;
    thumb.style.transform = `translateX(${button.offsetLeft}px)`;
    if (still) requestAnimationFrame(() => (thumb.style.transition = ""));
}

// Brings one row's control up to date with the value it shows.
function sync(object, path) {
    const row = panel.querySelector(`[data-path="${path}"]`);
    if (!row) return;
    const field = schema(path);
    const value = object.values[path];
    const degrees = field.unit === "degrees" ? "°" : "";

    if (field.type === "vector") {
        const single = path === "transform.scale" && together && even(value);
        if (single !== Boolean(row.querySelector(".all"))) row.querySelector(".trio").outerHTML = control(object, path);
        for (const box of row.querySelectorAll(".field")) {
            const part = value[box.dataset.index === "all" ? 0 : box.dataset.index];
            box.querySelector("input").value = figure(part) + degrees;
            box.querySelector(".dial")?.style.setProperty("--turn", `${part}deg`);
        }
    } else if (field.type === "choice") {
        for (const button of row.querySelectorAll("[role=radio]")) button.setAttribute("aria-checked", button.dataset.choice === value);
        glide(row.querySelector(".segments"));
    } else if (field.type === "colour") {
        row.querySelector(".swatch").style.setProperty("--paint", paint(value));
        row.querySelector(".hex").value = hex(value);
    } else if (field.type === "switch") {
        row.querySelector(".toggle").setAttribute("aria-checked", value);
    } else if (field.type === "text") {
        row.querySelector("input").value = value;
        row.querySelector(".lead").hidden = !named(value);
    } else {
        row.querySelector("input").value = figure(value) + degrees;
        const slider = row.querySelector(".slider");
        slider?.style.setProperty("--at", `${((value - field.least) / (field.most - field.least)) * 100}%`);
        slider?.setAttribute("aria-valuenow", value);
    }
    if (object.kind === "light") relight(object);
}

// Selects an object and draws the eye to one of its values, whatever was put away or folded.
let sighted;
function attend(object, path) {
    if (!wanted.right) turn("right");
    select(object);
    const row = panel.querySelector(`[data-path="${path}"]`);
    if (!row) return;
    const fold = row.closest(".part").querySelector(".fold");
    if (fold.getAttribute("aria-expanded") === "false") fold.click();
    row.scrollIntoView({ block: "nearest" });
    for (const other of panel.querySelectorAll(".sought")) other.classList.remove("sought");
    // Pressed twice, it has to start again from nothing.
    row.offsetWidth;
    row.classList.add("sought");
    clearTimeout(sighted);
    sighted = setTimeout(() => row.classList.remove("sought"), 2200);
}

// Which value a control changes: its path, what the engine says about it, and which axis if it is one of three.
function aim(element) {
    const path = element.closest(".value").dataset.path;
    return { path, field: schema(path), index: element.closest("[data-index]")?.dataset.index };
}

// Writes a number into the selected object, into one axis, all three, or the whole value. The old value is replaced and never
// altered, so whoever kept it still has what it was.
function put(path, index, number) {
    if (index === undefined) chosen.values[path] = number;
    else if (index === "all") chosen.values[path] = [number, number, number];
    else chosen.values[path] = chosen.values[path].with(Number(index), number);
    sync(chosen, path);
    marks();
}

// Follows the pointer from a press to its release. `move` gets how far it has gone across and the event itself.
function follow(press, element, move, done) {
    press.preventDefault();
    element.setPointerCapture(press.pointerId);
    held = true;
    const ending = new AbortController();
    const stop = () => {
        ending.abort();
        held = false;
        done();
    };
    element.addEventListener("pointermove", (event) => move(event.clientX - press.clientX, event), { signal: ending.signal });
    element.addEventListener("pointerup", stop, { signal: ending.signal });
    element.addEventListener("pointercancel", stop, { signal: ending.signal });
}

// A press on a number that turns into a drag changes it. A press that stays put is a click, and the number can be typed over.
function scrub(press, box, input) {
    const { path, field, index } = aim(box);
    const was = chosen.values[path];
    const from = index === undefined ? was : was[index === "all" ? 0 : index];
    let moved = false;

    follow(press, box, (across) => {
        if (!moved && Math.abs(across) < 3) return;
        moved = true;
        box.classList.add("scrubbing");
        put(path, index, inside(field, from + across * (steps[field.unit] ?? 0.01)));
    }, () => {
        box.classList.remove("scrubbing");
        if (!moved) {
            input.focus();
            input.select();
            return;
        }
        // The click that follows a drag would put the cursor in the field, as if it had been a click.
        box.addEventListener("click", (click) => click.preventDefault(), { once: true });
        record("You", chosen, path, was);
    });
}

function slide(press, slider) {
    const { path, field } = aim(slider);
    const was = chosen.values[path];
    const step = steps[field.unit] ?? 0.01;
    const box = slider.getBoundingClientRect();
    const to = (event) => {
        const share = Math.min(1, Math.max(0, (event.clientX - box.left) / box.width));
        put(path, undefined, inside(field, Math.round((field.least + share * (field.most - field.least)) / step) * step));
    };

    slider.classList.add("scrubbing");
    to(press);
    follow(press, slider, (across, event) => to(event), () => {
        slider.classList.remove("scrubbing");
        slider.focus();
        record("You", chosen, path, was);
    });
}

// Puts a floating panel beside the control that opened it: under it if there's room, over it if there isn't.
function place(float, anchor) {
    float.showPopover();
    const box = anchor.getBoundingClientRect();
    const under = box.bottom + 6 + float.offsetHeight < innerHeight;
    float.style.left = `${Math.max(8, Math.min(box.left, innerWidth - float.offsetWidth - 8))}px`;
    float.style.top = `${under ? box.bottom + 6 : box.top - 6 - float.offsetHeight}px`;
    float.style.transformOrigin = under ? "top left" : "bottom left";
}

// The components this object doesn't have yet, narrowed by what has been typed.
function offer() {
    const typed = adder.querySelector("input").value.trim().toLowerCase();
    const spare = Object.keys(components).filter((component) => !owned(chosen).includes(component));
    // A component whose own name matches comes before one that only has a value by that name.
    const named = spare.filter((component) => component.includes(typed));
    const found = [...named, ...spare.filter((component) => !named.includes(component) && Object.keys(components[component]).some((name) => name.toLowerCase().includes(typed)))];
    adder.querySelector("ul").innerHTML = found.length
        ? found.map((component) => `<li><button data-component="${component}"><b>${words(component)}</b><span>${Object.keys(components[component]).map(words).join(", ").toLowerCase()}</span></button></li>`).join("")
        : `<li class="none">${spare.length ? "No component has that name." : `${chosen.name} has every component.`}</li>`;
}

function add(component) {
    const values = Object.fromEntries(Object.entries(components[component]).map(([name, field]) => [`${component}.${name}`, field.start]));
    Object.assign(chosen.values, values);
    past.note({ time: present(), maker: "You", command: "object.add", on: chosen.name, path: component, values });
    adder.hidePopover();
    inspector(chosen, true);
    refresh(chosen);
}

function takeOff(object, component) {
    const values = Object.fromEntries(Object.entries(object.values).filter(([path]) => path.startsWith(`${component}.`)));
    for (const path of Object.keys(values)) delete object.values[path];
    past.note({ time: present(), maker: "You", command: "object.remove", on: object.name, path: component, values });
    inspector(object, true);
    refresh(object);
}

adder.addEventListener("input", offer);
adder.addEventListener("click", (event) => {
    const button = event.target.closest("[data-component]");
    if (button) add(button.dataset.component);
});
adder.addEventListener("keydown", (event) => {
    const first = adder.querySelector("[data-component]");
    if (event.key === "Enter" && event.target.matches("input") && first) add(first.dataset.component);
});

panel.addEventListener("pointerdown", (press) => {
    if (press.button !== 0) return;
    const slider = press.target.closest(".slider");
    const box = press.target.closest(".field");
    const input = box?.querySelector(".number");
    // A field still being typed in is finished first, so its change is recorded before the next one starts.
    if ((slider || input) && document.activeElement !== input && panel.contains(document.activeElement)) document.activeElement.blur();
    if (slider) slide(press, slider);
    else if (input && document.activeElement !== input) scrub(press, box, input);
});

panel.addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (!button) return;

    if (button.matches(".fold")) {
        const open = button.getAttribute("aria-expanded") !== "true";
        button.setAttribute("aria-expanded", open);
        button.nextElementSibling.inert = !open;
        folded[open ? "delete" : "add"](button.parentElement.dataset.component);
    } else if (button.matches(".copy")) {
        const code = panel.querySelector(".title code");
        navigator.clipboard?.writeText(chosen.id);
        code.textContent = "Copied";
        setTimeout(() => (code.textContent = chosen.id), 1200);
    } else if (button.matches(".add")) {
        adder.querySelector("input").value = "";
        offer();
        place(adder, button);
        adder.querySelector("input").focus();
    } else if (button.matches(".swatch")) {
        pick(button);
    } else if (button.matches(".lead")) {
        reveal(named(chosen.values[aim(button).path]));
    } else if (button.matches(".link")) {
        // Linking again makes the other two follow x, which is a change like any other.
        const was = chosen.values["transform.scale"];
        together = !together;
        button.setAttribute("aria-pressed", together);
        button.innerHTML = chain();
        if (together) chosen.values["transform.scale"] = [was[0], was[0], was[0]];
        sync(chosen, "transform.scale");
        record("You", chosen, "transform.scale", was);
    } else if (button.matches("[role=radio], .toggle")) {
        const { path } = aim(button);
        const was = chosen.values[path];
        chosen.values[path] = button.matches(".toggle") ? !was : button.dataset.choice;
        sync(chosen, path);
        record("You", chosen, path, was);
    }
});

// Typing ends with Enter or by leaving the field. Whatever doesn't make sense is put back as it was.
panel.addEventListener("change", (event) => {
    const input = event.target;
    const { path, field, index } = aim(input);
    const was = chosen.values[path];
    const number = parseFloat(input.value.replace("−", "-"));
    const digits = input.value.replace("#", "");

    if (input.matches(".number") && !Number.isNaN(number)) put(path, index, inside(field, number));
    if (input.matches(".hex") && /^[0-9a-f]{6}$/i.test(digits)) chosen.values[path] = [0, 2, 4].map((start) => Number((parseInt(digits.slice(start, start + 2), 16) / 255).toFixed(3)));
    if (input.matches(".text")) chosen.values[path] = input.value.trim();
    sync(chosen, path);
    record("You", chosen, path, was);
});

panel.addEventListener("keydown", (event) => {
    const slider = event.target.closest(".slider");
    if (event.target.matches("input") && event.key === "Enter") event.target.blur();
    if (event.target.matches("input") && event.key === "Escape") {
        sync(chosen, aim(event.target).path);
        event.target.blur();
    }
    if (!slider || !["ArrowLeft", "ArrowRight", "ArrowDown", "ArrowUp", "Home", "End"].includes(event.key)) return;

    event.preventDefault();
    const { path, field } = aim(slider);
    const was = chosen.values[path];
    const step = steps[field.unit] ?? 0.01;
    const moves = { ArrowLeft: was - step, ArrowDown: was - step, ArrowRight: was + step, ArrowUp: was + step, Home: field.least, End: field.most };
    put(path, undefined, inside(field, moves[event.key]));
    record("You", chosen, path, was, true);
});
