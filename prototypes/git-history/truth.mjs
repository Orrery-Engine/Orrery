// The right answer for git blame, worked out from the log of changes and not from the commits.

// Gives, for every file, who last changed each of its lines. A line nobody changed is the hub's.
export function authors(files, changes) {
    const current = new Map();
    const answer = new Map();

    for (const [path, text] of files) {
        const lines = text.split('\n').slice(0, -1);
        current.set(path, lines);
        answer.set(path, lines.map(() => 'Hub'));
    }

    for (const { maker, path, text } of changes) {
        const before = current.get(path);
        const after = text.split('\n').slice(0, -1);

        // A change sets one value, so lines never move and can be compared by number.
        if (after.length !== before.length) {
            throw new Error(`${path} changed its number of lines`);
        }

        after.forEach((line, number) => {
            if (line !== before[number]) {
                answer.get(path)[number] = maker;
            }
        });
        current.set(path, after);
    }

    return answer;
}
