// The stand-in for the hub: orders two makers' changes, writes the files and commits them.

import { fork } from 'node:child_process';
import { appendFileSync, mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { monitorEventLoopDelay, performance } from 'node:perf_hooks';
import { parseArgs } from 'node:util';

import { add, due, flush, start } from './cutting.mjs';
import { level, write } from './objects.mjs';
import { pusher } from './push.mjs';
import { commit, count, create, hub } from './repository.mjs';
import { busy, makers, script } from './script.mjs';

// "A short pause" in milliseconds, a guess, and how long a pending commit stays open.
const pause = 1000;
const length = 5000;
// How often, in milliseconds, commits whose time is up are looked for.
const beat = 50;

const { values: options } = parseArgs({
    options: {
        // Where this run's clone and logs go. It must not exist.
        out: { type: 'string' },
        remote: { type: 'string' },
        branch: { type: 'string' },
        rule: { type: 'string', default: 'pause' },
        seconds: { type: 'string', default: '600' },
        interval: { type: 'string', default: '10' },
        // Seconds to wait before the first push, so two runs can take turns.
        delay: { type: 'string', default: '0' },
        seed: { type: 'string', default: '48' },
    },
});

const duration = Number(options.seconds) * 1000;
const folder = join(options.out, 'clone');
const logFile = join(options.out, 'changes.jsonl');
const rule = options.rule === 'pause'
    ? { kind: 'pause', pause }
    : { kind: 'seconds', length, guard: true };

await create(folder, options.branch);

const files = new Map([...level()].map(([path, object]) => [path, write(object)]));
const versions = new Map();

mkdirSync(join(folder, 'level'));
for (const [path, text] of files) {
    writeFileSync(join(folder, path), text);
}
writeFileSync(logFile, JSON.stringify({ type: 'start', files: [...files] }) + '\n');

let head = { id: await commit(folder, options.branch, null, hub.name, files), commits: 1 };
const atStart = await count(folder);

const plans = script(Number(options.seed), duration, [...files.keys()]);

// The two files somebody else scribbles in: one changed before and after halfway, one never.
const all = plans.flatMap((plan) => plan.changes);
const early = new Set(all.filter((each) => each.at < duration / 2).map((each) => each.path));
const scribbles = [
    all.find((each) => each.at > duration * 0.6 && early.has(each.path))?.path,
    [...files.keys()].find((path) => !all.some((each) => each.path === path)),
].filter(Boolean);

const cutting = start(rule);
const queue = [];
const timings = [];
const pushes = [];
const lag = monitorEventLoopDelay({ resolution: 10 });
let worker = null;
let deepest = 0;
let refused = 0;
let slowestTake = 0;
let seq = 0;

const origin = performance.now();
const now = () => performance.now() - origin;


// Commits what's queued, one at a time and in the order it was closed.
async function drain() {
    while (queue.length > 0) {
        const each = queue[0];
        const begun = now();
        const id = await commit(folder, options.branch, head.id, each.maker, each.files);

        head = { id, commits: head.commits + 1 };
        const timing = {
            maker: each.maker,
            files: each.files.size,
            changes: each.changes,
            closed: each.closed,
            begun,
            done: now(),
            behind: queue.length - 1,
        };
        timings.push(timing);
        appendFileSync(join(options.out, 'commits.jsonl'), JSON.stringify(timing) + '\n');
        queue.shift();
    }
    worker = null;
}


// Puts closed commits on the queue and sees that something is working through it.
function enqueue(commits) {
    if (commits.length === 0) {
        return;
    }

    queue.push(...commits);
    deepest = Math.max(deepest, queue.length);
    worker ??= drain().catch((error) => {
        console.error(error);
        process.exit(1);
    });
}


const children = plans.map((plan) => {
    const child = fork(new URL('maker.mjs', import.meta.url));
    child.send({ type: 'start', maker: plan.maker, files: [...files], changes: plan.changes });
    return child;
});


// Takes one change, unless it was built on an old version of its object.
function take(child, message) {
    const version = versions.get(message.path) ?? 0;
    if (message.base !== version) {
        refused += 1;
        child.send({ type: 'refused' });
        return;
    }

    const at = now();
    const change = {
        type: 'change',
        seq: ++seq,
        at,
        maker: message.maker,
        path: message.path,
        property: message.property,
        text: message.text,
    };
    slowestTake = Math.max(slowestTake, Date.now() - message.sent);

    versions.set(change.path, version + 1);
    appendFileSync(logFile, JSON.stringify(change) + '\n');
    writeFileSync(join(folder, change.path), change.text);

    for (const each of children) {
        each.send({ ...change, type: 'taken', version: version + 1 });
    }

    enqueue(add(cutting, change));
}


for (const child of children) {
    child.on('message', (message) => take(child, message));
}

const sender = options.remote && pusher({
    folder,
    remote: options.remote,
    branch: options.branch,
    interval: Number(options.interval) * 1000,
    head: () => head,
    log: (push) => {
        pushes.push(push);
        appendFileSync(join(options.out, 'pushes.jsonl'), JSON.stringify(push) + '\n');
    },
});

lag.enable();
const timer = setInterval(() => {
    enqueue(due(cutting, now()));
}, beat);

// Pushing has a timer of its own, so that it carries on while the queue drains.
const pushTimer = setInterval(() => {
    if (sender && now() >= Number(options.delay) * 1000) {
        sender.tick();
    }
}, beat);

setTimeout(() => {
    for (const path of scribbles) {
        appendFileSync(join(folder, path), 'scribbled by somebody else\n');
    }
}, duration / 2);

// A second past the end, so that the last changes of the script have arrived.
await new Promise((done) => setTimeout(done, duration + 1000));
clearInterval(timer);
for (const child of children) {
    child.disconnect();
}

const waitingAtEnd = queue.length;
const ended = now();
enqueue(flush(cutting, ended));

// What is already settled when the makers stop, kept in case the draining is cut short.
writeFileSync(join(options.out, 'ended.json'), JSON.stringify({
    changes: seq,
    refused,
    scribbles,
    commits: head.commits + queue.length,
    committed: head.commits,
    waitingAtEnd,
    deepestQueue: deepest,
    busy: busy(plans),
}));
await worker;
const drained = now() - ended;
const atEnd = await count(folder);
clearInterval(pushTimer);
await sender?.finish();

writeFileSync(join(options.out, 'run.json'), JSON.stringify({
    rule,
    branch: options.branch,
    seconds: duration / 1000,
    scribbles,
    changes: seq,
    refused,
    commits: head.commits,
    tip: head.id,
    atStart,
    atEnd,
    busy: busy(plans),
    deepestQueue: deepest,
    waitingAtEnd,
    drainedAfterMilliseconds: drained,
    slowestTakeMilliseconds: slowestTake,
    loopDelayMilliseconds: { p99: lag.percentile(99) / 1e6, max: lag.max / 1e6 },
    pushes: { count: pushes.length, refused: pushes.filter((each) => each.code !== 0).length },
    timings,
}));

console.log(`${options.branch}: ${seq} changes, ${head.commits} commits, ${refused} refused`);
process.exit(0);
