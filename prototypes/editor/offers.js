// What the command box can find: the engine's commands, the editor's own actions, the scene's objects and what is in the shelf.
//
// Everything found is an offer, which is one line in the box. `run` does it, and the box closes. `next` returns a step instead, when
// there is something more to ask. `check` is asked before `run`, and returns why not when the engine would refuse.
// A step is one question: `chip` is the answer that led to it, `hint` the question, and `list` what fits what has been typed.

const mono = (text) => `<code>${text}</code>`;

// Where the letters typed are in a text: in one piece, best at the start of a word, or split over the starts of several words, so
// "sbs" finds Side by side. Dots and dashes count as spaces. `rank` is lower for a better match.
function fit(text, typed) {
    const [plainly, letters] = [text, typed].map((each) => each.toLowerCase().replace(/[-._]/g, " "));
    const starts = [...plainly].flatMap((_, index) => (!index || plainly[index - 1] === " " ? [index] : []));
    const whole = starts.find((start) => plainly.startsWith(letters, start)) ?? plainly.indexOf(letters);
    if (whole >= 0) return { rank: plainly === letters ? 0 : whole === 0 ? 1 : starts.includes(whole) ? 2 : 3, places: [...letters].map((_, index) => whole + index) };

    const wanted = letters.replaceAll(" ", "");
    const split = (from, rest) => {
        if (!rest) return [];
        for (const start of starts.filter((start) => start >= from)) {
            let length = 0;
            while (length < rest.length && plainly[start + length] === rest[length]) length++;
            for (; length; length--) {
                const after = split(start + length, rest.slice(length));
                if (after) return [...Array.from({ length }, (_, index) => start + index), ...after];
            }
        }
        return null;
    };
    const places = split(0, wanted);
    return places && { rank: 4, places };
}

// The offers that fit what has been typed, best first, each with the letters that matched. What a command does counts for less than
// what it's called.
function sift(typed, offers) {
    if (!typed) return offers;
    return offers
        .map((offer) => {
            const name = fit(offer.name, typed);
            const about = !name && typed.length > 2 && offer.about && fit(offer.about, typed);
            return { ...offer, places: name?.places, aboutPlaces: about?.rank < 3 ? about.places : null, rank: name?.rank ?? (about?.rank < 3 ? 5 : null) };
        })
        .filter((offer) => offer.rank !== null)
        .sort((one, other) => one.rank - other.rank);
}

// Turns what was typed into a value, or says why it won't do, with one of the engine's codes and a sentence to act on.
function weigh(path, typed) {
    const { type, unit, least, most, from } = schema(path);
    const text = typed.trim().replaceAll("−", "-");
    const mismatch = (why) => ({ code: "mismatch", why });

    if (type === "number") {
        const digits = text.replace(/,(?=\d{3})/g, "").match(/^(-?\d*\.?\d+)\s*(lm|°|degrees)?$/i);
        if (!digits) return mismatch(`It has to be a number, such as ${schema(path).start}.`);
        const value = Number(Number(digits[1]).toFixed(2));
        if (value < least) return { code: "range", why: `The least it can be is ${least}.`, instead: least };
        if (value > most) return { code: "range", why: `The most it can be is ${most}.`, instead: most };
        return { value };
    }
    if (type === "vector") {
        const parts = text.split(/[\s,]+/).map(Number);
        const all = parts.length === 1 && path === "transform.scale" ? [parts[0], parts[0], parts[0]] : parts;
        if (!text || all.length !== 3 || all.some(Number.isNaN)) return mismatch(`It has to be three numbers${unit ? " in degrees" : ""}, such as ${schema(path).start.join(" ")}.`);
        return { value: all.map((part) => Number(part.toFixed(3))) };
    }
    if (type === "choice") {
        const choice = text && from.find((choice) => choice.startsWith(text.toLowerCase()));
        return choice ? { value: choice } : mismatch(`It can be ${from.slice(0, -1).join(", ")} or ${from.at(-1)}.`);
    }
    if (type === "colour") {
        const digits = text.replace("#", "");
        const swatch = text.length > 2 && assets.find((asset) => asset.kind === "colour" && asset.name.toLowerCase().startsWith(text.toLowerCase()));
        if (swatch) return { value: swatch.colour };
        if (/^[0-9a-f]{6}$/i.test(digits)) return { value: [0, 2, 4].map((start) => Number((parseInt(digits.slice(start, start + 2), 16) / 255).toFixed(3))) };
        return mismatch("It has to be a colour from the shelf or six hex digits, such as FFB866.");
    }
    if (type === "switch") {
        const word = text.toLowerCase();
        if (["on", "true", "yes"].includes(word)) return { value: true };
        return ["off", "false", "no"].includes(word) ? { value: false } : mismatch("It can be on or off.");
    }
    return { value: text };
}

