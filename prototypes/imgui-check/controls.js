// Photographs the approved page's inspector while it's being used, in dark and light at 100%, for tests/editor/controls.ps1: at rest, a
// number under the pointer and then dragged, the slider held, the thumb 60 ms after Spot is pressed, the bar about movement, and a number
// being typed in. Then the patch of colour under the pointer, its field being typed in, and the picker open and held. Those with typing
// and the picker are taken at 150% too. Run by Playwright, with prototypes/editor served on 8791. page.js says why the browser is started
// the way it is.
async (page) => {
    for (const scale of [1, 1.5]) for (const look of ["dark", "light"]) for (const motion of ["reduce", "no-preference"]) {
        // Only the typing and the picker are wanted at 150%.
        if (scale !== 1 && motion !== "reduce") continue;
        const browser = await page.context().browser().browserType().launch({ ignoreDefaultArgs: ["--hide-scrollbars"], args: [`--force-device-scale-factor=${scale}`, "--window-size=1920,1080"] });
        const context = await browser.newContext({ viewport: null, reducedMotion: motion, colorScheme: "dark" });
        const editor = await context.newPage();
        const shoot = (name) => editor.screenshot({ path: `C:/Orrery/prototypes/imgui-check/build/page-controls-${name}-${look}${scale === 1 ? "" : "-150"}.png`, scale: "device", caret: "initial" });
        // As in page.js, the makers' changes never arrive.
        await editor.addInitScript((look) => {
            localStorage.setItem("appearance", look);
            const later = window.setTimeout;
            window.setTimeout = (work, wait = 0, ...rest) => (wait > 1000 ? 0 : later(work, wait, ...rest));
        }, look);
        const open = async () => {
            await editor.goto("http://127.0.0.1:8791/index.html");
            await editor.evaluate("turn('bottom')");
            await editor.waitForFunction("!moving", null, { timeout: 60000 });
            await editor.waitForTimeout(700);
        };
        await open();

        const type = async () => {
            await editor.mouse.move(1690, 187);
            await editor.mouse.down();
            await editor.mouse.up();
            await editor.mouse.move(900, 900);
            await editor.waitForTimeout(500);
            await shoot("focused");
            // Held lit, or the picture can catch the caret in its dark half.
            await editor.addStyleTag({ content: "input { caret-animation: manual }" });
            await editor.keyboard.type("3.75");
            await editor.keyboard.press("ArrowLeft");
            await editor.waitForTimeout(300);
            await shoot("caret");
            await editor.keyboard.press("Escape");
        };

        // On a page that's as it opened, since the picker covers other fields.
        const pick = async () => {
            await open();
            await editor.mouse.click(1780, 376);
            await editor.mouse.move(900, 900);
            await editor.waitForTimeout(300);
            await shoot("hex");
            await editor.keyboard.press("Escape");
            await editor.mouse.move(1666, 376);
            await editor.waitForTimeout(300);
            await shoot("patch");
            await editor.mouse.click(1666, 376);
            await editor.mouse.move(900, 900);
            await editor.waitForTimeout(300);
            await shoot("picker");
            await editor.mouse.move(1820, 442);
            await editor.mouse.down();
            await editor.waitForTimeout(300);
            await shoot("picked");
            await editor.mouse.up();
        };

        if (motion === "reduce" && scale !== 1) {
            await type();
            await pick();
        } else if (motion === "reduce") {
            await editor.mouse.move(900, 900);
            await shoot("rest");
            await editor.mouse.move(1690, 187);
            await shoot("pointed");
            await editor.mouse.down();
            await editor.mouse.move(1710, 187, { steps: 5 });
            await shoot("dragged");
            await editor.mouse.move(1690, 187, { steps: 5 });
            await editor.mouse.up();
            await type();
            await editor.mouse.move(1694, 412);
            await editor.mouse.down();
            await editor.mouse.move(1734, 412, { steps: 5 });
            await shoot("slid");
            await editor.mouse.up();
            await pick();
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
