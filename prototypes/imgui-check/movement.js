// Photographs the approved page while it's being used, for moving.ps1: one field in five states, and the command box at four moments on
// its way out of the pill. Run by Playwright, with prototypes/editor served on 8791. It returns the light on the inspector's edge too.
async (page) => {
    const browser = await page.context().browser().browserType().launch({ ignoreDefaultArgs: ["--hide-scrollbars"], args: ["--window-size=1920,1080"] });
    const context = await browser.newContext({ viewport: null, reducedMotion: "no-preference", colorScheme: "dark" });
    const editor = await context.newPage();
    const shoot = (name) => editor.screenshot({ path: `C:/Orrery/prototypes/imgui-check/build/page-${name}.png`, caret: "initial" });
    // As in page.js, the makers' changes never arrive.
    await editor.addInitScript(() => {
        const later = window.setTimeout;
        window.setTimeout = (work, wait = 0, ...rest) => (wait > 1000 ? 0 : later(work, wait, ...rest));
    });
    await editor.goto("http://127.0.0.1:8791/index.html");
    // With no window the browser draws slowly, and the frame's springs can take several seconds to come to rest.
    const settled = () => editor.waitForFunction("!moving && springs.right.at === 1", null, { timeout: 60000 });
    await settled();
    await editor.evaluate("turn('left'); turn('bottom')");
    await settled();
    await editor.waitForTimeout(8000);

    const box = await editor.locator('[data-path="transform.position"] .x').boundingBox();
    const [x, y] = [box.x + 40, box.y + 14];
    await shoot("field-rest");
    await editor.mouse.move(x, y);
    await editor.waitForTimeout(300);
    await shoot("field-pointed");
    await editor.mouse.down();
    await editor.mouse.move(x + 20, y, { steps: 5 });
    await editor.waitForTimeout(300);
    await shoot("field-dragged");
    await editor.mouse.move(x, y, { steps: 5 });
    await editor.mouse.up();
    await editor.mouse.click(x, y);
    await editor.waitForTimeout(300);
    await shoot("field-chosen");
    await editor.keyboard.press("Home");
    await editor.keyboard.press("ArrowRight");
    await editor.keyboard.press("ArrowRight");
    await editor.waitForTimeout(100);
    await shoot("field-caret");
    await editor.keyboard.press("Escape");
    await editor.mouse.move(900, 900);

    // The spring's own path from nought, at the times moving.ps1 asks the window for.
    await editor.keyboard.press("Control+k");
    await editor.keyboard.type("la");
    await editor.evaluate("while (queue.length) draw({ timeRemaining: () => 50 })");
    await editor.waitForFunction("!palette.moving", null, { timeout: 60000 });
    await editor.waitForTimeout(500);
    for (const time of [40, 80, 130, 220]) {
        await editor.evaluate((time) => {
            const gone = palette.open.pull * time / 1000;
            Object.assign(palette.open, { at: 1 - (1 + gone) * Math.exp(-gone), speed: 0 });
            spread();
        }, time);
        await editor.waitForTimeout(100);
        await shoot(`opening-${time}`);
    }

    const edge = await editor.evaluate(() => edges.find((edge) => edge.surface.closest(".inspector")).lit);
    const size = await editor.evaluate(() => JSON.stringify(document.querySelector(".inspector").getBoundingClientRect()));
    await browser.close();
    return { edge, size, box };
}
