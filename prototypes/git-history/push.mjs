// Sends the live branch to the scratch remote, without holding up the commits.

import { git, run } from './repository.mjs';

// After this many refusals in a row, pushing stops and the run finishes without it.
const refusalLimit = 3;


// Stops the run on an address that could be Orrery's own repository.
export function checkRemote(remote) {
    if (remote.includes('/Orrery') || /[/:]orrery(\.git)?\/?$/i.test(remote)) {
        throw new Error('that remote is Orrery\'s own repository');
    }
}


// Stops if anybody in the history isn't invented.
async function checkPeople(folder, tip) {
    const addresses = await git(folder, ['log', '--format=%ae%n%ce', tip]);
    if (!addresses.split('\n').every((each) => each.endsWith('@makers.invalid'))) {
        throw new Error('a commit carries an address that is not on makers.invalid');
    }
}


// Pushes at most once per interval, never twice at once. Gives back tick and finish.
export function pusher({ folder, remote, branch, interval, head, log }) {
    checkRemote(remote);

    let last = -Infinity;
    let sending = null;
    let sent = null;
    let refusals = 0;

    async function push() {
        const { id, commits } = head();
        const begun = Date.now();
        last = begun;

        await checkPeople(folder, id);
        const { code, errors } = await run(folder,
            ['push', remote, `${id}:refs/heads/${branch}`]);

        log({
            at: new Date(begun).toISOString(),
            milliseconds: Date.now() - begun,
            commits: commits - (sent?.commits ?? 0),
            code,
            words: errors.trim(),
        });

        if (code === 0) {
            sent = { id, commits };
            refusals = 0;
        } else {
            refusals += 1;
        }
    }

    function tick() {
        const early = Date.now() - last < interval;
        if (sending || early || refusals >= refusalLimit || head().id === sent?.id) {
            return;
        }

        sending = push().finally(() => {
            sending = null;
        });
    }

    // Waits for the push under way, then sends what's left at the same pace.
    async function finish() {
        while (sending || (head().id !== sent?.id && refusals < refusalLimit)) {
            tick();
            await new Promise((done) => setTimeout(done, 200));
        }
    }

    return { tick, finish };
}
