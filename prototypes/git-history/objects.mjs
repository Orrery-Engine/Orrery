// The invented objects the two makers change, and the bytes each one is written as.

// How many objects the level has, all in one folder.
export const objectCount = 200;


// The text of a value: two-space indent, keys sorted, an array on one line.
function text(value, indent) {
    if (Array.isArray(value) || typeof value !== 'object') {
        return Array.isArray(value)
            ? `[${value.map((each) => JSON.stringify(each)).join(', ')}]`
            : JSON.stringify(value);
    }

    const inner = indent + '  ';
    const lines = Object.keys(value)
        .sort()
        .map((key) => `${inner}${JSON.stringify(key)}: ${text(value[key], inner)}`);

    return `{\n${lines.join(',\n')}\n${indent}}`;
}


// An object's file as it goes on disk, with a newline at the end.
export function write(object) {
    return text(object, '') + '\n';
}


// A copy of an object with one property, such as "transform.position", set to a value.
export function change(object, property, value) {
    const copy = structuredClone(object);
    const keys = property.split('.');
    const last = keys.pop();

    let holder = copy;
    for (const key of keys) {
        holder = holder[key];
    }

    holder[last] = value;
    return copy;
}


// Every object in the level at the start, by path. Nothing is left at a default.
export function level() {
    const objects = new Map();

    for (let index = 0; index < objectCount; index++) {
        const id = `e_${String(index).padStart(6, '0')}`;

        objects.set(`level/${id}.json`, {
            id,
            light: { colour: [1, 0.72, 0.4], intensity: 800 + index, kind: 'point', range: 12 },
            name: `Lamp ${index}`,
            note: `placed ${index}`,
            transform: {
                position: [index % 20 + 0.5, 1.5, Math.floor(index / 20) + 0.5],
                rotation: [0.1, 0.2, 0.3, 0.9],
                scale: [1.5, 1.5, 1.5],
            },
            v: 1,
        });
    }

    return objects;
}
