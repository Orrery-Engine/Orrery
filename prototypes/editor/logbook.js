// The console in the shelf: what the runner, the checks and the hub have said, oldest first. A message about a value leads to it.

const logbook = {
    list: document.getElementById("lines"),
    levels: document.getElementById("levels"),
    finder: document.getElementById("comb"),
    // Which messages are showing: "all", "error" or "warning".
    level: "all",
    // The errors somebody has had in front of them. The tab keeps its red dot until that's all of them.
    seen: new Set(),

    fits(message) {
        const typed = logbook.finder.value.trim().toLowerCase();
        return (logbook.level === "all" || message.level === logbook.level) && `${message.from} ${message.text}`.toLowerCase().includes(typed);
    },

    // `adding` is for a message that has only now been said. Somebody reading further up keeps their place, and their line the focus.
    write(adding = false) {
        // While it's out of sight there is only the dot on its tab to see to.
        if (tabs.chosen !== "console") return logbook.look();
        for (const button of logbook.levels.querySelectorAll("button")) {
            const { level } = button.dataset;
            button.setAttribute("aria-checked", level === logbook.level);
            button.tabIndex = level === logbook.level ? 0 : -1;
            button.querySelector("span").textContent = level === "all" ? messages.length : messages.filter((message) => message.level === level).length;
        }
        glide(logbook.levels);

        const { list } = logbook;
        const reading = adding && list.scrollHeight - list.scrollTop - list.clientHeight > 8 ? list.scrollTop : null;
        const focused = document.activeElement.closest?.("#lines li")?.dataset.index;
        const found = messages.filter(logbook.fits);
        list.innerHTML = found.map(spoken).join("") || `<li class="none">${logbook.finder.value.trim() ? `No message says “${safe(logbook.finder.value.trim())}”.` : `No ${logbook.level}s.`}</li>`;
        const leads = list.querySelectorAll("button");
        leads.forEach((lead, index) => (lead.tabIndex = index === leads.length - 1 ? 0 : -1));
        list.scrollTop = reading ?? list.scrollHeight;
        if (focused) list.querySelector(`[data-index="${focused}"] button`)?.focus({ preventScroll: true });
        logbook.look();
    },

    // Counts the errors that can be seen where the list is scrolled to now.
    look() {
        const frame = logbook.list.getBoundingClientRect();
        if (tabs.chosen === "console" && wanted.bottom) {
            for (const row of logbook.list.querySelectorAll(".error")) {
                const box = row.getBoundingClientRect();
                if (box.top + box.bottom > frame.top * 2 && box.top + box.bottom < frame.bottom * 2) logbook.seen.add(messages[row.dataset.index]);
            }
        }
        const missed = messages.filter((message) => message.level === "error" && !logbook.seen.has(message)).length;
        const alert = tabbar.querySelector(".alert");
        alert.classList.toggle("seen", !missed);
        alert.title = `${missed} new ${missed === 1 ? "error" : "errors"}`;
    },
};

// Says something in the console. `about` can name its level, and the object and the value it's about.
function log(from, text, about = {}) {
    messages.push({ time: present(), from, text, ...about });
    logbook.write(true);
    if (tabs.chosen === "console" && !calm.matches && logbook.fits(messages.at(-1))) logbook.list.lastElementChild.animate([{ opacity: 0, transform: "translateY(8px)" }, {}], { duration: 220, easing: "cubic-bezier(0.2, 0.8, 0.2, 1)" });
}

function spoken(message) {
    const { level, on } = message;
    const [, code, rest] = message.text.match(/^(?:([a-zA-Z]+): )?(.*)$/);
    // Paths, files and commands are set as they are in the feed.
    const text = `${code ? `<code class="code">${code}</code> ` : ""}${safe(rest).replace(/\b[a-z]\w*\.[a-z]\w*\b/g, (name) => `<code>${name}</code>`)}`;
    const inside = `<span class="level">${level ? icon(level === "error" ? "warning-circle" : level, 14) : ""}</span><time>${clock(message.time)}</time><span class="from">${message.from}</span><span class="text">${text}</span>`;
    const lead = on ? `<button title="Show ${on} ${message.path ?? ""}">${inside}${icon("caret-right", 12)}</button>` : `<div>${inside}</div>`;
    return `<li class="${level ?? ""}" data-index="${messages.indexOf(message)}">${lead}</li>`;
}

logbook.list.addEventListener("click", (event) => {
    const lead = event.target.closest("button");
    if (!lead) return;
    const { on, path } = messages[lead.parentElement.dataset.index];
    const object = objects.find((object) => object.name === on);
    if (object) attend(object, path);
    else tell(`${on} isn't in the scene any more.`);
});
// Up and down go between the messages that lead somewhere.
logbook.list.addEventListener("keydown", (event) => {
    const leads = [...logbook.list.querySelectorAll("button")];
    const next = neighbour(leads, event.target, { ArrowUp: "ArrowLeft", ArrowDown: "ArrowRight" }[event.key] ?? event.key);
    if (!next) return;
    event.preventDefault();
    leads.forEach((lead) => (lead.tabIndex = lead === next ? 0 : -1));
    next.focus();
});
logbook.list.addEventListener("scroll", logbook.look);

function sieve(level) {
    logbook.level = level;
    logbook.write();
}
logbook.levels.addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (button) sieve(button.dataset.level);
});
logbook.levels.addEventListener("keydown", (event) => {
    const next = neighbour([...logbook.levels.querySelectorAll("button")], event.target, event.key);
    if (!next) return;
    event.preventDefault();
    sieve(next.dataset.level);
    logbook.levels.querySelector('[aria-checked="true"]').focus();
});
logbook.finder.addEventListener("input", () => logbook.write());
logbook.finder.addEventListener("keydown", (event) => {
    if (event.key !== "Escape") return;
    if (!logbook.finder.value) return logbook.finder.blur();
    logbook.finder.value = "";
    logbook.write();
});
