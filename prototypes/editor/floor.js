// The grid on the floor, in both views. The scene view rules its own from `floorGrid.at`. In the game's view the lines are worked
// out from the camera that took the picture, and whatever stands on the floor in the picture is cut out of them.

const floorGrid = {
    on: false,
    // How much of it can be seen, from 0 to 1, on its way in or out.
    at: 0,

    turn(on = !floorGrid.on) {
        floorGrid.on = on;
        document.getElementById("grid").setAttribute("aria-pressed", on);
        ruled.classList.toggle("on", on);
        const from = floorGrid.at;
        const start = performance.now();
        requestAnimationFrame(function fade(time) {
            if (floorGrid.on !== on) return;
            floorGrid.at = calm.matches ? Number(on) : blend(from, Number(on), smooth(0, 220, time - start));
            if (floorGrid.at !== Number(on)) requestAnimationFrame(fade);
        });
    },
};

const ruled = document.getElementById("ruled");

function rule() {
    // The floor of the picture's room, in metres, from a little in front of the camera to the far wall.
    const [left, right, near, end] = [-3.24, 1.53, 0.5, 6.01];
    const lines = [];
    const line = (from, to, strong) => {
        const steps = Math.ceil(Math.hypot(...minus(to, from)) / 0.5);
        for (let step = 0; step < steps; step++) {
            const [one, other] = [step, step + 1].map((part) => plus(from, minus(to, from), part / steps));
            if (![one, other].every(gameSight.sees)) continue;
            const clear = (strong ? 0.55 : 0.2) * Math.exp(-camera.see(one)[2] * 0.14);
            lines.push(`<path d="M${lined([camera.project(one)])}L${lined([camera.project(other)])}" opacity="${clear.toFixed(3)}"/>`);
        }
    };
    for (let x = -3; x <= right; x += 0.5) line([x, 0, near], [x, 0, end], Number.isInteger(x));
    for (let z = near; z <= end; z += 0.5) line([left, 0, z], [right, 0, z], Number.isInteger(z));

    const standing = [...cutouts[0].shapes, ...["Table", "Sheet", "Candles", "Floor candles", "Ribbon"].flatMap(traced)];
    ruled.innerHTML = `<mask id="standing" maskUnits="userSpaceOnUse" x="0" y="0" width="1600" height="900"><rect width="1600" height="900" fill="#fff"/>${standing.map((shape) => `<polygon points="${shape.join(" ")}" fill="#000"/>`).join("")}</mask><g mask="url(#standing)">${lines.join("")}</g>`;
}

document.getElementById("grid").addEventListener("click", () => floorGrid.turn());