function enter(object, path, value) {
    arriving?.finish();
    select(object);
    const was = object.values[path];
    if (same(was, value)) return tell(`${object.name} ${path} was that already.`);
    object.values[path] = value;
    record("You", object, path, was);
    passage(object, path, was, value, 700);
}

// The offer to set one value. In the value's own step the line is only the value, and anywhere else it says the whole thing.
function setting(object, path, typed, why = "") {
    const answer = weigh(path, typed);
    const value = answer.code ? safe(typed) : said(path, answer.value);
    return {
        id: `${object.id} ${path} ${typed}`,
        name: typed,
        picture: portrait(object),
        html: value,
        full: `Set <b>${object.name}</b> ${mono(path)} to <b>${value}</b>`,
        about: why || `now ${typable(path, object.values[path]) || "none"}${suffix(schema(path))}`,
        run: () => enter(object, path, answer.value),
        check: () => answer.code && { ...answer, asked: `You sent ${typed} for ${object.name} ${path}.`, on: object.name, path, instead: answer.instead === undefined ? null : setting(object, path, String(answer.instead)) },
    };
}
const wholly = (offer) => ({ ...offer, html: offer.full });

// An object's values, with the ones somebody is most likely to be after first: those changed last, then its own before where it stands.
const paths = (object) => owned(object)
    .sort((one, other) => (one === "transform") - (other === "transform"))
    .flatMap((component) => Object.keys(components[component]).map((name) => `${component}.${name}`))
    .sort((one, other) => changes.indexOf(latest(object, other)) - changes.indexOf(latest(object, one)));

// What a value is likely to be set to: where it was before, what a new one starts at, its two ends, or things there are names for.
function likely(object, path) {
    const { type, from, start, least, most } = schema(path);
    const now = object.values[path];
    const named = (kinds) => assets.filter((asset) => kinds.includes(asset.kind));
    if (type === "choice") return from.map((choice) => setting(object, path, choice, choice === now ? "what it is now" : " "));
    if (type === "switch") return ["on", "off"].map((word) => setting(object, path, word, (word === "on") === now ? "what it is now" : " "));
    if (type === "colour") return named(["colour"]).map((asset) => ({ ...setting(object, path, hex(asset.colour), " "), name: asset.name, html: "", side: said(path, asset.colour), picture: `<span class="swatch" style="--paint: ${paint(asset.colour)}"></span>` }));
    if (type === "text") {
        const kinds = { "mesh.asset": ["model", "material"], "script.file": ["script"], "script.sound": ["sound"], "sound.event": ["sound"] }[path];
        return named(kinds).map((asset) => ({ ...setting(object, path, asset.name, " "), html: "", side: titled(sort(asset).one), picture: still(asset, { shape: 1 }) }));
    }
    const change = latest(object, path);
    const spots = [[change?.was, change && `before ${change.maker === "You" ? "you" : change.maker} changed it`], [start, "what a new one starts at"], [least, "the least"], [most, "the most"]];
    const seen = new Set([typable(path, now)]);
    return spots.filter(([value]) => value !== undefined && !seen.has(typable(path, value)) && seen.add(typable(path, value))).map(([value, why]) => setting(object, path, typable(path, value), why));
}

function valueStep(object, path) {
    const { type, least, most } = schema(path);
    return {
        chip: mono(path),
        hint: `now ${typable(path, object.values[path]) || "none"}`,
        aside: least === undefined ? "" : `${least} to ${most}${suffix(schema(path))}`,
        list(typed) {
            if (!typed) return likely(object, path);
            const found = ["choice", "switch", "colour", "text"].includes(type) ? sift(typed, likely(object, path)) : [];
            return found.length && type !== "text" ? found : [...found, setting(object, path, typed)];
        },
    };
}

const valueOffer = (object, path) => ({ name: path, code: true, about: words(path.split(".")[1]), side: said(path, object.values[path]), next: () => valueStep(object, path) });

const fieldStep = (object) => ({
    chip: object.name,
    hint: "Which value?",
    list: (typed) => [...readings(typed, [object]).map(wholly), ...sift(typed, paths(object).map((path) => valueOffer(object, path)))],
});

