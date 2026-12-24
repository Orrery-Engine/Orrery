// The shelf's three pages: content, the timeline and the console. Each has a row of controls of its own beside the tabs.

const tabs = {
    chosen: "content",
    names: ["content", "timeline", "console"],

    // Brings one page in from the side it is on, while the last one leaves by the other.
    show(name) {
        if (!wanted.bottom) turn("bottom");
        if (name === tabs.chosen) return;
        const way = Math.sign(tabs.names.indexOf(name) - tabs.names.indexOf(tabs.chosen));
        tabs.chosen = name;
        for (const button of tabbar.querySelectorAll("button")) {
            button.setAttribute("aria-selected", button.dataset.tab === name);
            button.tabIndex = button.dataset.tab === name ? 0 : -1;
        }
        glide(tabbar);
        if (name !== "timeline") preview.stop();

        for (const page of document.querySelectorAll(".shelf [data-page]")) {
            for (const movement of page.getAnimations()) if (movement.id === "paging") movement.cancel();
            const arrives = page.dataset.page === name;
            const leaves = !arrives && !page.hidden && !page.classList.contains("leaving");
            page.classList.remove("leaving");
            page.hidden = !arrives;
            page.inert = !arrives;
            if (calm.matches) continue;
            const how = { id: "paging", easing: "cubic-bezier(0.2, 0.8, 0.2, 1)" };
            if (arrives) page.animate([{ opacity: 0, transform: `translateX(${way * 36}px)` }, {}], { ...how, duration: 280 });
            if (!leaves) continue;
            page.hidden = false;
            page.classList.add("leaving");
            page.animate([{}, { opacity: 0, transform: `translateX(${way * -36}px)` }], { ...how, duration: 150 }).onfinish = () => {
                page.classList.remove("leaving");
                page.hidden = true;
            };
        }
        // A row that has been hidden had no width to place its thumb by.
        for (const segments of document.querySelectorAll(`.shelf [data-page="${name}"] .segments`)) glide(segments, true);
        arrange();
        if (name === "console") logbook.write();
    },
};

const tabbar = document.getElementById("tabs");

tabbar.addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (button) tabs.show(button.dataset.tab);
});
tabbar.addEventListener("keydown", (event) => {
    const next = neighbour([...tabbar.querySelectorAll("button")], event.target.closest("button"), event.key);
    if (!next) return;
    event.preventDefault();
    next.focus();
    tabs.show(next.dataset.tab);
});
