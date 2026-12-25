// Photographs the approved page's inspector while it's being used, in dark and light at 100%, for tests/editor/controls.ps1: at rest, a
// number under the pointer and then dragged, the slider held, the thumb 60 ms after Spot is pressed, and the bar about movement. Run by
// Playwright, with prototypes/editor served on 8791. page.js says why the browser is started the way it is.
async (page) => {
    for (const look of ["dark", "light"]) for (const motion of ["reduce", "no-preference"]) {
        const browser = await page.context().browser().browserType().launch({ ignoreDefaultArgs: ["--hide-scrollbars"], args: ["--force-device-scale-factor=1", "--window-size=1920,1080"] });
        const context = await browser.newContext({ viewport: null, reducedMotion: motion, colorScheme: "dark" });
        const editor = await context.newPage();
        const shoot = (name) => editor.screenshot({ path: `C:/Orrery/prototypes/imgui-check/build/page-controls-${name}-${look}.png` });
        // As in page.js, the makers' changes never arrive.
        await editor.addInitScript((look) => {
            localStorage.setItem("appearance", look);
            const later = window.setTimeout;
            window.setTimeout = (work, wait = 0, ...rest) => (wait > 1000 ? 0 : later(work, wait, ...rest));
        }, look);
        await editor.goto("http://127.0.0.1:8791/index.html");
        await editor.evaluate("turn('bottom')");
        await editor.waitForFunction("!moving", null, { timeout: 60000 });
        await editor.waitForTimeout(700);

        if (motion === "reduce") {
            await editor.mouse.move(900, 900);
            await shoot("rest");
            await editor.mouse.move(1690, 187);
            await shoot("pointed");
            await editor.mouse.down();
            await editor.mouse.move(1710, 187, { steps: 5 });
            await shoot("dragged");
            await editor.mouse.move(1690, 187, { steps: 5 });
            await editor.mouse.up();
            await editor.mouse.move(1694, 412);
            await editor.mouse.down();
            await editor.mouse.move(1734, 412, { steps: 5 });
            await shoot("slid");
        } else {
            // Every transition is stopped at one moment, as the browser has no say in when a picture is taken.
            await editor.mouse.move(1774, 340);
            await editor.waitForTimeout(1000);
            await editor.evaluate(() => {
                const row = document.querySelector('[data-path="light.kind"]');
                row.querySelector('[data-choice="spot"]').click();
                for (const each of row.getAnimations({ subtree: true })) {
                    each.pause();
                    each.currentTime = 60;
                }
            });
            await shoot("sliding");
        }
        await browser.close();
    }
}
