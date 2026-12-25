// Photographs the approved page for the light on its panels, in dark and light, at 100% and 150%, with the scene list showing, the
// shelf away and the command box open, which is what the editor's own sample draws. page.js takes the rest and says why the browser is
// started the way it is. Run by Playwright, with prototypes/editor served on 8791.
async (page) => {
    for (const scale of [1, 1.5]) for (const look of ["dark", "light"]) {
        const browser = await page.context().browser().browserType().launch({ ignoreDefaultArgs: ["--hide-scrollbars"], args: [`--force-device-scale-factor=${scale}`, "--window-size=1920,1080"] });
        const context = await browser.newContext({ viewport: null, reducedMotion: "reduce", colorScheme: "dark" });
        const editor = await context.newPage();
        // The makers start changing things about three seconds in, so timers that long never fire and the page stays as it opened.
        await editor.addInitScript((look) => {
            localStorage.setItem("appearance", look);
            const later = window.setTimeout;
            window.setTimeout = (work, wait = 0, ...rest) => (wait > 1000 ? 0 : later(work, wait, ...rest));
        }, look);
        await editor.goto("http://127.0.0.1:8791/index.html");
        await editor.evaluate("turn('bottom')");
        await editor.waitForTimeout(700);
        await editor.keyboard.press("Control+k");
        await editor.waitForTimeout(500);
        await editor.screenshot({ path: `C:/Orrery/prototypes/imgui-check/build/page-edge-${look}-${scale * 100}.png`, scale: "device" });
        await browser.close();
    }
}
