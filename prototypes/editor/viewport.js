// Draws on the game's picture and lets a click on it select: a quiet outline round what each maker is working on, the selected
// object's outline with its arrows, and the names that go with them. Everything is placed in the picture's own 1600 by 900.

const view = document.getElementById("view");

const homes = new Map(objects.map((object) => [object, object.values["transform.position"]]));
// The makers whose change has just landed. Their outlines are bright until they settle.
const lit = new Set();
// How many of the picture's pixels one pixel of the screen covers, so lines keep their weight whatever size the view is.
let unit = 1;

// Where a point of the picture belongs once its object has moved from where it stood when the picture was taken. The point is
// taken out into the room, moved as the object was, and seen by the camera again.
function carried(object) {
    const home = homes.get(object);
    const here = object.values["transform.position"];
    if (same(home, here)) return (point) => point;
    const forward = Math.max(0.3, camera.see(home)[2]);
    return (point) => camera.project(camera.unproject(point, forward).map((part, axis) => part + here[axis] - home[axis]));
}

// An object's outline as lists of points. A light has no shape in the picture, so it gets a ring where it stands.
function shapes(object) {
    const carry = carried(object);
    return (object.outline ?? []).map((shape) => shape.flatMap((x, index) => (index % 2 ? [] : [carry([x, shape[index + 1]])])));
}

function outline(object, look, more = "") {
    if (object.light) {
        const [x, y] = carried(object)(object.light);
        return `<circle class="${look}" ${more} cx="${x}" cy="${y}" r="${24 * unit}"/>`;
    }
    return shapes(object).map((shape) => `<polygon class="${look}" ${more} points="${shape.map((point) => point.map((part) => part.toFixed(1)).join(",")).join(" ")}"/>`).join("");
}

// The middle of an object in the picture and the top left corner of the box round it, or nothing if it isn't in the picture.
function seat(object) {
    if (object.light) {
        const [x, y] = carried(object)(object.light);
        return { middle: [x, y], corner: [x - 24 * unit, y - 24 * unit] };
    }
    const points = shapes(object).flat();
    if (!points.length) return;
    const across = points.map((point) => point[0]);
    const down = points.map((point) => point[1]);
    return { middle: [(Math.min(...across) + Math.max(...across)) / 2, (Math.min(...down) + Math.max(...down)) / 2], corner: [Math.min(...across), Math.min(...down)] };
}

function arrows([x, y]) {
    // The x arrow points away from where the room's crosswise lines meet, and the z arrow toward where its long lines do.
    const toward = ([left, top], way) => [(left - x) * way, (top - y) * way].map((part) => part / Math.hypot(left - x, top - y));
    const axes = { x: [...toward(camera.vanishing.x, -1), 88], y: [0, -1, 88], z: [...toward(camera.vanishing.z, 1), 66] };

    return Object.entries(axes).map(([axis, [across, down, long]]) => {
        const along = (far, aside = 0) => [x + (across * far - down * aside) * unit, y + (down * far + across * aside) * unit];
        const shaft = `x1="${along(10)[0]}" y1="${along(10)[1]}" x2="${along(long - 12)[0]}" y2="${along(long - 12)[1]}"`;
        const head = [along(long), along(long - 14, 5), along(long - 14, -5)].join(" ");
        return `<g class="axis ${axis}"><line class="under" ${shaft}/><polygon class="under" points="${head}"/><line ${shaft}/><polygon points="${head}"/></g>`;
    }).join("");
}

// `draw` makes the selected object's outline draw itself, for the moment it is selected.
function marks(draw) {
    const at = ([x, y]) => `left: ${x / 16}%; top: ${y / 9}%`;
    const pictured = objects.filter((object) => object.outline || object.light);
    const hits = pictured.map((object) => `<g class="hit" data-id="${object.id}">${outline(object, "grab")}${outline(object, "glow")}</g>`);

    // What each other maker is working on, where that is in the picture and isn't the selected object.
    const others = makers
        .filter((maker) => maker.name !== "You" && maker.on !== chosen?.name)
        .map((maker) => ({ maker, object: pictured.find((object) => object.name === maker.on) }))
        .filter((work) => work.object);
    const theirs = others.map((work) => `<g class="theirs ${tone(work.maker.name)} ${lit.has(work.maker.name) ? "lit" : ""}">${outline(work.object, "under")}${outline(work.object, "line")}</g>`);
    const tags = others.map((work) => `<span class="tag ${tone(work.maker.name)} ${lit.has(work.maker.name) ? "lit" : ""}" style="${at(seat(work.object).corner)}">${dot(work.maker.name)}${work.maker.name}</span>`);

    const place = chosen && seat(chosen);
    let mine = "";
    let label = "";
    if (place) {
        const [x, y] = place.middle;
        const here = makers.filter((maker) => maker.on === chosen.name && maker.name !== "You");
        const lumens = chosen.light ? `<span>${figure(chosen.values["light.lumens"])} lm</span>` : "";
        mine = `<g class="mine ${draw ? "draw" : ""}">${outline(chosen, "under", 'pathLength="1"')}${outline(chosen, "line", 'pathLength="1"')}${arrows(place.middle)}<circle class="origin" cx="${x}" cy="${y}" r="${4.5 * unit}"/></g>`;
        label = `<div class="glass label ${draw ? "draw" : ""}" style="${at([x + 100 * unit, y])}">${icon(glyph(chosen))}${chosen.name}${lumens}${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}</div>`;
    }

    document.getElementById("marks").innerHTML = hits.join("") + theirs.join("") + mine;
    document.getElementById("tags").innerHTML = tags.join("") + label;
}

// A maker's outline brightens when their change lands, then settles back.
function flash(maker) {
    lit.add(maker);
    setTimeout(() => {
        lit.delete(maker);
        marks();
    }, 1800);
}

view.addEventListener("click", (event) => {
    const hit = event.target.closest(".hit");
    if (hit) select(objects.find((object) => object.id === hit.dataset.id));
    else if (event.target.closest(".picture")) select(null);
});

const sized = new ResizeObserver(([entry]) => {
    unit = 1600 / entry.contentRect.width;
    document.querySelector(".picture").style.setProperty("--unit", unit);
    marks();
});

// The game view says whose eyes it is looking through.
const eyes = objects.find((object) => object.kind === "camera");
document.getElementById("through").innerHTML = `${icon("video")}${eyes.name}<span>${eyes.values["camera.view"]}°</span>`;
