// The makers: who is here and what each is working on, every change as it lands, and the changes still to come.

// How many changes the feed has shown, so a new one can arrive with a movement.
let told = changes.length;

function roster() {
    const others = makers.filter((maker) => maker.name !== "You");
    document.getElementById("presence").innerHTML = `<span class="dots">${others.map((maker) => dot(maker.name)).join("")}</span>${others.length} makers`;
    document.getElementById("roster").innerHTML = makers.map((maker) => `<li>${dot(maker.name)}<span class="name">${maker.name}</span><span class="job">${maker.job}</span><span class="on">${maker.on}</span></li>`).join("");
}

function entry(change) {
    const who = `<b>${change.maker}</b>`;
    const on = `<b>${change.on}</b>`;
    const sentences = {
        "object.set": `${who} set ${on} <code>${change.path}</code>`,
        "object.add": `${who} added <code>${change.path}</code> to ${on}`,
        "object.create": `${who} created ${on}`,
    };

    // When one maker's value replaces another's within a minute, the hub tells the maker who lost.
    const before = changes.findLast((other) => other.on === change.on && other.path === change.path && other.time < change.time);
    const replaced = "was" in change && before && before.maker !== change.maker && change.time - before.time < 60;

    return `<li>
        ${dot(change.maker)}<span class="what">${sentences[change.command]}</span><time>${clock(change.time)}</time>
        ${"was" in change ? `<span class="change"><span class="was">${shown(change.path, change.was)}</span>${icon("arrow-right", 12)}<span>${shown(change.path, change.now)}</span></span>` : ""}
        ${replaced ? `<span class="aside">Replaced ${before.maker === "You" ? "your" : before.maker + "'s"} ${shown(change.path, before.now)}, and ${before.maker === "You" ? "you were" : before.maker + " was"} told.</span>` : ""}
    </li>`;
}

function feed() {
    const list = document.getElementById("feed");
    list.innerHTML = changes.toReversed().map(entry).join("");
    if (changes.length > told) {
        // The new line fades in while the rest moves down by its height to make room.
        list.style.setProperty("--drop", `${list.firstElementChild.offsetHeight}px`);
        list.classList.remove("landing");
        list.offsetHeight;
        list.classList.add("landing");
    }
    told = changes.length;
}

const busy = () => held || document.querySelector(":popover-open") || panel.contains(document.activeElement);

// One of the changes scene.js holds in `coming` arrives every few seconds. It waits while a person is in the middle of one of their own.
function land() {
    if (!coming.length) return;
    if (busy()) return setTimeout(land, 1000);

    const next = coming.shift();
    const object = objects.find((object) => object.name === next.on);
    const was = object.values[next.path];
    makers.find((maker) => maker.name === next.maker).on = next.on;
    object.values[next.path] = next.now;
    flash(next.maker);
    record(next.maker, object, next.path, was);
    setTimeout(land, 7000);
}
