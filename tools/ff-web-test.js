// Headless-browser check of #32 / #33 on the web build (run on the build droplet, dist/web-bundled served locally).
// usage: node tools/ff-web-test.js <url> <outdir>     env: CHROME, PUPPETEER (as tools/wasm-test.js)
// Fast-forward speed dropdown + Skip act end checkbox (written into settings.ini at Play), hold Tab, hold the page button,
// live speed change, Tab keeps the focus on the game, console errors.
const puppeteer = require(process.env.PUPPETEER || "puppeteer");
const fs = require("fs");
const [url, out] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
setTimeout(() => { console.log("WATCHDOG"); process.exit(3); }, 240000);
(async () => {
  const browser = await puppeteer.launch({
    executablePath: process.env.CHROME, headless: true,
    args: ["--no-sandbox", "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--autoplay-policy=no-user-gesture-required", "--mute-audio", "--window-size=1200,900"],
  });
  const logs = [], errors = [];
  const page = await browser.newPage();
  await page.setViewport({ width: 1200, height: 900 });
  page.on("console", (m) => { logs.push(m.text()); if (m.type() === "error") errors.push(m.text()); });
  page.on("pageerror", (e) => errors.push("pageerror: " + e.message));
  const shot = async (n) => { await page.screenshot({ path: `${out}/${n}.png` }); console.log("shot", n); };
  const ff = () => logs.filter((l) => /TF: fast-forward|skip act end/.test(l));
  await page.goto(url, { waitUntil: "load" });
  await page.waitForFunction("window.__tfReady", { timeout: 180000 });
  console.log("defaults: speed", await page.$eval("#ffspeed", (e) => e.value), "skip", await page.$eval("#skipend", (e) => e.checked));
  await page.select("#ffspeed", "3");
  await shot("w1-startrow");
  await page.click("#play");
  await sleep(1500);
  await page.focus("#canvas");
  await sleep(6000);
  const ini = await page.evaluate(() => Module.FS.readFile("/game/settings.ini", { encoding: "utf8" }).split("\n").filter((l) => /^(FastForwardSpeed|SkipActEnd)=/.test(l)).join(" "));
  console.log("settings.ini at Play:", ini);
  console.log("engine:", ff().join(" | "));
  // hold Tab 3 s
  await page.keyboard.down("ArrowRight");
  await page.keyboard.down("Tab"); await sleep(1500); await shot("w2-tab-held"); await sleep(1500); await page.keyboard.up("Tab");
  await sleep(300);
  console.log("after Tab:", ff().slice(-2).join(" | "), "| focus:", await page.evaluate(() => document.activeElement && document.activeElement.id));
  // the page button, held with the mouse, after a live speed change to 6x
  await page.select("#ffspeed", "6");
  const b = await page.$("#ffbtn"); const bb = await b.boundingBox();
  await page.mouse.move(bb.x + bb.width / 2, bb.y + bb.height / 2);
  await page.mouse.down(); await sleep(1500);
  console.log("button held: class", await page.$eval("#ffbtn", (e) => e.className), "Module.tfFF", await page.evaluate(() => Module.tfFF));
  await shot("w3-button-held"); await sleep(1000);
  await page.mouse.up(); await sleep(300);
  console.log("after button:", ff().slice(-3).join(" | "), "| Module.tfFF", await page.evaluate(() => Module.tfFF));
  // live skip toggle
  await page.evaluate(() => { const c = document.getElementById("skipend"); c.checked = false; c.onchange(); });
  await sleep(300);
  console.log("skip toggle:", ff().slice(-1).join(""));
  await page.keyboard.up("ArrowRight");
  console.log("errors:", errors.length ? errors.join(" || ") : "none");
  await browser.close();
  process.exit(0);
})().catch((e) => { console.log("FAILED", e); process.exit(1); });