// Reads a whole sentence, such as "lamp 1200", "lamp colour ffb866" or "object.set Lamp light.lumens 1200". The selected object can be
// left out. What it can make sense of comes back as offers, the surest first.
function readings(typed, among = objects) {
    const parts = typed.replace(/^\s*(object\.)?set\s+/i, "").trim().split(/\s+/).filter(Boolean);
    const found = [];
    for (const object of among) {
        const name = object.name.toLowerCase();
        for (let cut = parts.length - 1; cut >= 0; cut--) {
            const head = parts.slice(0, cut).join(" ").toLowerCase();
            if (cut ? !name.startsWith(head) : object !== chosen && among.length > 1) continue;
            const [first, ...rest] = parts.slice(cut);
            const asked = first.toLowerCase();
            const sure = cut ? (name === head ? 0 : 1) : 2;

            const wanted = asked.length > 1 && Number.isNaN(Number(asked)) ? paths(object).filter((path) => path.toLowerCase().startsWith(asked) || path.split(".")[1].toLowerCase().startsWith(asked)) : [];
            if (rest.length) for (const path of wanted) found.push({ sure, ...setting(object, path, rest.join(" ")) });
            else if (cut) for (const path of wanted) found.push({ sure: sure + 0.5, ...valueOffer(object, path), about: `on ${object.name}`, picture: portrait(object) });
            if (wanted.length) continue;

            // With no value named, it goes to whichever could be that. With no object named either, only a number is clear enough.
            const bare = parts.slice(cut).join(" ");
            for (const path of paths(object)) {
                const { type } = schema(path);
                if (["vector", "text"].includes(type) || (type === "choice" && bare.length < 3) || (type !== "number" && !cut)) continue;
                const answer = weigh(path, bare);
                if (answer.code !== "mismatch") found.push({ sure: sure + (type === "number" ? 0 : 0.2), ...setting(object, path, bare) });
            }
        }
    }
    return found.sort((one, other) => one.sure - other.sure).slice(0, 5);
}

const objectOffer = (object) => ({ name: object.name, picture: portrait(object), kind: "Object", passing: true, run: () => visit(object) });

// Selects an object and shows its row, wherever in the list it is.
function visit(object) {
    for (let holder = above(object); holder; holder = above(holder)) shut.delete(holder.id);
    select(object);
    tree();
    list.querySelector(`[data-id="${object.id}"]`)?.scrollIntoView({ block: "nearest" });
}

// Asks which object, then goes on with it. The selected one comes first.
const objectStep = (command, then, sentence = () => []) => ({
    chip: mono(command),
    hint: "Which object?",
    list: (typed) => [...sentence(typed), ...sift(typed, objects.toSorted((one, other) => (other === chosen) - (one === chosen)).map((object) => ({ ...objectOffer(object), passing: false, about: object === chosen ? "selected" : "", ...then(object) })))],
});

// What was in the room when its picture was taken has to stay, as the picture, its light and the makers all count on it.
const kept = (object, component = "transform") => Object.keys(homes.get(object)).some((path) => path.startsWith(`${component}.`)) && !object.made;

const componentStep = (object, command) => ({
    chip: object.name,
    hint: "Which component?",
    list(typed) {
        const adding = command === "object.add";
        const offers = Object.keys(components).filter((component) => owned(object).includes(component) !== adding).map((component) => ({
            id: `${command} ${object.id} ${component}`,
            name: component,
            code: true,
            about: Object.keys(components[component]).map(words).join(", ").toLowerCase(),
            full: `${adding ? "Add" : "Remove"} ${mono(component)} ${adding ? "to" : "from"} <b>${object.name}</b>`,
            run() {
                select(object);
                if (adding) add(component);
                else takeOff(object, component);
            },
            check() {
                const asked = `You asked to take ${component} off ${object.name}.`;
                if (owned(object).includes(component) === adding) return { code: adding ? "taken" : "notFound", why: `${object.name} ${adding ? "has one already" : "doesn't have one any more"}.`, asked };
                if (component === "transform") return { code: "invalid", why: "Everything in a scene stands somewhere, so a transform stays.", asked };
                if (!adding && kept(object, component)) return { code: "invalid", why: "The room's picture was taken with this in it, so the prototype keeps it. One you've added can go.", asked };
            },
        }));
        return sift(typed, offers);
    },
});

const deleting = (object) => ({
    id: `object.delete ${object.id}`,
    full: `Delete <b>${object.name}</b>`,
    run: () => erase(object),
    check: () => kept(object) && { code: "invalid", why: `The room's picture was taken with ${object.name} in it, so the prototype keeps it. You can hide it.`, asked: `You asked to delete ${object.name}.`, instead: hiding(object) },
});

