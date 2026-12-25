// Pushes one folder of 2,900, 3,100 and 10,000 objects, and measures a commit in each.

import { execFileSync } from 'node:child_process';
import { mkdirSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { parseArgs } from 'node:util';
import { change, level, write } from './objects.mjs';
import { commit, create, git, hub, index } from './repository.mjs';
import { send } from './send.mjs';

// Files in the folder at each step. The first is only measured, as a small level to compare with.
const sizes = [200, 2900, 3100, 10000];
const smallest = sizes[0];

// One-file commits timed and weighed at each size.
const samples = 10;

const { values } = parseArgs({ options: { out: { type: 'string' }, remote: { type: 'string' } } });
const folder = values.out;
const repository = values.remote?.replace(/^https:\/\/github\.com\/|\.git$/g, '');
const template = level().values().next().value;


// The path and object for one place in the folder.
function lamp(number) {
    const id = `e_${String(number).padStart(6, '0')}`;
    return [`level/${id}.json`, { ...template, id, name: `Lamp ${number}` }];
}


// What GitHub's API answers, with its headers.
function ask(path) {
    const answer = execFileSync('gh', ['api', '-i', path], { maxBuffer: 1 << 28 }).toString();
    const split = answer.search(/\r?\n\r?\n/);
    return { headers: answer.slice(0, split), body: JSON.parse(answer.slice(split)) };
}


// Times ten commits of one file each, on a side branch. Gives back the commits and the times.
async function measure(parent, size) {
    const commits = [];
    const times = [];
    await git(folder, ['update-ref', `refs/heads/samples-${size}`, parent]);

    let tip = parent;
    for (let number = 0; number < samples; number++) {
        const [path, object] = lamp(number);
        const text = write(change(object, 'light.intensity', 5000 + number));

        const begun = performance.now();
        tip = await commit(folder, `samples-${size}`, tip, hub.name, [[path, text]]);
        times.push(performance.now() - begun);
        commits.push(tip);
    }

    return { commits, times };
}


// The bytes of each object a commit added, as the loose file it is at first or as packed.
async function weigh(id, packed) {
    const listed = await git(folder, ['rev-list', '--objects', id, `^${id}^`]);
    const ids = listed.split('\n').map((line) => line.split(' ')[0]);

    if (!packed) {
        return ids.map((each) => statSync(
            join(folder, '.git', 'objects', each.slice(0, 2), each.slice(2))).size);
    }

    const sizes = await git(folder, ['cat-file', '--batch-check=%(objectsize:disk)'],
        { input: ids.join('\n') });
    return sizes.split('\n').map(Number);
}


// The bytes that several commits added between them.
async function total(commits, packed) {
    let bytes = 0;
    for (const id of commits) {
        for (const each of await weigh(id, packed)) {
            bytes += each;
        }
    }

    return bytes;
}


await create(folder, 'work');
mkdirSync(join(folder, 'level'));

let parent = null;
let written = 0;
const measured = [];

for (const size of sizes) {
    for (; written < size; written++) {
        const [path, object] = lamp(written);
        writeFileSync(join(folder, path), write(object));
    }

    const extra = index(folder);
    await git(folder, ['add', 'level'], { extra });
    const tree = await git(folder, ['write-tree'], { extra });
    const id = await git(folder, ['commit-tree', tree, ...(parent ? ['-p', parent] : []),
        '-m', `A folder of ${size} objects`]);
    await git(folder, ['update-ref', `refs/heads/folder-${size}`, id]);
    parent = id;

    const { commits, times } = await measure(id, size);
    const list = await git(folder, ['cat-file', '-s', `${id}:level`]);
    const sum = Math.round(times.reduce((all, each) => all + each, 0));
    console.log(`size ${size}: the folder's list is ${list} bytes,`,
        `${samples} commits added ${await total(commits, false)} bytes loose,`,
        `in ${sum} ms (${times.map(Math.round).join(' ')})`);
    measured.push({ size, commits });

    // With no remote the run only measures.
    if (size === smallest || !values.remote) {
        continue;
    }

    await send(folder, values.remote, `folder-${size}`, id);

    const contents = ask(`repos/${repository}/contents/level?ref=folder-${size}`);
    const sha = await git(folder, ['rev-parse', `${id}:level`]);
    const listed = ask(`repos/${repository}/git/trees/${sha}`);
    console.log(`contents call at ${size}: ${contents.body.length} entries`);
    console.log(contents.headers.match(/^(HTTP|link|warning).*$/gim));
    console.log(`tree call at ${size}: ${listed.body.tree.length} entries,`,
        `truncated ${listed.body.truncated}`);
}


await git(folder, ['gc', '--quiet']);
for (const { size, commits } of measured) {
    console.log(`size ${size}: the same commits after gc, ${await total(commits, true)} bytes`);
}
