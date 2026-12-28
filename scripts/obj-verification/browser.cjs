const assert = require("node:assert/strict");
const { once } = require("node:events");
const { readFileSync } = require("node:fs");
const { createServer } = require("node:http");
const path = require("node:path");
const { chromium } = require("playwright");

async function verify() {
	const files = new Map([
		[
			"/",
			[
				"text/html",
				'<!doctype html><title>Dune OBJ verification</title><div id="mesh" style="position:fixed;inset:0"></div>',
			],
		],
		[
			"/viewer.js",
			[
				"text/javascript",
				readFileSync(
					path.join(
						__dirname,
						"node_modules/online-3d-viewer/build/engine/o3dv.min.js",
					),
				),
			],
		],
		["/transverse.obj", ["text/plain", readFileSync("transverse.obj")]],
	]);
	const server = createServer((req, res) => {
		const file = files.get(req.url);
		if (!file) return res.writeHead(404).end();
		res.writeHead(200, { "Content-Type": file[0] }).end(file[1]);
	});
	server.listen(0, "127.0.0.1");
	let browser;
	try {
		await once(server, "listening");
		browser = await chromium.launch({
			args: [
				"--use-gl=angle",
				"--use-angle=swiftshader",
				"--enable-unsafe-swiftshader",
			],
		});
		const page = await browser.newPage({
			viewport: { width: 1100, height: 770 },
		});
		const errors = [];
		page.on("pageerror", (error) => errors.push(error.message));
		await page.goto(`http://127.0.0.1:${server.address().port}/`);
		await page.addScriptTag({ url: "/viewer.js" });
		const counts = await page.evaluate(
			() =>
				new Promise((resolve) => {
					window.viewer = new OV.EmbeddedViewer(
						document.querySelector("#mesh"),
						{
							backgroundColor: new OV.RGBAColor(240, 241, 243, 255),
							onModelLoaded() {
								const model = window.viewer.GetModel();
								resolve([
									model.MeshCount(),
									model.VertexCount(),
									model.TriangleCount(),
								]);
							},
						},
					);
					window.viewer.LoadModelFromUrlList(["/transverse.obj"]);
				}),
		);
		assert.deepEqual(counts, [1, 65536, 130050]);
		const camera = () =>
			page.evaluate(() =>
				JSON.stringify(window.viewer.GetViewer().GetCamera()),
			);
		const initial = await camera();
		await page.screenshot({ path: "browser-initial.png" });
		await page.mouse.move(550, 385);
		await page.mouse.down();
		await page.mouse.move(665, 440, { steps: 12 });
		await page.mouse.up();
		await page.waitForFunction(
			(before) =>
				JSON.stringify(window.viewer.GetViewer().GetCamera()) !== before,
			initial,
		);
		const orbit = await camera();
		await page.mouse.wheel(0, -190);
		await page.waitForFunction(
			(before) =>
				JSON.stringify(window.viewer.GetViewer().GetCamera()) !== before,
			orbit,
		);
		await page.screenshot({ path: "browser-orbit.png" });
		assert.deepEqual(errors, []);
		console.log(
			`Chromium ${browser.version()}: mesh counts ${counts.join(", ")}; orbit and zoom changed the camera`,
		);
	} finally {
		try {
			await browser?.close();
		} finally {
			server.close();
		}
	}
}

verify().catch((error) => {
	console.error(error);
	process.exitCode = 1;
});