const hiding = (object) => ({ passing: true, name: `${object.values["editor.hidden"] ? "Show" : "Hide"} ${object.name}`, picture: icon(object.values["editor.hidden"] ? "eye" : "eye-slash"), run: () => keep(object, "hidden") });

const sceneStep = {
    chip: mono("scene.create"),
    hint: "What's it called?",
    list: (typed) => (typed ? [{
        id: `scene.create ${typed}`, name: typed, html: safe(typed), picture: icon("plus"), about: "a new scene",
        full: `Create scene <b>${safe(typed)}</b>`,
        run: () => tell(`scene.create would make ${typed} with nothing in it. The prototype has only this room.`),
        check: () => typed === "front-room" && { code: "taken", why: "This project has a scene called front-room. Pick another name.", asked: "You asked for a scene called front-room." },
    }] : []),
};

// What each of the engine's commands does here.
const doings = {
    "object.create": { run: make },
    "object.delete": { next: () => objectStep("object.delete", deleting) },
    "object.set": { next: () => objectStep("object.set", (object) => ({ next: () => fieldStep(object) }), (typed) => readings(typed).map(wholly)) },
    "object.add": { next: () => objectStep("object.add", (object) => ({ next: () => componentStep(object, "object.add") })) },
    "object.remove": { next: () => objectStep("object.remove", (object) => ({ next: () => componentStep(object, "object.remove") })) },
    // Reading an object lists its values, and any of them can be gone on with.
    "object.get": { next: () => objectStep("object.get", (object) => ({ next: () => ({ ...fieldStep(object), hint: "Its values" }) })) },
    "object.list": { next: () => ({ ...objectStep("object.list", () => ({})), hint: `${objects.length} objects` }) },
    "scene.list": { next: () => ({ chip: mono("scene.list"), hint: "1 scene", list: (typed) => sift(typed, [{ name: "front-room", picture: icon("folder-simple"), about: `open now, with ${objects.length} objects`, run: () => tell("front-room is open already.") }]) }) },
    "scene.create": { next: () => sceneStep },
    "undo": { run: () => (past.done.length ? past.undo() : tell("Nothing to undo.")), keys: ["Ctrl", "Z"] },
    "redo": { run: () => (past.undone.length ? past.redo() : tell("Nothing to redo.")), keys: ["Ctrl", "Shift", "Z"] },
};
const commandOffers = () => commands.map((command) => ({ ...command, id: command.name, code: true, picture: icon("caret-right", 14), ...doings[command.name] }));

// The editor's own actions. Each calls what its button calls.
function actionOffers() {
    const tool = (name, label, key, mark) => ({ name: `${label} tool`, picture: icon(mark, 16, tools.chosen === name ? "on" : ""), side: tools.chosen === name ? "In hand" : "", keys: [key], run: () => tools.pick(name) });
    const sight = (name, label, about) => ({ name: label, picture: icon("image", 16, views.chosen === name ? "on" : ""), about, side: views.chosen === name ? "Showing" : "", run: () => views.show(name) });
    const side = (name, label) => ({ name: `${wanted[name] ? "Hide" : "Show"} ${label}`, picture: icon("sidebar-simple", 16, { bottom: "turned", right: "mirrored" }[name]), run: () => turn(name) });
    const movement = (choice, label, about) => ({ name: label, about, picture: icon("arrows-clockwise", 16, calm.choice === choice ? "on" : ""), side: calm.choice === choice ? "Chosen" : "", run: () => choose(choice) });
    const pill = document.getElementById("command");
    const appearance = (choice, label, about, mark) => ({ name: label, about, picture: icon(mark, 16, looks.appearance === choice ? "on" : ""), side: looks.appearance === choice ? "Chosen" : "", run: () => decide("appearance", choice, pill) });
    const accent = (choice) => ({ name: `${titled(choice)} accent`, about: "The colour of what's selected", picture: `<span class="accent" data-accent="${choice}"></span>`, side: looks.accent === choice ? "Chosen" : "", run: () => decide("accent", choice, pill) });
    const page = (name, about) => ({ name: `Open the ${name}`, picture: icon("sidebar-simple", 16, tabs.chosen === name ? "turned on" : "turned"), about, side: tabs.chosen === name ? "Showing" : "", run: () => tabs.show(name) });
    const actions = [
        { name: "Play", picture: icon("play"), about: "Run the game in the whole window", run: () => turn("playing") },
        page("content", "What the game is made of"),
        page("timeline", `${timeline.name}, and what it does to the room`),
        page("console", "What the engine has said"),
        { name: `Preview ${timeline.name}`, picture: icon("play"), about: "Play the timeline over the scene", keys: ["Space"], run: () => (tabs.show("timeline"), preview.play()) },
        tool("select", "Select", "Q", "cursor"),
        tool("move", "Move", "W", "arrows-out-cardinal"),
        tool("rotate", "Rotate", "E", "arrows-clockwise"),
        tool("scale", "Scale", "R", "arrows-out-simple"),
        { name: "Snap while dragging", picture: icon("magnet", 16, tools.snapping ? "on" : ""), side: tools.snapping ? "On" : "Off", run: () => tools.snap() },
        { name: `Use ${tools.local ? "the world's" : "the object's own"} axes`, picture: icon(tools.local ? "globe-simple" : "cube"), run: () => tools.turn() },
        sight("game", "Game view", "What the player sees"),
        sight("scene", "Scene view", "The room from the editor's own camera"),
        sight("both", "Side by side", "Both views at once"),
        { name: "Grid", picture: icon("grid-nine", 16, floorGrid.on ? "on" : ""), about: "Lines on the floor", side: floorGrid.on ? "On" : "Off", run: () => floorGrid.turn() },
        { name: "Focus on the selection", picture: icon("crosshair"), keys: ["F"], run: focus },
        { name: wanted.alone ? "Bring the panels back" : "Show only the view", picture: icon("arrows-out"), keys: ["Tab"], run: () => turn("alone") },
        side("left", "the scene list"),
        side("bottom", "the shelf"),
        side("right", "the inspector and makers"),
        { name: "Find an object", picture: icon("magnifying-glass"), about: "Narrow the scene list", focuses: true, run: seekOut },
        appearance("light", "Light mode", "Whatever Windows says", "sun"),
        appearance("dark", "Dark mode", "Whatever Windows says", "moon"),
        appearance("system", "Follow Windows for light and dark", "Light when it is", "sun"),
        ...accents.map(accent),
        movement("on", "Show movement", "Whatever Windows says"),
        movement("off", "Keep still", "Whatever Windows says"),
        movement("system", "Follow Windows for movement", "Move when its animations are on"),
    ];
    return actions.map((action) => ({ id: action.name, kind: "Editor", ...action }));
}

