// How a value reads to a person, and the small pieces of markup every panel shares.

const clock = (time) => [time / 3600, (time / 60) % 60, time % 60].map((part) => String(Math.floor(part)).padStart(2, "0")).join(":");

// At most two decimal places, with a real minus sign, which is as wide as a digit and keeps columns straight.
const figure = (value) => String(Number(value.toFixed(2))).replace("-", "−");

// "openAngle" reads as "Open angle".
const words = (name) => name.replace(/[A-Z]/g, (letter) => " " + letter.toLowerCase()).replace(/^./, (letter) => letter.toUpperCase());

const paint = (colour) => `rgb(${colour.map((part) => Math.round(part * 255)).join(" ")})`;
const hex = (colour) => colour.map((part) => Math.round(part * 255).toString(16).padStart(2, "0")).join("").toUpperCase();

const kinds = { group: "folder-simple", mesh: "cube", camera: "video-camera", light: "lightbulb" };
const glyph = (object) => (object.values["light.kind"] === "sun" ? "sun" : kinds[object.kind]);

// A maker's name is also the class that carries their colour.
const tone = (maker) => maker.toLowerCase();
const dot = (maker, why = "") => `<span class="dot ${tone(maker)}" title="${why}"></span>`;

// Text a person typed goes into markup through this, so a quote or an angle bracket stays a character.
const safe = (text) => String(text).replace(/[&<>"]/g, (mark) => `&#${mark.charCodeAt(0)};`);

const same = (one, other) => JSON.stringify(one) === JSON.stringify(other);

const latest = (object, path) => changes.findLast((change) => change.on === object.name && change.path === path);

// What follows a number, and nothing after any other kind of value.
const suffix = ({ type, unit }) => (type === "number" && { degrees: "°", lm: " lm" }[unit]) || "";

// A value the way a person would type it.
const typable = (path, value) => ({ colour: () => hex(value), switch: () => (value ? "on" : "off") }[schema(path).type]?.() ?? [value].flat().join(" "));

// A value as markup, with its unit.
const said = (path, value) => `${shown(path, value)}${schema(path).type === "colour" ? ` ${hex(value)}` : suffix(schema(path))}`;

// A value as it appears in the inspector's notes and in the makers' feed.
function shown(path, value) {
    if (path.endsWith("colour")) return `<span class="swatch" style="--paint: ${paint(value)}" title="${hex(value)}"></span>`;
    if (Array.isArray(value)) return value.map(figure).join(", ");
    if (typeof value === "number") return figure(value);
    if (typeof value === "boolean") return value ? "on" : "off";
    return value ? safe(value) : "none";
}
