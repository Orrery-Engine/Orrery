// Promotes two snapshots in a row, by squash and by merge, and prints what GitHub lists.

import { execFileSync } from 'node:child_process';
import { parseArgs } from 'node:util';
import { change, level, write } from './objects.mjs';
import { author, commit, create, git, hub } from './repository.mjs';
import { send } from './send.mjs';

// Objects in the commit that main and live share.
const shared = 20;

const { values } = parseArgs({ options: { out: { type: 'string' }, remote: { type: 'string' } } });
const folder = values.out;
const repository = values.remote.replace(/^https:\/\/github\.com\/|\.git$/g, '');
const [ada, bram] = ['Ada', 'Bram'];

// Who changes what before each snapshot: maker, object's number, property, value.
const first = [
    [ada, 0, 'transform.position', [4, 1.5, 4]],
    [bram, 1, 'light.intensity', 950],
    [ada, 2, 'name', 'Porch lamp'],
    [bram, 3, 'light.range', 20],
    [ada, 4, 'note', 'moved to the porch'],
];
const second = [
    [bram, 0, 'transform.position', [6, 1.5, 6]],
    [ada, 3, 'name', 'Hall lamp'],
    [ada, 5, 'name', 'Stair lamp'],
    [bram, 6, 'light.intensity', 1200],
    [ada, 7, 'note', 'by the door'],
];


// GitHub's answer to one API call.
function ask(path, fields) {
    const args = fields ? ['api', '-X', fields.method, path, '--input', '-'] : ['api', path];
    const input = fields && JSON.stringify(fields.body);

    return JSON.parse(execFileSync('gh', args, { input, maxBuffer: 1 << 26 }).toString());
}


// The pull request, asked again until GitHub has worked out whether it can merge.
async function settled(number) {
    for (;;) {
        await new Promise((done) => setTimeout(done, 3000));
        const pull = ask(`repos/${repository}/pulls/${number}`);
        if (pull.mergeable !== null || pull.state === 'closed') {
            return pull;
        }
    }
}


function print(label, pull) {
    const { number, state, merged, mergeable, mergeable_state: detail } = pull;
    console.log(label, JSON.stringify({ number, state, merged, mergeable, detail }));
}


// Commits the changes to the live branch one at a time and gives back its new tip.
async function edit(branch, tip, objects, changes) {
    for (const [maker, number, property, value] of changes) {
        const path = [...objects.keys()][number];
        objects.set(path, change(objects.get(path), property, value));
        tip = await commit(folder, branch, tip, maker, [[path, write(objects.get(path))]]);
    }

    return tip;
}


// The commit on main that promotes a snapshot, shaped as GitHub's own buttons make it.
async function promote(way, main, snapshot) {
    const parents = way === 'squash' ? [main] : [main, snapshot];
    const id = await git(folder, ['commit-tree', `${snapshot}^{tree}`,
        ...parents.flatMap((parent) => ['-p', parent]), '-m', `Promote snapshot 1 by ${way}`]);
    await git(folder, ['update-ref', `refs/heads/main-${way}`, id, main]);
    return id;
}


async function open(way, round) {
    return ask(`repos/${repository}/pulls`, {
        method: 'POST',
        body: {
            title: `Snapshot ${round}, to be promoted by ${way}`,
            head: `snapshot-${way}-${round}`,
            base: `main-${way}`,
        },
    });
}


await create(folder, 'work');
const push = (branch, id) => send(folder, values.remote, branch, id);

for (const way of ['squash', 'merge']) {
    console.log(`--- ${way}`);
    const live = `live-${way}`;
    const objects = new Map([...level()].slice(0, shared));
    const files = [...objects].map(([path, object]) => [path, write(object)]);

    const start = await commit(folder, live, null, hub.name, files);
    await git(folder, ['update-ref', `refs/heads/main-${way}`, start]);
    await push(`main-${way}`, start);

    const one = await edit(live, start, objects, first);
    await push(live, one);
    await push(`snapshot-${way}-1`, one);
    const early = await open(way, 1);
    print('first, opened', await settled(early.number));

    const promoted = await promote(way, start, one);
    await push(`main-${way}`, promoted);

    const two = await edit(live, one, objects, second);
    await push(live, two);
    await push(`snapshot-${way}-2`, two);
    const late = await open(way, 2);

    const moved = await settled(early.number);
    print('first, after main moved', moved);
    if (moved.state === 'open') {
        const body = { state: 'closed' };
        ask(`repos/${repository}/pulls/${early.number}`, { method: 'PATCH', body });
        console.log('first closed by hand');
    }

    print('second', await settled(late.number));

    console.log('commits GitHub lists:');
    for (const each of ask(`repos/${repository}/pulls/${late.number}/commits`)) {
        const { author: who, message } = each.commit;
        console.log(' ', each.sha.slice(0, 7), who.name, message);
    }

    console.log('files GitHub lists:');
    for (const each of ask(`repos/${repository}/pulls/${late.number}/files`)) {
        console.log(' ', each.filename, `+${each.additions} -${each.deletions}`);
        console.log(each.patch);
    }

    console.log('changed since the first snapshot:');
    console.log(await git(folder, ['diff', '--unified=1', one, two]));
}
