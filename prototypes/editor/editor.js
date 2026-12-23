// Draws the panels from what scene.js holds. Nothing here changes the scene yet.

const chosen = objects.find((object) => object.name === "Lamp");

const clock = (time) => [time / 3600, (time / 60) % 60, time % 60].map((part) => String(Math.floor(part)).padStart(2, "0")).join(":");

// At most two decimal places, with a real minus sign, which is as wide as a digit and keeps columns straight.
const figure = (value) => String(Number(value.toFixed(2))).replace("-", "−");

// "openAngle" reads as "Open angle".
const words = (name) => name.replace(/[A-Z]/g, (letter) => " " + letter.toLowerCase()).replace(/^./, (letter) => letter.toUpperCase());

const paint = (colour) => `rgb(${colour.map((part) => Math.round(part * 255)).join(" ")})`;
const hex = (colour) => colour.map((part) => Math.round(part * 255).toString(16).padStart(2, "0")).join("").toUpperCase();

const kinds = { group: "boxes", mesh: "box", camera: "video", light: "lightbulb" };
const glyph = (object) => (object.values["light.kind"] === "sun" ? "sun" : kinds[object.kind]);

// A maker's name is also the class that carries their colour.
const dot = (maker, why = "") => `<span class="dot ${maker.toLowerCase()}" title="${why}"></span>`;

const latest = (object, path) => changes.findLast((change) => change.on === object.name && change.path === path);

// A value as a person reads it, in the inspector's notes and in the makers' feed.
function shown(path, value) {
    if (path.endsWith("colour")) return `<span class="swatch" style="--paint: ${paint(value)}" title="${hex(value)}"></span>`;
    if (Array.isArray(value)) return value.map(figure).join(", ");
    if (typeof value === "number") return figure(value);
    if (typeof value === "boolean") return value ? "on" : "off";
    return value || "none";
}

function tree() {
    document.getElementById("count").textContent = objects.length;
    document.getElementById("tree").innerHTML = objects.map((object, index) => {
        const parent = objects[index + 1]?.depth > object.depth;
        const here = makers.filter((maker) => maker.on === object.name && maker.name !== "You");
        return `<li class="row" role="treeitem" tabindex="0" aria-selected="${object === chosen}" style="--depth: ${object.depth}">
            <span class="twist">${parent ? icon("chevron-down", 12) : ""}</span>
            ${icon(glyph(object))}
            <span class="name">${object.name}</span>
            <span class="care"><button title="Hide">${icon("eye", 14)}</button><button title="Lock">${icon("lock-open", 14)}</button></span>
            ${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}
        </li>`;
    }).join("");
}

function control(path, field, value) {
    const degrees = field.unit === "degrees" ? "°" : "";
    const number = `<input class="number" value="${field.type === "number" ? figure(value) + degrees : ""}" aria-label="${words(path.split(".")[1])}">`;
    const unit = field.unit && !degrees ? `<span class="unit">${field.unit}</span>` : "";

    if (field.type === "vector") {
        const axes = ["X", "Y", "Z"].map((axis, index) => `<label class="field"><span>${axis}</span><input class="number" value="${figure(value[index])}${degrees}"></label>`);
        return `<div class="trio">${axes.join("")}</div>`;
    }
    if (field.type === "choice") {
        const choices = field.from.map((choice) => `<button role="radio" aria-checked="${choice === value}">${words(choice)}</button>`);
        return `<div class="segments" role="radiogroup">${choices.join("")}</div>`;
    }
    if (field.type === "colour") return `<button class="field colour"><span class="swatch" style="--paint: ${paint(value)}"></span>${hex(value)}</button>`;
    if (field.type === "switch") return `<button class="toggle" role="switch" aria-checked="${value}"></button>`;
    if (field.type === "text") return `<label class="field"><input value="${value}" placeholder="None"></label>`;
    if (!("most" in field)) return `<label class="field">${number}${unit}</label>`;

    const at = ((value - field.least) / (field.most - field.least)) * 100;
    return `<div class="range"><div class="slider" role="slider" tabindex="0" aria-valuenow="${value}" style="--at: ${at}%"><i></i></div><label class="field">${number}${unit}</label></div>`;
}

