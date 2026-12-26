// Serves prototypes/editor on http://127.0.0.1:8791 for page.js, since Playwright won't open a page from disk.
//   node prototypes/imgui-check/serve.mjs
import { createReadStream, existsSync, statSync } from "node:fs";
import { createServer } from "node:http";
import { extname, join, resolve, sep } from "node:path";

const root = resolve(import.meta.dirname, "../editor");
// The room's picture is the editor's own, and the one file served from outside the prototype's folder.
const room = "/editor/ui/sample/front-room.png";
const kinds = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".png": "image/png" };

createServer((request, response) => {
    const path = new URL(request.url, "http://127.0.0.1").pathname;
    const file = path === room ? join(root, "../..", room) : resolve(join(root, path));
    if ((path !== room && !file.startsWith(root + sep)) || !existsSync(file) || !statSync(file).isFile()) return response.writeHead(404).end();
    response.writeHead(200, { "content-type": kinds[extname(file)] ?? "application/octet-stream" });
    createReadStream(file).pipe(response);
}).listen(8791, "127.0.0.1");
