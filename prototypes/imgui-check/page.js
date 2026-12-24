// Photographs the approved page for the comparison, in dark and light, at 100% and 150%, with the command box shut and open. Run by
// Playwright, with prototypes/editor served on 8791.
async (page) => {
    for (const scale of [1, 1.5]) for (const look of ["dark", "light"]) {
        // Playwright's own deviceScaleFactor lays the page out at 100% and enlarges it, which leaves edges between pixels. Started
        // with this flag, the browser lays it out for the screen it has, as it does on a laptop set to 150%.
        // Playwright also hides scrollbars unless told not to, and the command box has one.
        const browser = await page.context().browser().browserType().launch({ ignoreDefaultArgs: ["--hide-scrollbars"], args: [`--force-device-scale-factor=${scale}`, "--window-size=1920,1080"] });
        const context = await browser.newContext({ viewport: null, reducedMotion: "reduce", colorScheme: "dark" });
        const editor = await context.newPage();
        const shoot = (name) => editor.screenshot({ path: `C:/Orrery/prototypes/imgui-check/build/page-${name}-${look}-${scale * 100}.png`, scale: "device" });
        // The makers start changing things about three seconds in, so timers that long never fire and the page stays as it opened.
        await editor.addInitScript((look) => {
            localStorage.setItem("appearance", look);
            const later = window.setTimeout;
            window.setTimeout = (work, wait = 0, ...rest) => (wait > 1000 ? 0 : later(work, wait, ...rest));
        }, look);
        await editor.goto("http://127.0.0.1:8791/index.html");
        // The native window has no scene list and no shelf. With them put away here too, the same part of the room is behind the box.
        await editor.evaluate("turn('left'); turn('bottom')");
        await editor.waitForTimeout(700);
        await shoot("inspector");
        const lumens = await editor.evaluate(() => document.querySelector('[data-path="light.lumens"] input').value);

        await editor.keyboard.press("Control+k");
        await editor.keyboard.type("la");
        // The small pictures wait for the page to be idle, which a browser with no window never says it is, so they're drawn now.
        await editor.evaluate("while (queue.length) draw({ timeRemaining: () => 50 })");
        await editor.waitForTimeout(500);
        await shoot("palette");
        await browser.close();
        if (lumens !== "450") throw new Error(`Lumens had moved to ${lumens} at ${scale}.`);
    }
}
