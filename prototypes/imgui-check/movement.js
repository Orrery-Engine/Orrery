// Photographs the approved page while it's being used, for moving.ps1: the inspector's edge in the scene list's light, one field in
// five states, and the command box at four moments on its way out of the pill. Run by Playwright, with prototypes/editor served on 8791.
// It returns the light on the two edges, which surface.cpp holds as fixed numbers.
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
    await editor.waitForTimeout(8000);

    // With nothing put away, the scene list's edge is beside the brightest part of the room. The inspector is given its light for one
    // picture, then its own back.
    const light = await editor.evaluate(() => {
        const of = (panel) => edges.find((edge) => edge.surface.closest(panel));
        const own = of(".inspector");
        const lit = { scene: of(".scene").lit, inspector: own.lit };
        // The candles flicker, and each time they do the page writes every edge in `edges` again, so this one is taken out meanwhile.
        edges.splice(edges.indexOf(own), 1);
        own.surface.style.setProperty("--lit", lit.scene);
        window.taken = own;
        return lit;
    });
    await editor.waitForTimeout(500);
    await shoot("edge");
    await editor.evaluate((own) => {
        window.taken.surface.style.setProperty("--lit", own);
        edges.push(window.taken);
    }, light.inspector);

    await editor.evaluate("turn('left'); turn('bottom')");
    await settled();
    await editor.waitForTimeout(500);

    const field = editor.locator('[data-path="transform.position"] .x');
    const box = await field.boundingBox();
    const [x, y] = [box.x + 40, box.y + 14];
    // The fill eases in, and a browser with no window can take far longer over it than the 150 ms it asks for.
    const handle = await field.elementHandle();
    const lit = () => editor.waitForFunction((element) => getComputedStyle(element).backgroundColor === "rgba(255, 255, 255, 0.1)", handle, { timeout: 60000 });
    await shoot("field-rest");
    await editor.mouse.move(x, y);
    await lit();
    await shoot("field-pointed");
    await editor.mouse.down();
    await editor.mouse.move(x + 20, y, { steps: 5 });
    await lit();
    await shoot("field-dragged");
    await editor.mouse.move(x, y, { steps: 5 });
    await editor.mouse.up();
    await editor.mouse.click(x, y);
    await lit();
    await editor.waitForTimeout(300);
    await shoot("field-chosen");
    // Held lit, or the picture can catch the caret in its dark half.
    await editor.addStyleTag({ content: "input { caret-animation: manual }" });
    await editor.keyboard.press("Home");
    await editor.keyboard.press("ArrowRight");
    await editor.keyboard.press("ArrowRight");
    await editor.waitForTimeout(300);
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

    await browser.close();
    return light;
}
