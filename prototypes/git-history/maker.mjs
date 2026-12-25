// One maker: plays its part of the script and hands each change over. It writes no file.

import { change, write } from './objects.mjs';

let name;
let objects;
let waiting = false;
const queue = [];


// Sends the oldest unsent change, built on the newest version this maker has heard of.
function send() {
    if (waiting || queue.length === 0) {
        return;
    }

    const { path, property, value } = queue[0];
    const { version, object } = objects.get(path);

    waiting = true;
    process.send({
        type: 'change',
        maker: name,
        path,
        property,
        value,
        base: version,
        text: write(change(object, property, value)),
        sent: Date.now(),
    });
}


process.on('message', (message) => {
    if (message.type === 'start') {
        name = message.maker;
        objects = new Map(message.files.map(([path, text]) =>
            [path, { version: 0, object: JSON.parse(text) }]));

        for (const each of message.changes) {
            setTimeout(() => {
                queue.push(each);
                send();
            }, each.at);
        }
        return;
    }

    // Only one change is out at a time, so a refused one can't be overtaken by the next.
    if (message.type === 'taken') {
        const object = JSON.parse(message.text);
        objects.set(message.path, { version: message.version, object });

        if (message.maker !== name) {
            return;
        }
        queue.shift();
    }

    waiting = false;
    send();
});

process.on('disconnect', () => process.exit(0));
