// Whether anything moves. The page follows Windows until the person says otherwise, and what they said is remembered.
// It is read in the page's head, before anything is drawn, so a page that keeps still never starts to move.

const calm = {
    system: matchMedia("(prefers-reduced-motion: reduce)"),
    choice: "system",
    get matches() {
        return this.choice === "system" ? this.system.matches : this.choice === "off";
    },
};

// A browser can refuse a page opened from disk its storage. Then the choice lasts until the page is closed.
try {
    calm.choice = localStorage.getItem("movement") ?? "system";
} catch {}

function settle() {
    document.documentElement.classList.toggle("calm", calm.matches);
    const quiet = document.getElementById("quiet");
    if (!quiet) return;
    quiet.hidden = !(calm.choice === "system" && calm.system.matches);
    for (const button of document.querySelectorAll("[data-movement]")) button.setAttribute("aria-checked", button.dataset.movement === calm.choice);
}

function choose(movement) {
    const was = calm.matches;
    calm.choice = movement;
    try {
        localStorage.setItem("movement", movement);
    } catch {}
    settle();
    glide(document.querySelector("#settings [aria-label='Movement']"));
    if (was && !calm.matches) replay();
}

settle();
calm.system.addEventListener("change", settle);

document.addEventListener("DOMContentLoaded", () => {
    const settings = document.getElementById("settings");
    settle();
    document.getElementById("move").addEventListener("click", () => choose("on"));
    document.getElementById("leave").addEventListener("click", () => choose("off"));
    settings.addEventListener("click", (event) => {
        const button = event.target.closest("[data-movement]");
        if (button) choose(button.dataset.movement);
    });
    // A closed panel has no width to place the thumbs by.
    settings.addEventListener("toggle", (event) => {
        if (event.newState === "open") for (const segments of settings.querySelectorAll(".segments")) glide(segments, true);
    });
});
