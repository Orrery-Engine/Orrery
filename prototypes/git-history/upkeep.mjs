// What Git does and doesn't do about loose objects, tried on copies of a finished clone.

import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';

import { commit, count, git, run } from './repository.mjs';

// Git's own threshold for gc --auto, and how far past it the padded copy goes.
const threshold = 6700;
const padded = 9000;

const { values: options } = parseArgs({ options: { out: { type: 'string' } } });


// A fresh copy of the finished clone to try something on.
function copy(name) {
    const folder = join(options.out, name);
    rmSync(folder, { recursive: true, force: true });
    cpSync(join(options.out, 'clone'), folder, { recursive: true });
    return folder;
}


// Runs a command and gives back how long it took and what was there afterwards.
async function timed(folder, args) {
    const begun = Date.now();
    await git(folder, args);

    return { command: args.join(' '), milliseconds: Date.now() - begun, ...await count(folder) };
}


// Makes commits one after another until told to stop.
function commits(folder, branch) {
    let going = true;
    const made = [];
    const failures = [];

    const loop = async () => {
        while (going) {
            const begun = Date.now();
            try {
                const head = await git(folder, ['rev-parse', 'HEAD']);
                const text = `during upkeep ${made.length} ${Math.random()}\n`;
                await commit(folder, branch, head, 'Tarn', new Map([['level/upkeep', text]]));
                made.push(Date.now() - begun);
            } catch (error) {
                failures.push(error.message);
            }
        }
    };
    const done = loop();

    return async () => {
        going = false;
        await done;
        return { made: made.length, slowest: Math.max(0, ...made), failures };
    };
}


// The names of any gc or maintenance that a traced command started by itself.
async function started(folder, args, input) {
    const trace = resolve(options.out, 'trace.jsonl');
    rmSync(trace, { force: true });
    const result = await run(folder, args, { input, extra: { GIT_TRACE2_EVENT: trace } });

    const children = !existsSync(trace) ? [] : readFileSync(trace, 'utf8')
        .split('\n')
        .filter((line) => line.includes('"child_start"'))
        .map((line) => JSON.parse(line))
        .filter(({ argv }) => argv[1] === 'gc' || argv[1] === 'maintenance')
        // A session ID with a slash belongs to a child, such as the far end of a push.
        .map(({ sid, argv }) =>
            `${sid.includes('/') ? 'by a child' : 'by the command'}: ${argv.join(' ')}`);

    return { command: args[0], code: result.code, started: children };
}


const figures = { before: await count(join(options.out, 'clone')) };

const collected = copy('gc');
figures.gc = await timed(collected, ['gc', '--quiet']);

const maintained = copy('maintenance');
const tasks = ['maintenance', 'run', '--task=loose-objects', '--task=incremental-repack'];
figures.maintenance = [await timed(maintained, tasks), await timed(maintained, tasks)];

const busy = copy('busy');
const branch = await git(busy, ['symbolic-ref', '--short', 'HEAD']);
const stop = commits(busy, branch);
await new Promise((done) => setTimeout(done, 2000));
const upkeep = await timed(busy, ['gc', '--quiet']);
await new Promise((done) => setTimeout(done, 2000));
const fsck = async (folder) => {
    const { code, out, errors } = await run(folder, ['fsck', '--full']);
    return { code, words: (out + errors).trim().split('\n').slice(0, 5) };
};
figures.whileCommitting = { upkeep, commits: await stop(), fsck: await fsck(busy) };

// Loose objects past the threshold, then each step traced to see whether it starts upkeep.
const full = copy('padded');
const paths = [];
const now = (await count(full)).count;
for (let each = 0; each < padded - now; each++) {
    paths.push(resolve(options.out, 'padding', String(each)));
}
mkdirSync(join(options.out, 'padding'), { recursive: true });
paths.forEach((path, number) => writeFileSync(path, `padding ${number}\n`));
// A long run is past the threshold already and needs none.
if (paths.length > 0) {
    await git(full, ['hash-object', '-w', '--stdin-paths', '--no-filters'],
        { input: paths.join('\n') + '\n' });
}

const head = await git(full, ['rev-parse', 'HEAD']);
const tree = await git(full, ['rev-parse', 'HEAD^{tree}']);
const bare = resolve(options.out, 'bare.git');
rmSync(bare, { recursive: true, force: true });
await git(full, ['init', '--quiet', '--bare', bare]);

figures.padded = { threshold, loose: (await count(full)).count, commands: [] };
for (const [args, input] of [
    [['hash-object', '-w', '--stdin'], 'x'],
    [['update-index', '--add', '--cacheinfo', `100644,${await git(full,
        ['rev-parse', 'HEAD:level/e_000000.json'])},level/traced`]],
    [['write-tree']],
    [['commit-tree', tree, '-p', head, '-m', 'Traced']],
    [['update-ref', 'refs/heads/traced', head]],
    [['push', '--quiet', bare, 'HEAD:refs/heads/traced']],
    // The control: the everyday command, which is expected to start upkeep.
    [['commit', '--allow-empty', '--quiet', '-m', 'Control']],
]) {
    figures.padded.commands.push(await started(full, args, input));
}

writeFileSync(join(options.out, 'upkeep.json'), JSON.stringify(figures, null, 1));
console.log(JSON.stringify(figures, null, 1));
