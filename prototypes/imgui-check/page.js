// Photographs the approved page at 100% and 150% for the comparison. Run by Playwright, with prototypes/editor served on 8791.
async (page) => {
    for (const scale of [1, 1.5]) {
        // Playwright's own deviceScaleFactor lays the page out at 100% and enlarges it, which leaves edges between pixels. Started
        // with this flag, the browser lays it out for the screen it has, as it does on a laptop set to 150%.
        const browser = await page.context().browser().browserType().launch({ args: [`--force-device-scale-factor=${scale}`, "--window-size=1920,1080", "--hide-scrollbars"] });
        const context = await browser.newContext({ viewport: null, reducedMotion: "reduce", colorScheme: "dark" });
        const editor = await context.newPage();
        // The makers start changing things about three seconds in, so timers that long never fire and the page stays as it opened.
        await editor.addInitScript(() => {
            const later = window.setTimeout;
            window.setTimeout = (work, wait = 0, ...rest) => (wait > 1000 ? 0 : later(work, wait, ...rest));
        });
        await editor.goto("http://127.0.0.1:8791/index.html");
        await editor.waitForTimeout(700);
        await editor.screenshot({ path: `C:/Orrery/prototypes/imgui-check/build/page-${scale * 100}.png`, scale: "device" });
        const lumens = await editor.evaluate(() => document.querySelector('[data-path="light.lumens"] input').value);
        await browser.close();
        if (lumens !== "450") throw new Error(`Lumens had moved to ${lumens} at ${scale}.`);
    }
}
