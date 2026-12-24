// The scene list: every object under what holds it. Branches fold, typing narrows the list, and each row can hide its object or lock it.

const list = document.getElementById("tree");
const seeker = document.getElementById("seeker");
const shut = new Set();

// Hiding or locking an object does the same to everything it holds.
const within = (object, path) => Boolean(object && (object.values[path] || within(above(object), path)));
const hidden = (object) => within(object, "editor.hidden");
const locked = (object) => within(object, "editor.locked");

// The objects with a row now. A search shows what it finds with whatever holds it, even inside a folded branch.
function listed() {
    const typed = seeker.value.trim().toLowerCase();
    const found = (object) => object.name.toLowerCase().includes(typed);
    if (typed) return objects.filter((object) => found(object) || beneath(object).some(found));
    const folded = (object) => object && (shut.has(object.id) || folded(above(object)));
    return objects.filter((object) => !folded(above(object)));
}

function tree() {
    const typed = seeker.value.trim().toLowerCase();
    const rows = listed();
    // The focus is on a row or on one of its buttons, and goes back to the same one.
    const row = document.activeElement.closest?.("#tree .row");
    const focused = row && { id: row.dataset.id, button: [...row.querySelectorAll("button")].indexOf(document.activeElement) };
    // Tab stops at one row, the selected one if it can be seen, and at that row's buttons.
    const stop = rows.includes(chosen) ? chosen : rows[0];

    document.getElementById("count").textContent = objects.length;
    list.innerHTML = rows.map((object) => {
        const index = objects.indexOf(object);
        const holds = objects[index + 1]?.depth > object.depth;
        const open = Boolean(typed) || !shut.has(object.id);
        // A little room before a new branch, so the list falls into the groups it is made of.
        const apart = index && !object.depth && (holds || objects[index - 1].depth);
        const look = holds ? "holds" : object.kind === "mesh" ? "plain" : "";
        const here = makers.filter((maker) => maker.on === object.name && maker.name !== "You");
        const [away, fixed] = [Boolean(object.values["editor.hidden"]), Boolean(object.values["editor.locked"])];
        const tab = object === stop ? 0 : -1;
        const passed = typed && !object.name.toLowerCase().includes(typed);
        return `<li class="row ${look} ${apart ? "apart" : ""} ${hidden(object) ? "away" : ""} ${passed ? "passed" : ""}" role="treeitem" tabindex="${tab}" data-id="${object.id}" aria-level="${object.depth + 1}" ${holds ? `aria-expanded="${open}"` : ""} aria-selected="${object === chosen}" style="--depth: ${object.depth}">
            <span class="twist" ${holds ? `title="${open ? "Fold" : "Unfold"}"` : ""}>${holds ? icon("caret-down", 12) : ""}</span>
            ${object.kind === "light" ? `<span class="bulb ${glyph(object)}" ${shining(object)}>${icon(glyph(object))}</span>` : icon(glyph(object), look === "plain" ? 14 : 16)}
            <span class="name">${object.name}</span>
            <span class="care"><button data-keep="hidden" tabindex="${tab}" aria-pressed="${away}" title="${away ? "Show" : "Hide"}" aria-label="${away ? "Show" : "Hide"} ${object.name}">${icon(away ? "eye-slash" : "eye", 14)}</button><button data-keep="locked" tabindex="${tab}" aria-pressed="${fixed}" title="${fixed ? "Unlock" : "Lock"}" aria-label="${fixed ? "Unlock" : "Lock"} ${object.name}">${icon(fixed ? "lock" : "lock-open", 14)}</button></span>
            ${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}
        </li>`;
    }).join("") || `<li class="none">No object called “${safe(seeker.value.trim())}”.</li>`;

    if (!focused) return;
    const back = list.querySelector(`[data-id="${focused.id}"]`) ?? list.querySelector('[tabindex="0"]');
    (back?.querySelectorAll("button")[focused.button] ?? back)?.focus();
}

// Changes which rows there are. Those that stay slide to their new places and new ones fade in, instead of the list jumping.
function shuffle(change) {
    const before = new Map([...list.children].map((row) => [row.dataset.id, row]));
    const tops = new Map([...before].map(([id, row]) => [id, row.getBoundingClientRect().top]));
    change();
    if (calm.matches) return;
    const how = { duration: 220, easing: "cubic-bezier(0.2, 0.8, 0.2, 1)" };
    for (const row of list.children) {
        const from = tops.get(row.dataset.id);
        const off = from - row.getBoundingClientRect().top;
        if (from === undefined) row.animate([{ opacity: 0, transform: "translateY(-8px)" }, {}], how);
        else if (off) row.animate([{ transform: `translateY(${off}px)` }, {}], how);
        const was = before.get(row.dataset.id)?.getAttribute("aria-expanded");
        const now = row.getAttribute("aria-expanded");
        if (was && now && was !== now) row.querySelector(".twist .icon").animate([{ transform: `rotate(${was === "true" ? 0 : -90}deg)` }, {}], how);
    }
}