function inspector(object) {
    // The one value on this object that changed most recently gets a line saying who changed it.
    const fresh = changes.findLast((change) => change.on === object.name && "was" in change);
    const parts = Object.keys(components).filter((component) => Object.keys(object.values).some((path) => path.startsWith(component + ".")));

    const sections = parts.map((component) => {
        const rows = Object.entries(components[component]).map(([name, field]) => {
            const path = `${component}.${name}`;
            const set = latest(object, path);
            let end = set ? dot(set.maker, `${set.maker} set this at ${clock(set.time)}`) : "<span></span>";
            if (path === "transform.scale") end = `<button class="lock" aria-pressed="true" title="Keep the three in proportion">${icon("link-2", 14)}</button>`;
            const note = set && set === fresh ? `<p class="note">${set.maker} set this at ${clock(set.time)}. It was ${shown(path, set.was)}.</p>` : "";
            return `<div class="value"><span>${words(name)}</span>${control(path, field, object.values[path])}${end}</div>${note}`;
        });
        return `<section class="part"><button aria-expanded="true">${words(component)}${icon("chevron-down", 12)}</button>${rows.join("")}</section>`;
    });

    document.getElementById("inspector").innerHTML = `
        <div class="title">
            <span class="kind">${icon(glyph(object), 18)}</span>
            <div><h2>${object.name}</h2><code>${object.id}</code></div>
            <button class="tool" title="Copy the ID">${icon("copy")}</button>
        </div>
        ${sections.join("")}
        <button class="add">${icon("plus", 14)}Add component</button>`;
}

function roster() {
    const others = makers.filter((maker) => maker.name !== "You");
    document.getElementById("presence").innerHTML = `<span class="dots">${others.map((maker) => dot(maker.name)).join("")}</span>${others.length} makers`;
    document.getElementById("roster").innerHTML = makers.map((maker) => `<li>${dot(maker.name)}<span class="name">${maker.name}</span><span class="job">${maker.job}</span><span class="on">${maker.on}</span></li>`).join("");
}

function entry(change) {
    const who = `<b>${change.maker}</b>`;
    const on = `<b>${change.on}</b>`;
    const sentences = {
        "object.set": `${who} set ${on} <code>${change.path}</code>`,
        "object.add": `${who} added <code>${change.path}</code> to ${on}`,
        "object.create": `${who} created ${on}`,
    };

    // When one maker's value replaces another's within a minute, the hub tells the maker who lost.
    const before = changes.findLast((other) => other.on === change.on && other.path === change.path && other.time < change.time);
    const replaced = "was" in change && before && before.maker !== change.maker && change.time - before.time < 60;

    return `<li>
        ${dot(change.maker)}<span class="what">${sentences[change.command]}</span><time>${clock(change.time)}</time>
        ${"was" in change ? `<span class="change"><span class="was">${shown(change.path, change.was)}</span>${icon("arrow-right", 12)}<span>${shown(change.path, change.now)}</span></span>` : ""}
        ${replaced ? `<span class="aside">Replaced ${before.maker}'s ${shown(change.path, before.now)}, and ${before.maker} was told.</span>` : ""}
    </li>`;
}

function shelf() {
    const sorts = { mesh: "box", material: "palette", texture: "image" };
    document.getElementById("assets").innerHTML = assets.map((asset) => {
        const [left, top, width, height] = asset.crop;
        const size = `${(1600 / width) * 100}% ${(900 / height) * 100}%`;
        const place = `${(left / (1600 - width)) * 100}% ${(top / (900 - height)) * 100}%`;
        return `<li title="${words(asset.kind)}, used ${asset.used} times"><div class="thumb" style="background-size: ${size}; background-position: ${place}">${icon(sorts[asset.kind], 14)}</div><span class="name">${asset.name}</span></li>`;
    }).join("");
}

function undo() {
    const verbs = { "object.set": "Set", "object.add": "Add", "object.create": "Create" };
    const mine = changes.findLast((change) => change.maker === "You");
    const name = `Undo ${verbs[mine.command]} ${mine.on} ${mine.path ?? ""}`.trim();
    document.querySelector("#undo span").textContent = name;
    document.getElementById("undo").title = `${name} (Ctrl+Z)`;
}

icons(document);
tree();
inspector(chosen);
roster();
document.getElementById("feed").innerHTML = changes.toReversed().map(entry).join("");
shelf();
undo();
