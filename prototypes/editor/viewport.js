// Draws on the game's picture: an outline round what each maker is working on, the selected object's mark with its arrows,
// and the names that go with them. Everything is placed in the picture's own 1600 by 900.

// Where the room's floor and ceiling lines meet in the picture, so the z arrow points into the room.
const vanishing = [830, 420];

// Each shape twice, a dark line under a coloured one.
const traced = (object, tone) => object.outline.map((shape) => `<polygon class="under" points="${shape.join(" ")}"/><polygon class="outline ${tone}" points="${shape.join(" ")}"/>`).join("");

// The top left corner of an object's outline, where its maker's tag hangs.
function corner(object) {
    const flat = object.outline.flat();
    return [Math.min(...flat.filter((_, index) => index % 2 === 0)), Math.min(...flat.filter((_, index) => index % 2 === 1))];
}

function arrows([x, y]) {
    const depth = Math.hypot(vanishing[0] - x, vanishing[1] - y);
    const axes = { x: [1, 0.03, 88], y: [0, -1, 88], z: [(vanishing[0] - x) / depth, (vanishing[1] - y) / depth, 66] };

    return Object.entries(axes).map(([axis, [across, down, long]]) => {
        const along = (far, aside = 0) => [x + across * far - down * aside, y + down * far + across * aside];
        const shaft = `x1="${along(10)[0]}" y1="${along(10)[1]}" x2="${along(long - 12)[0]}" y2="${along(long - 12)[1]}"`;
        const head = [along(long), along(long - 14, 5), along(long - 14, -5)].join(" ");
        return `<g class="axis ${axis}"><line class="under" ${shaft}/><polygon class="under" points="${head}"/><line ${shaft}/><polygon points="${head}"/></g>`;
    }).join("");
}

function marks() {
    // What each other maker is working on, where that has a shape in the picture and is not the selected object.
    const others = makers
        .filter((maker) => maker.name !== "You" && maker.on !== chosen.name)
        .map((maker) => ({ maker, object: objects.find((object) => object.name === maker.on) }))
        .filter((work) => work.object.outline);
    const at = (x, y) => `left: ${x / 16}%; top: ${y / 9}%`;

    // A light has no shape in the picture, so it is marked with a ring where it stands.
    const centre = chosen.light;
    const ring = `<circle class="under" cx="${centre[0]}" cy="${centre[1]}" r="24"/><circle class="outline chosen" cx="${centre[0]}" cy="${centre[1]}" r="24"/>`;

    document.getElementById("marks").innerHTML = others.map((work) => traced(work.object, work.maker.name.toLowerCase())).join("") + ring + arrows(centre) + `<circle class="origin" cx="${centre[0]}" cy="${centre[1]}" r="4.5"/>`;

    const here = makers.filter((maker) => maker.on === chosen.name && maker.name !== "You");
    const label = `<div class="glass label" style="${at(centre[0] + 100, centre[1] - 14)}">${icon(glyph(chosen))}${chosen.name}<span>${chosen.values["light.lumens"]} lm</span>${here.map((maker) => dot(maker.name, `${maker.name} is working on this`)).join("")}</div>`;
    const tags = others.map((work) => `<span class="tag ${work.maker.name.toLowerCase()}" style="${at(...corner(work.object))}">${work.maker.name}</span>`);
    document.getElementById("tags").innerHTML = tags.join("") + label;
}

// The game view says whose eyes it is looking through.
const eyes = objects.find((object) => object.kind === "camera");
document.getElementById("through").innerHTML = `${icon("video")}${eyes.name}<span>${eyes.values["camera.view"]}°</span>`;

marks();
