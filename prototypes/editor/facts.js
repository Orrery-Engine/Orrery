// What the inspector shows for an asset: a larger picture, a few facts true to its kind, and the objects in the scene that use it.
// Nothing here can be changed yet, so the facts are words on the panel and never look like fields.

// An asset an object can name in one of its values, by that name.
const named = (name) => assets.find((asset) => asset.name === name);

// The facts that can be worked out from what the asset is.
const worked = {
    colour: (asset) => ({ Hex: `#${hex(asset.colour)}`, RGB: asset.colour.map((part) => Math.round(part * 255)).join(", ") }),
    light: (asset) => ({ Colour: `<i class="swatch" style="--paint: ${paint(asset.colour)}"></i>#${hex(asset.colour)}` }),
    sound: (asset) => ({ Length: `${asset.length.toFixed(1)} s` }),
    prefab: (asset) => ({ Holds: asset.holds.join(", ") }),
    timeline: (asset) => ({ Length: `${asset.length} s`, Tracks: asset.tracks.length, Keys: asset.tracks.reduce((sum, track) => sum + track.keys.length, 0) }),
};

function describe(asset) {
    const before = shell.offsetHeight;
    const facts = { ...worked[asset.kind]?.(asset), ...asset.facts };
    panel.innerHTML = `<div class="shown">${still(asset, { large: true })}</div>
        <div class="title"><div><h2>${asset.name}</h2><span>${titled(sort(asset).one)}</span></div></div>
        <section class="part"><dl>${Object.entries(facts).map(([name, fact]) => `<dt>${name}</dt><dd>${fact}</dd>`).join("")}</dl></section>
        ${asset.name === timeline.name ? `<button class="unroll">${icon("sidebar-simple", 14, "turned")}Open the timeline</button>` : ""}
        <section class="part used"><h3>Used by</h3><ul></ul></section>`;
    use(asset);
    panel.scrollTop = 0;
    develop(panel);
    grow(before);
}

// Lists the objects that use an asset. It is asked again after every change to the scene, and only redraws when the answer is new,
// so a button that has the focus keeps it.
function use(asset) {
    const list = panel.querySelector(".used ul");
    const found = users(asset);
    const ids = found.map((object) => object.id).join(" ");
    if (list.dataset.ids === ids) return;
    list.dataset.ids = ids;
    list.innerHTML = found.map((object) => `<li><button class="user" data-id="${object.id}">${portrait(object)}<span>${object.name}</span>${icon("caret-right", 12)}</button></li>`).join("") || `<li class="unused">Nothing in this scene uses it yet.</li>`;
}

panel.addEventListener("click", (event) => {
    if (event.target.closest(".unroll")) return tabs.show("timeline");
    const user = event.target.closest(".user");
    if (!user) return;
    const object = picked(user);
    select(object);
    // The button has gone. Somebody on the keyboard goes on from the object's row in the scene list.
    if (!event.detail) document.querySelector(`.row[data-id="${object.id}"]`).focus();
});
