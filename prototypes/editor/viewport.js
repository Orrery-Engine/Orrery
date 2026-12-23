// The game's picture with its outlines and arrows, and the plan of the same room from above.

const picture = { file: "front-room.png", width: 1600, height: 900 };
// Where the floor and ceiling lines of the picture meet, so the z arrow points into the room.
const vanishing = [830, 420];

const points = (outline) => outline.map((shape) => `<polygon points="${shape.join(" ")}"/>`).join("");

function bounds(thing) {
    if (thing.light) return { left: thing.light[0] - 95, top: thing.light[1] - 95, right: thing.light[0] + 95, bottom: thing.light[1] + 95 };
    const flat = thing.outline.flat();
    const across = flat.filter((_, index) => index % 2 === 0);
    const down = flat.filter((_, index) => index % 2 === 1);
    return { left: Math.min(...across), top: Math.min(...down), right: Math.max(...across), bottom: Math.max(...down) };
}

// The part of the picture that fills a pane of this shape. It leans left, since the right of the room is dark,
// and moves only when the selected object would be cut off.
function crop(width, height, thing) {
    const shape = width / height;
    let wide = Math.min(picture.width, picture.height * shape);
    const top = (picture.height - wide / shape) * 0.8;
    const lean = (picture.width - wide) * 0.15;
    if (!thing) return { left: lean, top, wide };

    const box = bounds(thing);
    if (!state.focus) return { left: Math.min(box.left, Math.max(lean, Math.min(box.right + 24, picture.width) - wide)), top, wide };

    wide = Math.min(wide, Math.max(320, (box.right - box.left) * 1.7, (box.bottom - box.top) * 1.7 * shape));
    const inside = (value, most) => Math.max(0, Math.min(most, value));
    return { left: inside((box.left + box.right) / 2 - wide / 2, picture.width - wide), top: inside((box.top + box.bottom) / 2 - wide / shape / 2, picture.height - wide / shape), wide };
}

function gizmo([x, y], unit) {
    const depth = Math.hypot(vanishing[0] - x, vanishing[1] - y) || 1;
    const axes = { x: [1, 0.04], y: [0, -1], z: [((vanishing[0] - x) / depth) * 0.7, ((vanishing[1] - y) / depth) * 0.7] };
    const long = 78 * unit;

    if (state.tool === "rotate") {
        const ring = (across, down, turn) => `<ellipse cx="${x}" cy="${y}" rx="${across * long}" ry="${down * long}" transform="rotate(${turn} ${x} ${y})"/>`;
        return `<g class="gizmo">${ring(0.9, 0.28, 0)}${ring(0.28, 0.9, 0)}${ring(0.9, 0.9, 0)}</g>`;
    }
    const end = 5 * unit;
    const arms = Object.entries(axes).map(([name, [right, down]]) => {
        const [tipX, tipY] = [x + right * long, y + down * long];
        const turn = (Math.atan2(down, right) * 180) / Math.PI;
        const head = state.tool === "scale" ? `<rect x="${-end}" y="${-end}" width="${end * 2}" height="${end * 2}"/>` : `<path d="M${end * 2.4} 0L${-end} ${end}V${-end}Z"/>`;
        return `<line x1="${x}" y1="${y}" x2="${tipX}" y2="${tipY}"/><g transform="translate(${tipX} ${tipY}) rotate(${turn})">${head}</g><text x="${tipX + right * 20 * unit}" y="${tipY + down * 20 * unit + 4 * unit}" font-size="${13 * unit}">${name}</text>`;
    });
    return `<g class="gizmo">${arms.join("")}</g>`;
}