function seekOut() {
    if (!wanted.left) turn("left");
    find(true);
}

const assetOffer = (asset) => ({ name: asset.name, picture: still(asset, { shape: 1 }), kind: titled(sort(asset).one), passing: true, focuses: true, run: () => reveal(asset) });

// What was run last, newest first. Going somewhere isn't worth keeping, and doing something is.
const ran = [];
function remember(offer) {
    if (offer.passing) return;
    const before = ran.findIndex((other) => other.id === offer.id);
    if (before >= 0) ran.splice(before, 1);
    ran.unshift({ ...offer, html: offer.full ?? offer.html, side: "" });
    ran.length = Math.min(ran.length, 3);
}

// What is useful for whatever is selected.
function nearby() {
    if (taken) return [{ ...assetOffer(taken), name: "Show it in the shelf", kind: "" }, ...users(taken).slice(0, 3).map((object) => ({ ...objectOffer(object), about: "uses it", kind: "" }))];
    if (!chosen) return [];
    return [
        ...paths(chosen).slice(0, 3).map((path) => ({ ...valueOffer(chosen, path), picture: icon(glyph(chosen)) })),
        { passing: true, name: `Focus on ${chosen.name}`, picture: icon("crosshair"), keys: ["F"], run: focus },
        hiding(chosen),
    ];
}

const everything = {
    chip: "",
    hint: "Run a command",
    list(typed) {
        const grouped = (group, offers) => offers.map((offer) => ({ ...offer, group }));
        if (!typed) return [...grouped((chosen ?? taken)?.name, nearby()), ...grouped("Last run", ran), ...grouped("Commands", commandOffers()), ...grouped("Editor", actionOffers())];

        const all = sift(typed, [...commandOffers().map((command) => ({ ...command, kind: "Command" })), ...actionOffers(), ...objects.map(objectOffer), ...assets.map(assetOffer)]);
        // Whoever types an object's whole name may be after one of its values.
        const whole = objects.find((object) => object.name.toLowerCase() === typed.toLowerCase());
        const values = whole ? paths(whole).slice(0, 3).map((path) => ({ ...valueOffer(whole, path), about: `on ${whole.name}`, picture: icon(glyph(whole)) })) : [];
        const sure = all.filter((offer) => offer.rank < 1);
        return [...sure, ...values, ...readings(typed).map((offer) => (offer.full ? wholly(offer) : offer)), ...all.filter((offer) => offer.rank >= 1)].slice(0, 40);
    },
};
