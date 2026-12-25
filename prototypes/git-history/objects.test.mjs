import assert from 'node:assert/strict';
import { test } from 'node:test';

import { change, level, write } from './objects.mjs';


test('an object is written with sorted keys, arrays on one line and a last newline', () => {
    const object = { v: 1, transform: { scale: [1, 2, 3], position: [4, 5, 6] }, id: 'e_1' };

    assert.equal(write(object), [
        '{',
        '  "id": "e_1",',
        '  "transform": {',
        '    "position": [4, 5, 6],',
        '    "scale": [1, 2, 3]',
        '  },',
        '  "v": 1',
        '}',
        '',
    ].join('\n'));
});


test('setting one property changes one line of the file', () => {
    const [object] = level().values();
    const before = write(object).split('\n');
    const after = write(change(object, 'transform.position', [9, 9, 9])).split('\n');

    assert.equal(after.filter((line, number) => line !== before[number]).length, 1);
});