function renderGame() {
    const pane = find(".pane.game");
    const width = pane.offsetWidth;
    const height = pane.offsetHeight;
    if (!width || !height) return;

    const thing = object(state.selected);
    const seen = Boolean(thing.outline || thing.light);
    const part = crop(width, height, seen && thing);
    const unit = part.wide / width;
    const visible = objects.filter((each) => each.outline || each.light);

    const targets = visible.map((each) => {
        const shape = each.light ? `<circle cx="${each.light[0]}" cy="${each.light[1]}" r="34"/>` : points(each.outline);
        return `<g class="target" data-select="${each.name}"><title>${each.name}</title>${shape}</g>`;
    });
    const marker = ([x, y], reach) => `<circle class="dot" cx="${x}" cy="${y}" r="${6 * unit}"/>${reach ? `<circle cx="${x}" cy="${y}" r="95"/>` : ""}`;
    const shape = (each) => (each.light ? marker(each.light, true) : points(each.outline));

    let marks = visible.filter((each) => each.light && each !== thing).map((each) => `<g class="lamp">${marker(each.light)}</g>`).join("");
    if (state.touch && state.touch.on !== state.selected) {
        const touched = object(state.touch.on);
        if (touched.outline || touched.light) marks += `<g class="outline touched">${shape(touched)}</g>`;
    }
    if (seen) marks += `<g class="outline under">${shape(thing)}</g><g class="outline">${shape(thing)}</g>`;
    if (seen && state.tool !== "select") {
        const box = bounds(thing);
        marks += gizmo(thing.light ?? [(box.left + box.right) / 2, (box.top + box.bottom) / 2], unit);
    }

    const svg = pane.querySelector("svg");
    svg.setAttribute("viewBox", `${part.left} ${part.top} ${part.wide} ${height * unit}`);
    svg.innerHTML = `<image href="${picture.file}" width="${picture.width}" height="${picture.height}"/>${targets.join("")}<g class="marks">${marks}</g>`;

    const arrows = state.tool === "select" ? 0 : 104;
    const label = (tag, thing, text, clear) => {
        const box = bounds(thing);
        const middle = ((Math.max(box.left, part.left) + Math.min(box.right, part.left + part.wide)) / 2 - part.left) / unit;
        tag.innerHTML = text;
        tag.hidden = false;
        tag.style.left = `${Math.max(8, Math.min(width - tag.offsetWidth - 8, middle - tag.offsetWidth / 2))}px`;
        const above = Math.min(box.top, (thing.light?.[1] ?? (box.top + box.bottom) / 2) - clear * unit);
        tag.style.top = `${Math.max(8, (above - part.top) / unit - tag.offsetHeight - 10)}px`;
    };
    const [tag, touch] = pane.querySelectorAll(".tag");
    const lumens = thing.values["light.lumens"];
    tag.hidden = touch.hidden = true;
    if (seen) label(tag, thing, `<b>${thing.name}</b>${lumens === undefined ? "" : ` <span>${lumens} lumens</span>`}`, arrows);
    const touched = state.touch && state.touch.on !== state.selected && object(state.touch.on);
    if (touched && (touched.outline || touched.light)) label(touch, touched, `${state.touch.maker} changed ${touched.name}`, 0);

    const under = objects.slice(objects.indexOf(thing) + 1).findIndex((each) => each.depth <= thing.depth);
    const inside = under < 0 ? objects.length - objects.indexOf(thing) - 1 : under;
    pane.querySelector(".unseen").textContent = seen ? "" : thing.kind === "group" ? `${thing.name} has no shape of its own. It holds ${inside} objects.` : `${thing.name} is outside this view.`;
}

function renderPlan() {
    const pane = find(".pane.plan");
    if (!pane.offsetWidth) return;
    const lines = [];
    for (let metre = -14; metre <= 14; metre++) lines.push(`M${metre} -12V6M-14 ${metre}H14`);
    const flat = objects.filter((each) => each.plan).map((each) => {
        const [left, near, right, far] = each.plan;
        const [x, z] = each.label ?? [right + 0.07, far - 0.13];
        const label = `<text x="${x}" y="${-z}">${each.name}</text>`;
        return `<g class="shape ${each.name === state.selected ? "current" : ""}" data-select="${each.name}"><rect x="${left}" y="${-far}" width="${right - left}" height="${far - near}"/>${label}</g>`;
    });
    const [x, , z] = object("Lamp").values["transform.position"];
    const lamp = `<g class="shape ${state.selected === "Lamp" ? "current" : ""}" data-select="Lamp"><circle cx="${x}" cy="${-z}" r=".75"/><circle class="dot" cx="${x}" cy="${-z}" r=".06"/><text x="${x + 0.12}" y="${-z + 0.05}">Lamp</text></g>`;
    const camera = `<g class="shape ${state.selected === "Camera" ? "current" : ""}" data-select="Camera"><path d="M.2 -.3L-1.9 -2.7M.2 -.3L2.3 -2.7"/><path d="M.2 -.3L.05 -.08H.35Z"/><text x=".45" y="-.1">Camera</text></g>`;
    const svg = pane.querySelector("svg");
    svg.setAttribute("viewBox", "-3 -5.5 6 5.9");
    svg.innerHTML = `<path class="grid" d="${lines.join("")}"/><path class="walls" d="M-2.2 -1V0H2.4V-4.9H.65M-.45 -4.9H-2.2V-3.5"/>${flat.join("")}${camera}${lamp}<g class="ruler"><path d="M-2.2 .22H-1.2M-2.2 .17V.27M-1.2 .17V.27"/><text x="-1.1" y=".27">1 metre</text></g>`;
}
