// Holds what is selected, sends every change to the panels that show it, and starts the page.
// The panels have files of their own.

let chosen = objects.find((object) => object.name === "Lamp");
// The asset whose card was pressed. An object and an asset are never selected at once.
let taken = null;
const you = makers.find((maker) => maker.name === "You");

// The page pretends to open twelve seconds after the last change in scene.js, and its clock runs from there.
const opened = Date.now();
const present = () => Math.floor(at(14, 32, 19) + (Date.now() - opened) / 1000);

// After a change, every panel that shows it catches up. With a path, the inspector's row for that value does too.
function refresh(object, path) {
    tree();
    roster();
    feed();
    titles();
    marks();
    if (taken) use(taken);
    if (object !== chosen || !path) return;
    sync(object, path);
    credits(object);
}

// Writes a change into the record once the value itself has been set. `was` is what the value was before.
// With `joins`, a change a moment after another to the same value counts as part of it, so a few taps on a slider's arrow keys leave
// one line and take one undo.
function record(maker, object, path, was, joins = false) {
    const value = object.values[path];
    if (same(was, value)) return;

    const last = changes.at(-1);
    const again = joins && last.command === "object.set" && last.maker === maker && last.on === object.name && last.path === path && present() - last.time < 2;
    if (again) last.now = value;
    // A value put back to where it started within that moment was never changed.
    if (again && same(last.was, value)) past.drop(last);
    if (!again) past.note({ time: present(), maker, command: "object.set", on: object.name, path, was, now: value });
    refresh(object, path);
}

function select(object, asset = null) {
    if (object === chosen && asset === taken) return;
    chosen = object;
    taken = asset;
    you.on = object?.name ?? "Nothing";
    tree();
    roster();
    if (asset) describe(asset);
    else inspector(object, true);
    ring();
    reel.ring();
    marks(true);
}

const picked = (element) => objects.find((object) => object.id === element.dataset.id);

icons(document);
tree();
roster();
feed();
shelf();
titles();
inspector(chosen);
label();
rule();
reel.build();
logbook.write();
for (const segments of document.querySelectorAll(".segments")) glide(segments, true);
glide(dock, true);
sized.observe(document.querySelector(".picture"));
sized.observe(gameSight.pane);
fitted.observe(scenePane);
laid.observe(lanes);
new ResizeObserver(foresee).observe(shell);
addEventListener("resize", foresee);
burning();
setTimeout(arrange, calm.matches ? 0 : hush);
setTimeout(land, 3000);
setTimeout(unpackQuietly, 4600);