function fold(object, away = !shut.has(object.id)) {
    shuffle(() => {
        shut[away ? "add" : "delete"](object.id);
        tree();
    });
}

// Hides or locks an object, or turns it back. `state` is "hidden" or "locked".
function keep(object, state) {
    const path = `editor.${state}`;
    const was = object.values[path] ?? false;
    object.values[path] = !was;
    record("You", object, path, was);
}

// Makes an object under the one that's selected, or at the top, and selects it.
function make() {
    const parent = chosen;
    const index = parent ? objects.indexOf(parent) + beneath(parent).length + 1 : objects.length;
    let name = "Object";
    for (let number = 2; objects.some((object) => object.name === name); number++) name = `Object ${number}`;
    const letters = "abcdefghjkmnpqrstvwxyz0123456789";
    const id = `e_${Array.from({ length: 12 }, () => letters[Math.floor(Math.random() * letters.length)]).join("")}`;
    // It starts where its parent is, or on the clear floor beside the table.
    const position = parent ? [...parent.values["transform.position"]] : [-1.2, 0, 1.6];
    const object = { name, id, depth: parent ? parent.depth + 1 : 0, kind: "group", made: true, values: { "transform.position": position, "transform.rotation": [0, 0, 0], "transform.scale": [1, 1, 1] } };
    homes.set(object, { ...object.values });

    shuffle(() => {
        seeker.value = "";
        for (let holder = parent; holder; holder = above(holder)) shut.delete(holder.id);
        objects.splice(index, 0, object);
        past.note({ time: present(), maker: "You", command: "object.create", on: name, objects: [object], index, under: parent });
        select(object);
        refresh(object);
    });
    list.querySelector(`[data-id="${id}"]`).scrollIntoView({ block: "nearest" });
}

// Deletes an object and everything under it, and selects what held it.
function erase(object) {
    const gone = [object, ...beneath(object)];
    const under = above(object) ?? null;
    shuffle(() => {
        past.note({ time: present(), maker: "You", command: "object.delete", on: object.name, objects: gone, index: objects.indexOf(object), under });
        objects.splice(objects.indexOf(object), gone.length);
        if (gone.includes(chosen)) select(under);
        refresh(object);
    });
}

list.addEventListener("click", (event) => {
    const row = event.target.closest(".row");
    if (!row) return;
    const button = event.target.closest("[data-keep]");
    if (button) keep(picked(row), button.dataset.keep);
    else if (event.target.closest(".twist[title]")) fold(picked(row));
    else select(picked(row));
});

// Up and down move through the list and select as they go, as in any list of files. Left folds a branch or goes to what holds the
// row, and right opens one or goes into it.
list.addEventListener("keydown", (event) => {
    const row = event.target.closest(".row");
    if (!row || event.target.closest(".care") || event.ctrlKey || event.altKey || event.metaKey) return;
    const object = picked(row);
    // The row that's selected already leaves Space to the timeline.
    if (event.key === " " && object === chosen && tabs.chosen === "timeline") return;
    const open = row.getAttribute("aria-expanded");
    if ((event.key === "ArrowLeft" && open === "true") || (event.key === "ArrowRight" && open === "false")) {
        event.preventDefault();
        return fold(object);
    }
    const holder = object.depth && list.querySelector(`[data-id="${above(object).id}"]`);
    const next = { ArrowDown: row.nextElementSibling, ArrowUp: row.previousElementSibling, ArrowLeft: holder, ArrowRight: open && row.nextElementSibling, Home: list.firstElementChild, End: list.lastElementChild, Enter: row, " ": row }[event.key];
    if (!next) return;
    event.preventDefault();
    next.focus();
    select(picked(next));
});

// Find opens a field in place of the panel's title.
const seeking = document.getElementById("seek");
function find(open = !list.parentElement.classList.contains("seeking")) {
    list.parentElement.classList.toggle("seeking", open);
    seeking.setAttribute("aria-expanded", open);
    seeker.parentElement.inert = !open;
    if (open) return seeker.focus();
    if (!seeker.value) return;
    shuffle(() => {
        seeker.value = "";
        tree();
    });
}

seeking.addEventListener("click", () => find());
document.getElementById("make").addEventListener("click", make);
seeker.addEventListener("input", () => shuffle(tree));
seeker.addEventListener("keydown", (event) => {
    if (event.key === "Escape") {
        find(false);
        seeking.focus();
    }
    if (event.key !== "ArrowDown" && event.key !== "Enter") return;
    event.preventDefault();
    const typed = seeker.value.trim().toLowerCase();
    const first = listed().find((object) => object.name.toLowerCase().includes(typed));
    if (!first) return;
    select(first);
    list.querySelector(`[data-id="${first.id}"]`).focus();
});
