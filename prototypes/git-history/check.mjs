// Reads a finished run and checks its history against the log. Prints the figures as JSON.

import { createHash } from 'node:crypto';
import { cpSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { parseArgs } from 'node:util';

import { cut } from './cutting.mjs';
import { author, commit, count, create, git, hub, run } from './repository.mjs';
import { authors } from './truth.mjs';

// The pauses and lengths, in milliseconds, that the log is cut by for comparison.
const pauses = [250, 500, 1000, 2000, 5000];
const lengths = [1000, 2000, 5000, 10000, 30000];
const scribble = 'scribbled by somebody else';

const { values: options } = parseArgs({ options: { out: { type: 'string' } } });

const log = readFileSync(join(options.out, 'changes.jsonl'), 'utf8')
    .trim()
    .split('\n')
    .map((line) => JSON.parse(line));
const files = new Map(log[0].files);
const changes = log.slice(1);
const last = new Map(files);
for (const { path, text } of changes) {
    last.set(path, text);
}
const answer = authors(files, changes);


// Compares git blame with the answer on every line of every file at a commit.
async function blame(folder, tip) {
    let lines = 0;
    const wrong = [];

    for (const [path, right] of answer) {
        const out = await git(folder, ['blame', '--line-porcelain', tip, '--', path]);
        const found = out.split('\n')
            .filter((line) => line.startsWith('author '))
            .map((line) => line.slice('author '.length));

        right.forEach((maker, number) => {
            lines += 1;
            if (found[number] !== maker) {
                wrong.push({ path, line: number + 1, right: maker, found: found[number] });
            }
        });
    }

    return { lines, wrong: wrong.length, examples: wrong.slice(0, 5) };
}


// How many files at a commit differ from the last bytes in the log.
async function stale(folder, tip) {
    const tree = await git(folder, ['ls-tree', '-r', tip]);
    const found = new Map(tree.split('\n').map((line) => {
        const [entry, path] = line.split('\t');
        return [path, entry.split(' ')[2]];
    }));

    return [...last].filter(([path, text]) => {
        const id = createHash('sha1')
            .update(`blob ${Buffer.byteLength(text)}\0${text}`)
            .digest('hex');
        return found.get(path) !== id;
    }).length;
}


// Whether the scribbled line got into any object, in a commit or out of one.
async function scribbled(folder) {
    const every = await git(folder, ['cat-file', '--batch-all-objects', '--batch']);
    return every.includes(scribble);
}


const folder = join(options.out, 'clone');
const tip = await git(folder, ['rev-parse', 'HEAD']);
const ended = JSON.parse(readFileSync(join(options.out, 'ended.json'), 'utf8'));
const fsck = await run(folder, ['fsck', '--full']);

const figures = {
    changes: changes.length,
    commits: Number(await git(folder, ['rev-list', '--count', tip])),
    objects: await count(folder),
    blame: await blame(folder, tip),
    filesNotAtLastBytes: await stale(folder, tip),
    scribble: {
        inAnyObject: await scribbled(folder),
        onDisk: ended.scribbles.map((path) => ({
            path,
            there: readFileSync(join(folder, path), 'utf8').includes(scribble),
            changes: changes.filter((each) => each.path === path).length,
        })),
    },
    fsck: { code: fsck.code, words: (fsck.out + fsck.errors).trim() },
    byPause: Object.fromEntries(pauses.map((pause) =>
        [pause, cut(changes, { kind: 'pause', pause }).length + 1])),
    byLength: Object.fromEntries(lengths.map((length) =>
        [length, cut(changes, { kind: 'seconds', length, guard: true }).length + 1])),
};
console.log(JSON.stringify(figures, null, 1));


// The check has to be able to fail: give the tip commit to somebody who didn't make it.
const broken = join(options.out, 'broken');
cpSync(folder, broken, { recursive: true });
const [name, tree, parent] = (await git(broken, ['log', '-1', '--format=%an%n%T%n%P', tip]))
    .split('\n');
const other = author(name === 'Wren' ? 'Tarn' : 'Wren');
const swapped = await git(broken, ['commit-tree', tree, '-p', parent, '-m', 'Swapped'],
    { extra: { GIT_AUTHOR_NAME: other.name, GIT_AUTHOR_EMAIL: other.email } });
figures.blameWithOneAuthorSwapped = await blame(broken, swapped);
rmSync(broken, { recursive: true, force: true });
console.log('swapped author', JSON.stringify(figures.blameWithOneAuthorSwapped));


// The same log by the few-seconds rule without its guard, committed with no clock.
// Done once, on the run that used that rule.
const { rule } = JSON.parse(readFileSync(join(options.out, 'run.json'), 'utf8'));
if (rule.kind === 'seconds') {
    const unguarded = join(options.out, 'unguarded');
    rmSync(unguarded, { recursive: true, force: true });
    await create(unguarded, 'unguarded');
    let head = await commit(unguarded, 'unguarded', null, hub.name, files);
    const commits = cut(changes, { kind: 'seconds', length: 5000, guard: false });
    for (const each of commits) {
        head = await commit(unguarded, 'unguarded', head, each.maker, each.files);
    }
    figures.unguarded = {
        commits: commits.length + 1,
        blame: await blame(unguarded, head),
        filesNotAtLastBytes: await stale(unguarded, head),
    };
    console.log('without the guard', JSON.stringify(figures.unguarded));
}

writeFileSync(join(options.out, 'figures.json'), JSON.stringify(figures, null, 1));
