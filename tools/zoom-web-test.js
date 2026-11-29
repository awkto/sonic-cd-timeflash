// Headless-browser check of the zoom out (#52) on the web build (run on the build droplet, dist/web-bundled served locally).
// usage: node tools/zoom-web-test.js <url> <outdir>     env: CHROME, PUPPETEER (as tools/wasm-test.js)
// Zoom setting (?zoom=, Display > Zoom, written into settings.ini at Play), the toolbar Zoom button, the V key in the game (the
// page follows), the canvas size stays the same while the game size changes, console errors.
const puppeteer = require(process.env.PUPPETEER || "puppeteer");
const fs = require("fs");
const [url, out] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
setTimeout(() => { console.log("WATCHDOG"); process.exit(3); }, 300000);
let fail = 0;
const check = (ok, what) => { console.log((ok ? "ok:   " : "FAIL: ") + what); if (!ok) fail = 1; };
(async () => {
  const browser = await puppeteer.launch({
    executablePath: process.env.CHROME, headless: "shell",
    args: ["--no-sandbox", "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--autoplay-policy=no-user-gesture-required", "--mute-audio", "--window-size=1200,900"],
  });
  const logs = [], errors = [];
  const page = await browser.newPage();
  await page.setViewport({ width: 1200, height: 900 });
  page.on("console", (m) => { logs.push(m.text()); if (m.type() === "error") errors.push(m.text()); });
  page.on("pageerror", (e) => errors.push("pageerror: " + e.message));
  const shot = async (n) => { await page.screenshot({ path: `${out}/${n}.png` }); console.log("shot", n); };
  const zl = () => logs.filter((l) => /TF: zoom/.test(l));
  const canvas = () => page.$eval("#canvas", (c) => { const r = c.getBoundingClientRect(); return [Math.round(r.width), Math.round(r.height), c.width, c.height].join("x"); });
  const btn = () => page.$eval("#zoombtn .v", (e) => e.textContent);
  // the game picture alone, as the engine shows it
  const gameShot = async (n) => { const c = await page.$("#canvas"); await c.screenshot({ path: `${out}/${n}.png` }); console.log("shot", n); };

  await page.goto(url + (url.includes("?") ? "&" : "?") + "zoom=1", { waitUntil: "load" });
  await page.waitForFunction("window.__tfReady", { timeout: 180000 });
  check((await page.$eval("#zoom", (e) => e.value)) === "1" && (await btn()) === "Zoom 1", "?zoom=1 selects Zoom 1 (select + toolbar button)");
  await shot("z1-startrow");
  await page.click("#play");
  await sleep(1500);
  await page.focus("#canvas");
  await sleep(9000);
  const ini = await page.evaluate(() => Module.FS.readFile("/game/settings.ini", { encoding: "utf8" }).split("\n").filter((l) => /^Zoom=/.test(l)).join(" "));
  check(ini === "Zoom=1", "settings.ini at Play: " + ini);
  const c0 = await canvas();
  console.log("canvas (css w x h x backing w x h):", c0, "| engine:", zl().join(" | "));
  // into a zone: the page starts at StartStage (Title by default); the harness of the page is the URL ?list=1&pos=0 used by the caller
  await gameShot("z2-zoom1");
  check(zl().some((l) => /zoom 1: screen \d+x300/.test(l)), "the zone runs at Zoom 1 (300 lines)");

  // the V key in the game: Zoom 1 -> Zoom 2, the page follows
  await page.keyboard.press("KeyV");
  await sleep(1500);
  check(zl().some((l) => /zoom 2: screen \d+x360/.test(l)), "V: Zoom 2 (360 lines)");
  check((await btn()) === "Zoom 2" && (await page.$eval("#zoom", (e) => e.value)) === "2", "the page follows V (button " + (await btn()) + ")");
  check((await canvas()) === c0, "canvas size unchanged: " + (await canvas()));
  await gameShot("z3-zoom2-key");

  // the toolbar button: Zoom 2 -> Default
  await page.click("#zoombtn");
  await sleep(1500);
  check(zl().some((l) => /zoom 0: screen \d+x240/.test(l)), "toolbar button: Default (240 lines)");
  check((await btn()) === "Default", "button shows Default");
  check((await canvas()) === c0, "canvas size unchanged: " + (await canvas()));
  await gameShot("z4-default-button");

  // Shift+V back: Default -> Zoom 2
  await page.focus("#canvas");
  await page.keyboard.down("Shift"); await page.keyboard.press("KeyV"); await page.keyboard.up("Shift");
  await sleep(1500);
  check((await btn()) === "Zoom 2", "Shift+V goes back: " + (await btn()));
  // run right for a bit at Zoom 2
  await page.keyboard.down("ArrowRight"); await sleep(2500); await page.keyboard.up("ArrowRight");
  await gameShot("z5-zoom2-run");
  // a time travel at Zoom 2 (Rings/Free: A = one period back costs rings in Rings; use the debug key 2 = Past)
  await page.keyboard.press("Digit2");
  await sleep(700);
  await gameShot("z6-zoom2-travel-mid");
  await sleep(2500);
  await gameShot("z7-zoom2-past");
  console.log("swap lines:", logs.filter((l) => /TF: (swap|transition)/.test(l)).slice(-3).join(" | "));
  await shot("z8-page");
  console.log("zoom log:", zl().join(" | "));
  check(errors.length === 0, "console errors: " + (errors.length ? errors.slice(0, 5).join(" | ") : "none"));
  await browser.close();
  console.log("RESULT: " + (fail ? "FAIL" : "PASS"));
  process.exit(fail);
})().catch((e) => { console.log("ERROR", e); process.exit(2); });
