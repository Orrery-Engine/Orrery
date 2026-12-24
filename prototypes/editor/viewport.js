// Draws on the game's picture and lets a click on it select: a quiet outline round what each maker is working on, the selected
// object's outline with its handles, and the names that go with them. Everything is placed in the picture's own 1600 by 900.

const view = document.getElementById("view");

// The makers whose change has just landed, with when it did. Their outlines are bright until they settle.
const lit = new Map();
// How many of the picture's pixels one pixel of the screen covers, so lines keep their weight whatever size the view is.
let unit = 1;
// How far the picture's left edge is from the view's, and how wide the view is, in screen pixels.
const shows = { left: 0, wide: 1600 };

// Where the camera's line through a point of the picture meets the floor.
function floored(point) {
    const way = minus(camera.unproject(point, 1), camera.place);
    return plus(camera.place, way, -camera.place[1] / way[1]);
}

// A point of the picture as a place in the room, on the object it belongs to. What lies on the floor is laid on it, and the rest
// stands as far from the camera as the object does.
function lifted(object) {
    if (object.flat) return floored;
    const forward = object.name === "Lamp" ? camera.see(hearth)[2] : Math.max(0.3, camera.see(homes.get(object)["transform.position"])[2]);
    return (point) => camera.unproject(point, forward);
}

// Whether the game view has somewhere to put an object's marks.
const pictured = (object) => object.outline || object.light || object.made;
const centred = (points) => [0, 1].map((part) => (Math.min(...points.map((point) => point[part])) + Math.max(...points.map((point) => point[part]))) / 2);
const pairs = (shape) => shape.flatMap((x, index) => (index % 2 ? [] : [[x, shape[index + 1]]]));

// How the game's view turns places into points and back, for the handles.
const footings = new Map();
const gameSight = {
    pane: view.querySelector(".pane.game"),
    svg: document.getElementById("marks"),
    names: document.getElementById("tags"),
    unit: () => unit,
    eye: () => camera.place,
    project: camera.project,
    sees: (place) => camera.see(place)[2] > 0.1,
    pixel: (place) => (Math.max(0.1, camera.see(place)[2]) / camera.lens) * unit,

    // Where an object's own point was when the picture was taken. One that has been made since starts where what holds it was, or
    // on the clear floor beside the table.
    footing(object) {
        if (footings.has(object)) return footings.get(object);
        const holder = above(object);
        let place = homes.get(object)["transform.position"];
        if (object.light) place = lifted(object)(object.light);
        else if (object.outline) place = lifted(object)(centred(object.outline.flatMap(pairs)));
        else if (object.made) place = holder && pictured(holder) ? gameSight.footing(holder) : floored([470, 815]);
        footings.set(object, place);
        return place;
    },
    where: (object) => stood(stance(object, gameSight.footing), gameSight.footing(object)),

    ray(event) {
        const box = document.querySelector(".picture").getBoundingClientRect();
        const point = [((event.clientX - box.left) / box.width) * 1600, ((event.clientY - box.top) / box.height) * 900];
        return { from: camera.place, way: normal(minus(camera.unproject(point, 1), camera.place)) };
    },
};

// An object's outline as lists of points, carried to where it is now. An object that hasn't moved keeps its points as they were traced.
function shapes(object) {
    const now = stance(object, gameSight.footing);
    const lift = lifted(object);
    const carry = now === unmoved ? (point) => point : (point) => camera.project(stood(now, lift(point)));
    return (object.outline ?? []).map((shape) => pairs(shape).map(carry));
}

// A light has no shape in the picture and a made object has none yet, so each gets a ring where it stands.
function outline(object, look, more = "") {
    if (object.outline) return shapes(object).map((shape) => `<polygon class="${look}" ${more} points="${lined(shape)}"/>`).join("");
    const [x, y] = camera.project(gameSight.where(object));
    return `<circle class="${look}" ${more} cx="${x}" cy="${y}" r="${(object.light ? 24 : 12) * unit}"/>`;
}

// The top left corner of the box round an object in the picture.
function corner(object) {
    const points = shapes(object).flat();
    if (points.length) return [0, 1].map((part) => Math.min(...points.map((point) => point[part])));
    return camera.project(gameSight.where(object)).map((part) => part - 24 * unit);
}

// Whoever else is at work on something, and whether their change has only now landed.
const others = () => makers
    .filter((maker) => maker.name !== "You" && maker.on !== chosen?.name)
    .map((maker) => ({ maker, object: objects.find((object) => object.name === maker.on), look: `${tone(maker.name)} ${lit.has(maker.name) ? "lit" : ""}` }))
    .filter((work) => work.object && !hidden(work.object));

const nameTag = (work, place) => `<span class="tag ${work.look}" style="${place}">${dot(work.maker.name)}${work.maker.name}</span>`;

