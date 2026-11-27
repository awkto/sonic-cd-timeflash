// Headless-browser check of the web build (run on the build droplet).
// usage: node tools/wasm-test.js <url> <outdir> [mode]
//   mode "bundled" (default): load, Play, run right, F2/F1/3/4 swaps with screenshots
//   mode "trans": transition swaps (#14): 5-8 keys, 9 cycles the effect (toast), Shift+F2 while running, screenshots during each
//   mode "gameplay": #5 gameplay warp: the page is opened with ?tfenv=...&tfinput=... (scripted input), waits for the in-place swap and shoots the transition
//   mode "byo": no data on the page; pick <dataFile> in the file input, play, reload and check it is remembered
// env: CHROME=/path/to/chrome  PUPPETEER=/path/to/node_modules/puppeteer  DATAFILE=path (byo)
const puppeteer = require(process.env.PUPPETEER || "puppeteer");
const fs = require("fs");
const [url, out, mode = "bundled"] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
(async () => {
  const browser = await puppeteer.launch({
    executablePath: process.env.CHROME, headless: true,
    args: ["--no-sandbox", "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--autoplay-policy=no-user-gesture-required", "--mute-audio", "--window-size=1200,900"],
  });
  const logs = [], errors = [];
  const page = await browser.newPage();
  await page.setViewport({ width: 1200, height: 900 });
  page.on("console", (m) => { logs.push(m.type() + ": " + m.text()); if (m.type() === "error") errors.push(m.text()); });
  page.on("pageerror", (e) => { errors.push("pageerror: " + e.message); });
  const shot = async (n) => { await page.screenshot({ path: `${out}/${n}.png` }); console.log("shot", n); };
  const key = async (k, hold = 100) => { await page.keyboard.down(k); await sleep(hold); await page.keyboard.up(k); };
  const t0 = Date.now();
  await page.goto(url, { waitUntil: "load" });
  if (mode === "byo") {
    await page.waitForSelector("#pickbtn", { visible: true, timeout: 60000 });
    await shot("byo-0-picker");
    const input = await page.$("#file");
    await input.uploadFile(process.env.DATAFILE);
  }
  await page.waitForFunction("window.__tfReady", { timeout: 180000 });
  console.log("ready after ms", Date.now() - t0);
  await shot("1-ready");
  if (mode === "byo") {
    // reload: Data.rsdk should come from IndexedDB, no picker
    await page.goto(url, { waitUntil: "load" });
    await page.waitForFunction("window.__tfReady", { timeout: 180000 });
    const pickerShown = await page.$eval("#pick", (e) => !e.hidden);
    console.log("after reload picker shown:", pickerShown);
    await shot("byo-1-after-reload");
  }
  if (mode === "gameplay") {
    // the url must carry list/pos/tfenv/tfinput (see tools/wasm-gameplay.sh)
    console.log("settings log:", logs.filter((l) => /gameplay warp enabled|TH: active/.test(l)).join(" | "));
  }
  await page.click("#play");
  await sleep(1500);
  await page.focus("#canvas");
  await sleep(6000);
  await shot("2-boot");
  if (process.env.PRESS_START) {
    await key("Enter", 150); await sleep(1500);
    await shot("3-after-enter");
  }
  if (mode === "gameplay") {
    let n = 0;
    const t1 = Date.now();
    while (!logs.some((l) => /TF: swap frame=/.test(l)) && Date.now() - t1 < 120000) { await sleep(100); if (++n % 50 === 0) await shot(`g-wait-${n / 50}`); }
    for (let i = 0; i < 8; i++) { await shot(`g-swap-${i}`); await sleep(120); }
    await sleep(3000);
    await shot("g-after");
    console.log("TF log:", logs.filter((l) => /TF: (gameplay|trans|swap frame|TimeFlash)|TH: (teleport|global)/.test(l)).join("\n"));
    console.log("swap frames:", logs.filter((l) => /TF: swap frame=/.test(l)).length);
    console.log("fps (engine frames/s, swiftshader headless):", await page.evaluate(() => window.__tfFps));
    console.log("ERRORS:", JSON.stringify(errors, null, 1));
    fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
    await browser.close();
    return;
  }
  if (mode === "trans") {
    const toast = () => page.$eval("#toast", (e) => (e.classList.contains("on") ? e.textContent : ""));
    await page.keyboard.down("ArrowRight"); await sleep(2500);
    for (const [k, name] of [["6", "past"], ["8", "bad-future"]]) {
      await key(k, 60);
      for (let i = 0; i < 3; i++) { await sleep(150); await shot(`t-${name}-${i}`); }
      await sleep(900);
    }
    for (let n = 0; n < 2; n++) { await key("9", 60); await sleep(200); console.log("toast after 9:", await toast()); }
    await key("5", 60); await sleep(150); await shot("t-present-radial-0"); await sleep(150); await shot("t-present-radial-1");
    await sleep(900);
    await page.keyboard.down("Shift"); await key("F3", 60); await page.keyboard.up("Shift");
    await sleep(150); await shot("t-shiftF3-good-future-0"); await sleep(150); await shot("t-shiftF3-good-future-1");
    await page.keyboard.up("ArrowRight");
    console.log("fps (engine frames/s, swiftshader headless):", await page.evaluate(() => window.__tfFps));
    console.log("TF log:", logs.filter((l) => /TF: (trans|swap frame|TimeFlash)/.test(l)).join("\n"));
    console.log("ERRORS:", JSON.stringify(errors, null, 1));
    fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
    await browser.close();
    return;
  }
  // swap while standing at the spawn point (safe in every period), then again after a short run
  await key("F2", 80); await sleep(800); await shot("4-F2-past");
  await key("3", 80); await sleep(800); await shot("5-key3-good-future");
  await key("F4", 80); await sleep(800); await shot("6-F4-bad-future");
  await key("F1", 80); await sleep(800); await shot("7-F1-present");
  await page.keyboard.down("ArrowRight"); await sleep(1500); await shot("8-running-present");
  await key("2", 80); await sleep(300); await shot("9-key2-past-while-running");
  await page.keyboard.up("ArrowRight");
  const fps = await page.evaluate(() => window.__tfFps);
  console.log("fps (engine frames/s, swiftshader headless):", fps);
  console.log("ERRORS:", JSON.stringify(errors, null, 1));
  fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
  await browser.close();
})().catch((e) => { console.error("FAIL", e); process.exit(1); });
