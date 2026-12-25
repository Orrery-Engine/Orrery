// Kills a commit partway, many times over, and looks at what's left each time.

import { execFileSync, spawn } from 'node:child_process';
import { readdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { parseArgs } from 'node:util';

import { level, write } from './objects.mjs';
import { commit, create, git, hub, index, run } from './repository.mjs';

// Kills at random moments, and the latest one can come, in milliseconds.
const randomKills = 60;
const latest = 2500;
const branch = 'killed';

const { values: options, positionals } = parseArgs({
    options: { out: { type: 'string' }, after: { type: 'string' } },
    allowPositionals: true,
});
const folder = join(options.out, 'clone');
const files = [...level()].map(([path, object]) => [path, write(object)]);


// Makes one commit on top of the branch, changing one file, or two on a new branch.
async function once(hooks) {
    const head = await git(folder, ['rev-parse', `refs/heads/${branch}`]);
    const [path, text] = files[Math.floor(Math.random() * files.length)];
    const changed = new Map([[path, text.replace('Lamp', `Lamp ${Math.random()}`)]]);

    await commit(folder, branch, head, 'Wren', changed, hooks);
}


// The process that gets killed. It says which Git command it has running.
async function victim() {
    const hooks = {
        started: (child) => console.log(child.spawnargs[1]),
        after: async (step) => {
            if (step === Number(options.after)) {
                console.log('stopped');
                await new Promise((done) => setTimeout(done, 60000));
            }
        },
    };
    for (;;) {
        await once(hooks);
    }
}


// Kills a process I started, and whatever Git it has running under it.
function end(child) {
    try {
        execFileSync('taskkill', ['/T', '/F', '/PID', String(child.pid)], { stdio: 'ignore' });
    } catch {
        // taskkill fails when a Git under it has just ended by itself. The parent still has to go.
        child.kill();
    }
}


const locks = () => readdirSync(join(folder, '.git'), { recursive: true })
    .filter((name) => name.endsWith('.lock'));


// What a kill left behind, then a try at the next commit, clearing locks if it's blocked.
async function look(label) {
    const fsck = await run(folder, ['fsck', '--full']);
    const words = (fsck.out + fsck.errors).trim().split('\n').filter(Boolean);
    const tip = await run(folder, ['rev-list', '--objects', '--quiet', `refs/heads/${branch}`]);
    const left = locks();

    let failure = null;
    try {
        await once();
    } catch (error) {
        failure = error.message;
        for (const name of left) {
            rmSync(join(folder, '.git', name));
        }
        await once();
    }

    return {
        label,
        fsckCode: fsck.code,
        dangling: words.filter((line) => line.startsWith('dangling')).length,
        other: words.filter((line) => !line.startsWith('dangling')),
        branchWhole: tip.code === 0,
        locks: left,
        nextCommit: failure ?? 'worked',
    };
}


// Starts a victim, kills it when told to, and gives back the last thing it said.
async function kill(extra, when) {
    const child = spawn(process.execPath,
        [process.argv[1], 'victim', '--out', options.out, ...extra]);
    let said = '';
    child.stdout.on('data', (chunk) => {
        said += chunk;
    });
    const closed = new Promise((done) => child.on('close', done));

    await when(() => said);
    end(child);
    await closed;

    return said.trim().split('\n').at(-1);
}


// Holds a lock by leaving a Git command waiting for more input, then kills it.
async function hold(label, args, input, extra) {
    let holder;
    const held = run(folder, args, {
        extra,
        started: (child) => {
            holder = child;
            // Keeps standard input open, so that the command goes on waiting.
            const close = child.stdin.end.bind(child.stdin);
            child.stdin.end = () => child.stdin.write(input);
            child.on('exit', () => close());
        },
    });

    await new Promise((done) => setTimeout(done, 1500));
    end(holder);
    await held;

    return look(label);
}


if (positionals[0] === 'victim') {
    await victim();
} else {
    await create(folder, branch);
    await commit(folder, branch, null, hub.name, new Map(files));
    const results = [];

    for (let step = 1; step <= 5; step++) {
        await kill(['--after', String(step)], async (said) => {
            while (!said().includes('stopped')) {
                await new Promise((done) => setTimeout(done, 50));
            }
        });
        results.push(await look(`after step ${step}`));
    }

    for (let each = 0; each < randomKills; each++) {
        const during = await kill([], () =>
            new Promise((done) => setTimeout(done, Math.random() * latest)));
        results.push({ ...await look('random'), during: during || 'before any command' });
    }

    results.push(await hold('held index lock', ['update-index', '--index-info'], '',
        index(folder)));
    // Read only now, as looking at the last kill moved the branch on.
    const head = await git(folder, ['rev-parse', `refs/heads/${branch}`]);
    results.push(await hold('held branch lock', ['update-ref', '--stdin'],
        `start\nupdate refs/heads/${branch} ${head}~1 ${head}\nprepare\n`));

    writeFileSync(join(options.out, 'kills.json'), JSON.stringify(results, null, 1));

    const random = results.filter((each) => each.label === 'random');
    const tally = (list, of) => list.reduce((sum, each) =>
        ({ ...sum, [of(each)]: (sum[of(each)] ?? 0) + 1 }), {});
    console.log(JSON.stringify({
        kills: results.length,
        random: random.length,
        during: tally(random, (each) => each.during),
        fsckCodes: tally(results, (each) => each.fsckCode),
        branchNotWhole: results.filter((each) => !each.branchWhole).length,
        leftALock: results.filter((each) => each.locks.length > 0),
        otherWords: [...new Set(results.flatMap((each) => each.other))],
        danglingAtEnd: results.at(-1).dangling,
        stepKills: results.slice(0, 5),
    }, null, 1));
}
