// What the two makers do and when, worked out ahead from a seed so two runs can share it.

export const makers = ['Wren', 'Tarn'];

// A drag sends this many changes a second, for this long in milliseconds.
const dragRate = 30;
const dragLength = [1000, 4000];
// Typing sends a change after each of these gaps, for this long.
const keyGap = [150, 300];
const typeLength = [1000, 2000];
// Looking and picking between two actions, and now and then a longer stop.
const lookLength = [1000, 5000];
const restLength = [10000, 30000];
const restShare = 0.05;
// How often an action is a drag, is on the other maker's object, and then on the same property.
const dragShare = 0.6;
const meetShare = 0.1;
const sameShare = 0.3;

const dragged = ['transform.position', 'transform.rotation', 'transform.scale', 'light.colour'];
const typed = ['name', 'note', 'light.intensity', 'light.range'];


// A repeatable source of numbers from 0 up to 1 (mulberry32).
function source(seed) {
    let state = seed;

    return () => {
        state = (state + 0x6d2b79f5) | 0;
        let mixed = Math.imul(state ^ (state >>> 15), 1 | state);
        mixed = (mixed + Math.imul(mixed ^ (mixed >>> 7), 61 | mixed)) ^ mixed;
        return ((mixed ^ (mixed >>> 14)) >>> 0) / 4294967296;
    };
}


// The value a property takes at one step of an action.
function value(property, step, random) {
    const number = () => Math.round(random() * 100000) / 1000;

    if (property === 'name' || property === 'note') {
        return 'Lantern by the door'.slice(0, step + 1) + ` ${Math.floor(random() * 1000)}`;
    }
    if (property === 'light.intensity' || property === 'light.range') {
        return number();
    }

    const size = property === 'transform.rotation' ? 4 : 3;
    return Array.from({ length: size }, number);
}


// Gives each maker's changes in time order, and the spans in which each was changing something.
export function script(seed, duration, paths) {
    const random = source(seed);
    const between = ([low, high]) => low + random() * (high - low);
    const pick = (list) => list[Math.floor(random() * list.length)];

    const plans = makers.map((maker) => ({
        maker,
        clock: between(lookLength),
        changes: [],
        spans: [],
        last: null,
    }));

    while (plans.some((plan) => plan.clock < duration)) {
        const [plan, other] = plans[0].clock <= plans[1].clock ? plans : [plans[1], plans[0]];
        const dragging = random() < dragShare;

        let path = pick(paths);
        let property = pick(dragging ? dragged : typed);
        if (other.last && random() < meetShare) {
            path = other.last.path;
            if (random() < sameShare) {
                property = other.last.property;
            }
        }

        const drag = dragged.includes(property);
        const end = Math.min(duration, plan.clock + between(drag ? dragLength : typeLength));

        let at = plan.clock;
        for (let step = 0; at < end; step++) {
            plan.changes.push({ at, path, property, value: value(property, step, random) });
            at += drag ? 1000 / dragRate : between(keyGap);
        }

        plan.spans.push([plan.clock, end]);
        plan.last = { path, property };
        plan.clock = end + between(random() < restShare ? restLength : lookLength);
    }

    return plans;
}


// Milliseconds each maker spent changing something, and both at once.
export function busy([first, second]) {
    const total = (spans) => spans.reduce((sum, [start, end]) => sum + end - start, 0);

    let both = 0;
    for (const [start, end] of first.spans) {
        for (const [from, to] of second.spans) {
            both += Math.max(0, Math.min(end, to) - Math.max(start, from));
        }
    }

    return { [first.maker]: total(first.spans), [second.maker]: total(second.spans), both };
}