// The selected object's name beside it, with a light's strength, or the value a handle is changing. It goes on the left or
// underneath when the view ends too soon on the right. `x` is where the object is across the view, in screen pixels.
function nameLabel(object, draw, x, wide, place) {
    const here = makers.filter((maker) => maker.on === object.name && maker.name !== "You");
    const lumens = object.values["light.lumens"] === undefined ? "" : `<span>${figure(object.values["light.lumens"])} lm</span>`;
    // About how wide the label is: a little for each letter, and what's round them.
    const long = 40 + 7.5 * object.name.length + (lumens || grip ? 54 : 0) + 14 * here.length;
    let off = [104, 0];
    if (x + 104 + long > wide) off = x - 36 - long > 0 ? [-36 - long, 0] : [limit(x - long / 2, 8, Math.max(8, wide - long - 8)) - x, 44];
    return `<div class="glass label ${draw ? "draw" : ""}" style="${place(...off)}">${icon(locked(object) ? "lock" : glyph(object))}${object.name}${grip ? reading(object) : lumens}${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}</div>`;
}

// `draw` makes the selected object's outline draw itself, for the moment it is selected. `fresh` does the same for a new tool's handles.
function marks(draw, fresh) {
    const at = ([x, y]) => `left: ${x / 16}%; top: ${y / 9}%`;
    const hits = objects.filter((object) => pictured(object) && !hidden(object) && !locked(object)).map((object) => `<g class="hit" data-id="${object.id}">${outline(object, "grab")}${outline(object, "glow")}</g>`);
    const works = others().filter((work) => pictured(work.object));
    const theirs = works.map((work) => `<g class="theirs ${work.look}">${outline(work.object, "under")}${outline(work.object, "line")}</g>`);

    let mine = "";
    let label = "";
    if (chosen && pictured(chosen) && !hidden(chosen) && gameSight.sees(gameSight.where(chosen))) {
        const [x, y] = camera.project(gameSight.where(chosen));
        mine = `<g class="mine ${draw ? "draw" : ""}">${outline(chosen, "under", 'pathLength="1"')}${outline(chosen, "line", 'pathLength="1"')}${handles(gameSight, chosen, fresh)}</g>`;
        label = nameLabel(chosen, draw, x / unit + shows.left, shows.wide, (across, down) => at([x + across * unit, y + down * unit]));
    }

    gameSight.svg.innerHTML = hits.join("") + theirs.join("") + mine;
    gameSight.names.innerHTML = works.map((work) => nameTag(work, at(corner(work.object)))).join("") + label;
    sceneMarks(draw, fresh);

    through.setAttribute("aria-pressed", chosen === eyes);
    through.querySelector("span").textContent = `${figure(eyes.values["camera.view"])}°`;
}

// A maker's outline brightens when their change lands, then settles back.
const settling = 1800;
function flash(maker) {
    lit.set(maker, performance.now());
    setTimeout(() => {
        lit.delete(maker);
        marks();
    }, settling);
}

view.addEventListener("click", (event) => {
    const hit = event.target.closest(".hit");
    if (hit) select(picked(hit));
    else if (event.target.closest(".picture")) select(null);
});

view.addEventListener("pointerdown", (press) => {
    // Whatever is still being typed is finished first.
    if (document.activeElement.matches("input")) document.activeElement.blur();
    const handle = press.button === 0 && press.target.closest(".handle");
    if (handle) grab(press, handle.closest(".pane") === gameSight.pane ? gameSight : sceneSight, handle);
});

// Watches the picture and the view it's in, which can each change without the other.
const sized = new ResizeObserver(() => {
    const picture = document.querySelector(".picture");
    unit = 1600 / picture.clientWidth;
    Object.assign(shows, { left: picture.offsetLeft, wide: gameSight.pane.clientWidth });
    picture.style.setProperty("--unit", unit);
    marks();
});

// The game view says whose eyes it is looking through, and leads to them.
const eyes = objects.find((object) => object.kind === "camera");
const through = document.getElementById("through");
through.innerHTML = `${icon("video-camera")}${eyes.name}<span></span>`;
through.addEventListener("click", () => select(eyes));

// Brings the selected object forward in whichever view is showing. The game's own camera isn't the editor's to move, so there the
// picture leans in toward the object and goes back.
const lean = { closer: 1.35, there: 620, stay: 900, back: 760 };
function focus() {
    if (views.chosen !== "game") return bringForward(chosen);
    if (!chosen) return tell("Nothing is selected.");
    if (!pictured(chosen)) return tell(`${chosen.name} isn't in the game view.`);

    const picture = document.querySelector(".picture");
    for (const movement of picture.getAnimations()) movement.cancel();
    const [x, y] = camera.project(gameSight.where(chosen));
    const near = { transform: `scale(${lean.closer})`, transformOrigin: `${x / 16}% ${y / 9}%` };
    const far = { ...near, transform: "scale(1)" };
    const whole = lean.there + lean.stay + lean.back;
    const ease = "cubic-bezier(0.45, 0, 0.2, 1)";
    const slow = [{ ...far, easing: ease }, { ...near, offset: lean.there / whole }, { ...near, offset: (lean.there + lean.stay) / whole, easing: ease }, far];
    // With movement off it cuts there and back.
    picture.animate(calm.matches ? [near, near] : slow, whole);
}
