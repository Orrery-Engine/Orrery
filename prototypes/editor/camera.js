// The camera that took the picture, recovered from the picture. The room's straight lines run toward two points, and those give
// the way the camera faced and how wide it saw. With it a point of the picture can be turned into a place in the room and back.
// Places are in metres, x right, y up and z away, with the camera standing over the origin.

const camera = {
    place: [0, 1.62, 0],
    // How far away one of the picture's pixels would have to be to be one pixel wide.
    lens: 806,
    centre: [800, 450],
    // The room's x, y and z as the camera sees them: right, down and forward.
    axes: [[0.9295, 0.0263, -0.3679], [-0.0046, -0.9965, -0.083], [0.3688, -0.0788, 0.9262]],
    // Where lines that run along x and along z meet in the picture.
    vanishing: { x: [-1268, 393], z: [1121, 381] },

    // A place as the camera sees it.
    see(place) {
        return [0, 1, 2].map((part) => camera.axes.reduce((sum, axis, index) => sum + axis[part] * (place[index] - camera.place[index]), 0));
    },

    // Where a place appears in the picture.
    project(place) {
        const [right, down, deep] = camera.see(place);
        // A place beside or behind the camera has no point of its own, so it's put far off to its side.
        const forward = Math.max(0.05, deep);
        return [camera.centre[0] + (right / forward) * camera.lens, camera.centre[1] + (down / forward) * camera.lens];
    },

    // The place that appears at a point of the picture, that many metres in front of the camera.
    unproject([x, y], forward) {
        const seen = [((x - camera.centre[0]) / camera.lens) * forward, ((y - camera.centre[1]) / camera.lens) * forward, forward];
        return camera.axes.map((axis, index) => camera.place[index] + axis[0] * seen[0] + axis[1] * seen[1] + axis[2] * seen[2]);
    },
};
