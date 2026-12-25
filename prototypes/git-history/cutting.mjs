// Where one commit ends and the next begins. No process or clock: times come with the changes.

// A rule is { kind: 'pause', pause } or { kind: 'seconds', length, guard }, times in milliseconds.
export function start(rule) {
    return { rule, open: [] };
}


// Takes a commit out of the open ones and gives it back with the time it was closed.
function close(cutting, commit, at) {
    cutting.open.splice(cutting.open.indexOf(commit), 1);
    return { ...commit, closed: at };
}


// Gives the commits whose time is up.
export function due(cutting, now) {
    const { kind, pause, length } = cutting.rule;
    const end = (commit) => kind === 'pause' ? commit.last + pause : commit.first + length;

    return cutting.open
        .filter((commit) => end(commit) <= now)
        .sort((first, second) => end(first) - end(second))
        .map((commit) => close(cutting, commit, end(commit)));
}


// Takes the next change in order and gives back the commits it closed.
export function add(cutting, change) {
    const { kind, guard } = cutting.rule;
    const closed = due(cutting, change.at);

    // A commit holds whole files, so another maker's pending copy of this one has to go first.
    for (const commit of [...cutting.open]) {
        const collides = kind === 'pause' || (guard && commit.files.has(change.path));
        if (commit.maker !== change.maker && collides) {
            closed.push(close(cutting, commit, change.at));
        }
    }

    let commit = cutting.open.find((each) => each.maker === change.maker);
    if (!commit) {
        commit = { maker: change.maker, first: change.at, files: new Map(), changes: 0 };
        cutting.open.push(commit);
    }

    commit.files.set(change.path, change.text);
    commit.changes += 1;
    commit.last = change.at;

    return closed;
}


// Closes whatever is still open, so that the last bytes of every file get committed.
export function flush(cutting, now) {
    return [...cutting.open]
        .sort((first, second) => first.first - second.first)
        .map((commit) => close(cutting, commit, now));
}


// The commits a whole recorded run would have made under a rule.
export function cut(changes, rule) {
    const cutting = start(rule);
    const commits = changes.flatMap((change) => add(cutting, change));

    return commits.concat(flush(cutting, changes.at(-1)?.at ?? 0));
}
