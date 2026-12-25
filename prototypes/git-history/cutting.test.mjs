import assert from 'node:assert/strict';
import { test } from 'node:test';

import { cut } from './cutting.mjs';

const change = (at, maker, path, text = `${maker} ${at}`) => ({ at, maker, path, text });
const shape = (commits) => commits.map((each) => [each.maker, each.changes]);
const seconds = (guard) => ({ kind: 'seconds', length: 5000, guard });


test('a pause of a second starts a new commit', () => {
    const changes = [change(0, 'Wren', 'a'), change(999, 'Wren', 'a'), change(1999, 'Wren', 'a')];

    assert.deepEqual(shape(cut(changes, { kind: 'pause', pause: 1000 })),
        [['Wren', 2], ['Wren', 1]]);
});


test('the other maker landing ends a run under the pause rule', () => {
    const changes = [change(0, 'Wren', 'a'), change(10, 'Tarn', 'b'), change(20, 'Wren', 'a')];

    assert.deepEqual(shape(cut(changes, { kind: 'pause', pause: 1000 })),
        [['Wren', 1], ['Tarn', 1], ['Wren', 1]]);
});


test('each maker has a commit that closes five seconds after its first change', () => {
    const changes = [
        change(0, 'Wren', 'a'),
        change(100, 'Tarn', 'b'),
        change(4999, 'Wren', 'c'),
        change(5000, 'Wren', 'a'),
    ];

    assert.deepEqual(shape(cut(changes, seconds(true))),
        [['Wren', 2], ['Tarn', 1], ['Wren', 1]]);
});


test('a change to a file the other maker has pending closes their commit first', () => {
    // Tarn's commit is the older one, so only the guard can put Wren's ahead of it.
    const changes = [change(0, 'Tarn', 'b'), change(5, 'Wren', 'a'), change(10, 'Tarn', 'a')];
    const commits = cut(changes, seconds(true));

    assert.equal(commits[0].maker, 'Wren');
    assert.equal(commits[0].files.get('a'), 'Wren 5');
});


test('without the guard an older copy of a file is committed after a newer one', () => {
    const changes = [change(0, 'Tarn', 'b'), change(5, 'Wren', 'a'), change(10, 'Tarn', 'a')];
    const commits = cut(changes, seconds(false));

    assert.equal(commits.at(-1).files.get('a'), 'Wren 5');
});
