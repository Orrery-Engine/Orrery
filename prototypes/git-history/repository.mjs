// The scratch repository: running Git in it, and the five steps that make one commit.

import { spawn } from 'node:child_process';
import { existsSync, mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';

export const hub = { name: 'Hub', email: 'hub@makers.invalid' };

export const author = (maker) =>
    ({ name: maker, email: `${maker.toLowerCase()}@makers.invalid` });


// Git's surroundings here. The global config is hidden so no real name can be fallen back on.
export function environment(extra = {}) {
    return {
        ...process.env,
        GIT_CONFIG_GLOBAL: '/dev/null',
        GIT_TERMINAL_PROMPT: '0',
        GIT_AUTHOR_NAME: hub.name,
        GIT_AUTHOR_EMAIL: hub.email,
        GIT_COMMITTER_NAME: hub.name,
        GIT_COMMITTER_EMAIL: hub.email,
        ...extra,
    };
}


// Runs one Git command and gives back its exit code and what it printed.
export function run(folder, args, { input, extra, started } = {}) {
    return new Promise((done, failed) => {
        const child = spawn('git', args, { cwd: folder, env: environment(extra) });
        const out = [];
        const errors = [];

        started?.(child);
        child.on('error', failed);
        child.stdout.on('data', (chunk) => out.push(chunk));
        child.stderr.on('data', (chunk) => errors.push(chunk));
        child.on('close', (code) => done({
            code,
            out: Buffer.concat(out).toString(),
            errors: Buffer.concat(errors).toString(),
        }));
        child.stdin.on('error', () => {});
        child.stdin.end(input);
    });
}


// Runs one Git command that has to work, and gives back what it printed.
export async function git(folder, args, options) {
    const { code, out, errors } = await run(folder, args, options);
    if (code !== 0) {
        throw new Error(`git ${args[0]} gave ${code}: ${errors.trim()}`);
    }

    return out.trim();
}


// Makes an empty scratch repository, refusing a folder inside somebody else's.
export async function create(folder, branch) {
    if (existsSync(folder)) {
        throw new Error(`${folder} is already there`);
    }

    for (let above = resolve(folder, '..'); ; above = resolve(above, '..')) {
        if (existsSync(join(above, '.git'))) {
            throw new Error(`${folder} is inside the repository at ${above}`);
        }
        if (above === resolve(above, '..')) {
            break;
        }
    }

    mkdirSync(folder, { recursive: true });
    await git(folder, ['init', '--quiet', '--initial-branch', branch]);

    const settings = [
        ['user.name', hub.name],
        ['user.email', hub.email],
        ['user.useConfigOnly', 'true'],
        ['core.autocrlf', 'false'],
        ['credential.helper', ''],
        ['credential.helper', '!gh auth git-credential'],
    ];
    for (const [key, value] of settings) {
        await git(folder, ['config', '--add', key, value]);
    }
}


// The hub's own index, so that nothing else's staging can get into a commit.
export const index = (folder) => ({ GIT_INDEX_FILE: join(resolve(folder), '.git', 'hub-index') });


// Commits the files as handed over, never as found on disk. Gives back the new commit's ID.
export async function commit(folder, branch, parent, maker, files, { after, started } = {}) {
    const extra = index(folder);
    const who = maker === hub.name ? hub : author(maker);
    const step = async (number, args, options) => {
        const out = await git(folder, args, { extra, started, ...options });
        await after?.(number);
        return out;
    };

    const entries = [];
    for (const [path, text] of files) {
        const blob = await step(1, ['hash-object', '-w', '--stdin', '--no-filters'],
            { input: text });
        entries.push('--cacheinfo', `100644,${blob},${path}`);
    }

    await step(2, ['update-index', '--add', ...entries]);
    const tree = await step(3, ['write-tree']);

    const id = await step(4,
        ['commit-tree', tree, ...(parent ? ['-p', parent] : []), '-m', `${maker}'s changes`],
        { extra: { ...extra, GIT_AUTHOR_NAME: who.name, GIT_AUTHOR_EMAIL: who.email } });

    // An empty old value means the branch must not exist yet.
    await step(5, ['update-ref', `refs/heads/${branch}`, id, parent ?? '']);
    return id;
}


// The loose objects, packs and their sizes, as git count-objects gives them.
export async function count(folder) {
    const out = await git(folder, ['count-objects', '-v']);

    return Object.fromEntries(out.split('\n').map((line) => {
        const [key, value] = line.split(': ');
        return [key, Number(value)];
    }));
}
