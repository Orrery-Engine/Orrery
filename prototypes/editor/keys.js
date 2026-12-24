// The editor's keys. Each one calls the same function as the button that does the same thing. Tab and Escape belong to the frame and
// are in stage.js, and Ctrl+K belongs to the command palette, in palette.js.

const plain = {
    q: () => tools.pick("select"),
    w: () => tools.pick("move"),
    e: () => tools.pick("rotate"),
    r: () => tools.pick("scale"),
    f: focus,
};

document.addEventListener("keydown", (event) => {
    // A letter typed into a field is a letter, and a field undoes its own typing.
    if (event.defaultPrevented || held || wanted.playing || document.activeElement.matches("input") || document.querySelector(":popover-open")) return;
    const key = event.key.toLowerCase();

    if ((event.ctrlKey || event.metaKey) && !event.altKey) {
        const again = (key === "z" && event.shiftKey) || (key === "y" && !event.shiftKey);
        if (!again && key !== "z") return;
        event.preventDefault();
        return again ? past.redo() : past.undo();
    }
    if (event.altKey || event.shiftKey || event.repeat || !plain[key]) return;
    event.preventDefault();
    plain[key]();
});

document.getElementById("focus").addEventListener("click", focus);

// A button pressed with the pointer gives the keys back to the editor, or the next key would ring it.
document.addEventListener("click", (event) => {
    if (event.detail && event.target.closest(".view button, .bar button, .scene > header button, #tabs button, .transport button")) document.activeElement.closest("button")?.blur();
});
