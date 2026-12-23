// Holds what is selected, sends every change to the panels that show it, and starts the page.
// The scene list, the shelf and the undo button are drawn here too. The other panels have files of their own.

let chosen = objects.find((object) => object.name === "Lamp");
const you = makers.find((maker) => maker.name === "You");

// The page pretends to open twelve seconds after the last change in scene.js, and its clock runs from there.
const opened = Date.now();
const present = () => Math.floor(at(14, 32, 19) + (Date.now() - opened) / 1000);

function tree() {
    const list = document.getElementById("tree");
    const focused = list.contains(document.activeElement) && document.activeElement.closest(".row").dataset.id;

    document.getElementById("count").textContent = objects.length;
    list.innerHTML = objects.map((object, index) => {
        const holds = objects[index + 1]?.depth > object.depth;
        // A little room before a new branch, so the list falls into the groups it is made of.
        const apart = index && !object.depth && (holds || objects[index - 1].depth);
        const look = holds ? "holds" : object.kind === "mesh" ? "plain" : "";
        const here = makers.filter((maker) => maker.on === object.name && maker.name !== "You");
        return `<li class="row ${look} ${apart ? "apart" : ""}" role="treeitem" tabindex="0" data-id="${object.id}" aria-selected="${object === chosen}" style="--depth: ${object.depth}">
            <span class="twist">${holds ? icon("chevron-down", 12) : ""}</span>
            ${object.kind === "light" ? `<span class="bulb" ${shining(object)}>${icon(glyph(object))}</span>` : icon(glyph(object), look === "plain" ? 14 : 16)}
            <span class="name">${object.name}</span>
            <span class="care"><button title="Hide">${icon("eye", 14)}</button><button title="Lock">${icon("lock-open", 14)}</button></span>
            ${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}
        </li>`;
    }).join("");
    if (focused) list.querySelector(`[data-id="${focused}"]`).focus();
}

function shelf() {
    const sorts = { mesh: "box", material: "palette", texture: "image" };
    document.getElementById("assets").innerHTML = assets.map((asset) => `<li title="${words(asset.kind)}, used ${asset.used} times"><div class="thumb" style="${cut(asset.crop)}">${icon(sorts[asset.kind], 14)}</div><span class="name">${asset.name}</span></li>`).join("");
}

// Undo is each maker's own and names what it would take back.
function undo() {
    const verbs = { "object.set": "Set", "object.add": "Add", "object.create": "Create" };
    const mine = changes.findLast((change) => change.maker === "You");
    const name = `Undo ${verbs[mine.command]} ${mine.on} ${mine.path ?? ""}`.trim();
    document.querySelector("#undo span").textContent = name;
    document.getElementById("undo").title = `${name} (Ctrl+Z)`;
}

// After a change, every panel that shows it catches up. With a path, the inspector's row for that value does too.
function refresh(object, path) {
    tree();
    roster();
    feed();
    undo();
    marks();
    if (object !== chosen || !path) return;
    sync(object, path);
    credits(object);
}

// Writes a change into the record once the value itself has been set. `was` is what the value was before.
// Changes a moment apart by one maker to one value count as one, so a few taps on a slider's arrow keys leave one line.
function record(maker, object, path, was) {
    const value = object.values[path];
    if (same(was, value)) return;

    const last = changes.at(-1);
    const again = last.maker === maker && last.on === object.name && last.path === path && present() - last.time < 2;
    if (again) last.now = value;
    // A value put back to where it started within that moment was never changed.
    if (again && same(last.was, value)) changes.pop();
    if (!again) changes.push({ time: present(), maker, command: "object.set", on: object.name, path, was, now: value });
    refresh(object, path);
}

function select(object) {
    if (object === chosen) return;
    chosen = object;
    you.on = object?.name ?? "Nothing";
    tree();
    roster();
    inspector(object, true);
    marks(true);
}

const picked = (element) => objects.find((object) => object.id === element.dataset.id);

document.getElementById("tree").addEventListener("click", (event) => {
    const row = event.target.closest(".row");
    if (row && !event.target.closest(".care")) select(picked(row));
});

// Up and down move through the list and select as they go, as in any list of files.
document.getElementById("tree").addEventListener("keydown", (event) => {
    const row = event.target.closest(".row");
    const next = { ArrowDown: row?.nextElementSibling, ArrowUp: row?.previousElementSibling, Enter: row, " ": row }[event.key];
    if (!next || event.target.closest(".care")) return;
    event.preventDefault();
    next.focus();
    select(picked(next));
});

icons(document);
tree();
roster();
feed();
shelf();
undo();
inspector(chosen);
for (const segments of document.querySelectorAll(".segments")) glide(segments, true);
sized.observe(document.querySelector(".picture"));
new ResizeObserver(foresee).observe(shell);
addEventListener("resize", foresee);
burning();
setTimeout(arrange, calm.matches ? 0 : hush);
setTimeout(land, 3000);
