// What you have changed, so it can be taken back. Undo is each maker's own: yours takes back your changes and nobody else's, and if
// somebody has changed the same value since, it is left as they made it.

const past = {
    // Your changes that can be taken back, oldest first, and those that have been and can be put back again.
    done: changes.filter((change) => change.maker === "You"),
    undone: [],

    // Every new change goes into the record through here. One of yours can be undone from then on.
    note(change) {
        changes.push(change);
        const lost = replaced(change);
        if (lost) log("hub", `Told ${lost.maker === "You" ? "you" : lost.maker} that ${change.maker === "You" ? "you" : change.maker} set ${change.on} ${change.path} to ${typable(change.path, change.now)}, replacing ${typable(change.path, lost.now)}.`, { on: change.on, path: change.path });
        if (change.maker !== "You") return;
        past.done.push(change);
        past.undone.length = 0;
    },

    // A change that came to nothing is forgotten.
    drop(change) {
        changes.splice(changes.indexOf(change), 1);
        if (past.done.includes(change)) past.done.splice(past.done.indexOf(change), 1);
    },

    undo: () => back("undo"),
    redo: () => back("redo"),
};

// When one maker's value replaces another's within a minute, the hub tells the maker who lost. This is the change that was replaced.
function replaced(change) {
    const before = "was" in change && changes.slice(0, changes.indexOf(change)).findLast((other) => other.on === change.on && other.path === change.path);
    return before && before.maker !== change.maker && change.time - before.time < 60 ? before : null;
}

// How a change is named on the button, after "Undo" or "Redo".
function called(change) {
    if (change.path === "editor.hidden") return `${change.now ? "Hide" : "Show"} ${change.on}`;
    if (change.path === "editor.locked") return `${change.now ? "Lock" : "Unlock"} ${change.on}`;
    if (change.command === "timeline.move") return `Move a key in ${change.on}`;
    const verbs = { "object.set": "Set", "object.add": "Add", "object.remove": "Remove", "object.create": "Create", "object.delete": "Delete" };
    return `${verbs[change.command]} ${change.on} ${change.path ?? ""}`.trim();
}

// Whoever has touched what a change made since it was made, other than you.
const since = (change, touches) => changes.slice(changes.indexOf(change) + 1).findLast((other) => other.maker !== "You" && other.on === change.on && touches(other));

// Takes back the last change, or puts back the last one taken back.
function back(command) {
    const undoing = command === "undo";
    preview.finish();
    if (held || busy()) return;
    const change = (undoing ? past.done : past.undone).pop();
    if (!change) return;
    arriving?.finish();

    const object = change.objects?.[0] ?? objects.find((object) => object.name === change.on);
    const reversal = { time: present(), maker: "You", command, of: change, on: change.on, path: change.path };

    if (change.command === "timeline.move") {
        const [from, to] = undoing ? [change.now, change.was] : [change.was, change.now];
        changes.push({ ...reversal, was: from, now: to });
        tabs.show("timeline");
        reel.take(change.key);
        shift(change.key, to);
        retake();
    } else if (change.command === "object.set") {
        const [from, to] = undoing ? [change.now, change.was] : [change.was, change.now];
        if (!same(object.values[change.path] ?? false, from)) {
            const other = since(change, (other) => other.path === change.path);
            return refuse(`${other?.maker ?? "Another maker"} has changed ${change.on} ${change.path} since, so it stays as it is.`, change);
        }
        changes.push({ ...reversal, was: from, now: to });
        object.values[change.path] = to;
        reselect(object);
        refresh(object, change.path);
        passage(object, change.path, from, to, 480);
    } else if (change.values) {
        // Adding a component and taking one off are each other's reverse, and so are making objects and deleting them below.
        const leaves = undoing === (change.command === "object.add");
        const other = leaves && since(change, (other) => other.path?.startsWith(`${change.path}.`));
        if (other) return refuse(`${other.maker} has changed ${change.on} ${change.path} since, so it stays as it is.`, change);
        if (leaves) for (const path of Object.keys(change.values)) delete object.values[path];
        else Object.assign(object.values, change.values);
        changes.push(reversal);
        if (object === chosen) inspector(object, true);
        else reselect(object);
        refresh(object);
    } else {
        changes.push(reversal);
        const leaves = undoing === (change.command === "object.create");
        shuffle(() => {
            if (leaves) objects.splice(objects.indexOf(object), change.objects.length);
            else objects.splice(change.index, 0, ...change.objects);
            if (!leaves || change.objects.includes(chosen)) select(leaves ? change.under : object);
            refresh(object);
        });
    }
    (undoing ? past.undone : past.done).push(change);
    titles();
}

// What was taken back is selected, so it can be seen going back.
const reselect = (object) => object !== chosen && select(object);

function refuse(why, { on, path }) {
    tell(why);
    log("hub", `stale: ${why}`, { level: "warning", on, path });
    titles();
}

// The two buttons say what they would do next.
function titles() {
    for (const [id, verb, stack, keys] of [["undo", "Undo", past.done, "Ctrl+Z"], ["redo", "Redo", past.undone, "Ctrl+Shift+Z"]]) {
        const button = document.getElementById(id);
        const change = stack.at(-1);
        const name = change ? `${verb} ${called(change)}` : `Nothing to ${id}`;
        button.disabled = !change;
        button.title = change ? `${name} (${keys})` : name;
        button.setAttribute("aria-label", name);
        const label = button.querySelector("span");
        if (label) label.textContent = change ? name : "Undo";
    }
}

// A few words over the view, for something that was asked for and couldn't be done.
let quieten;
function tell(words) {
    const notice = document.getElementById("notice");
    notice.textContent = words;
    notice.classList.add("said");
    clearTimeout(quieten);
    quieten = setTimeout(() => notice.classList.remove("said"), 4200);
}

document.getElementById("undo").addEventListener("click", past.undo);
document.getElementById("redo").addEventListener("click", past.redo);
