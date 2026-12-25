// One push to the scratch repository, for the tests that push at set points.

import { pusher } from './push.mjs';

// Milliseconds before every push, the pace GitHub's limits page recommends.
const interval = 10000;


// Pushes a commit to a branch and gives back what was printed. Stops if it's never taken.
export async function send(folder, remote, branch, id) {
    await new Promise((done) => setTimeout(done, interval));

    const pushes = [];
    await pusher({
        folder,
        remote,
        branch,
        interval,
        head: () => ({ id, commits: 1 }),
        log: (entry) => {
            pushes.push(entry);
            console.log(`push ${branch}`, entry.at, `${entry.milliseconds} ms`, `exit ${entry.code}`);
            console.log(entry.words);
        },
    }).finish();

    if (pushes.at(-1).code !== 0) {
        throw new Error(`${branch} was not taken`);
    }
    return pushes.at(-1);
}
