import assert from 'node:assert/strict';
import { test } from 'node:test';

import { authors } from './truth.mjs';


test('each line belongs to whoever changed it last, and the rest to the hub', () => {
    const files = new Map([['a', 'one\ntwo\nthree\n']]);
    const changes = [
        { maker: 'Wren', path: 'a', text: 'ONE\nTWO\nthree\n' },
        { maker: 'Tarn', path: 'a', text: 'ONE\n2\nthree\n' },
    ];

    assert.deepEqual(authors(files, changes).get('a'), ['Wren', 'Tarn', 'Hub']);
});
