// Headless-browser check of the web build (run on the build droplet).
// usage: node tools/wasm-test.js <url> <outdir> [mode]
//   mode "bundled" (default): load, Play, run right, F2/F1/3/4 swaps with screenshots
//   mode "trans": the transition button / 9 / Shift+9, 1-4 time travel with the current transition, instant = hard cut (#14, #19)
//   mode "quick": Start at dropdown (env START=R31A) boots into a stage with no menu; Restart at level (#19)
//   mode "aspect": #34/#39 Aspect dropdown live (env ASPECTS=320,424,...), canvas geometry + screenshots per ratio (?list=3&pos=0 = special stage)
//   mode "record": #35 R / Record button, SECS * 60 engine frames (default 10 s) running right with a time travel (2) half way, R again;
//                  the .webm is saved to <outdir>
//   mode "byo": no data on the page; pick <dataFile> in the file input, play, reload and check it is remembered
//   mode "modes": play modes (#20-#23) on the normal (bring-your-own) build with DATAFILE: Mode dropdown + Debug keys checkbox
//                 (env MODE=rings, DEBUGKEYS=0|1, SPINDASH=0|1, OST=jp|us, TSPEED=normal|slow|slower, CAMERA=classic|mania), A/S/D = Past/Present/Future
//                 (#27), key 5 / Mode button cycle, toast, localStorage
// env: CHROME=/path/to/chrome  PUPPETEER=/path/to/node_modules/puppeteer  DATAFILE=path (byo)
const puppeteer = require(process.env.PUPPETEER || "puppeteer");
const fs = require("fs");
const [url, out, mode = "bundled"] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
(async () => {
  const browser = await puppeteer.launch({
    executablePath: process.env.CHROME, headless: true,
    args: ["--no-sandbox", "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--autoplay-policy=no-user-gesture-required", "--mute-audio", `--window-size=${process.env.VW || 1200},${process.env.VH || 900}`],
  });
  const logs = [], errors = [];
  const page = await browser.newPage();
  await page.setViewport({ width: +(process.env.VW || 1200), height: +(process.env.VH || 900) });
  page.on("console", (m) => { logs.push(m.type() + ": " + m.text()); if (m.type() === "error") errors.push(m.text()); });
  page.on("pageerror", (e) => { errors.push("pageerror: " + e.message); });
  const shot = async (n) => { await page.screenshot({ path: `${out}/${n}.png` }); console.log("shot", n); };
  const key = async (k, hold = 100) => { await page.keyboard.down(k); await sleep(hold); await page.keyboard.up(k); };
  const t0 = Date.now();
  await page.goto(url, { waitUntil: "load" });
  if (mode === "byo" || (mode === "modes" && process.env.DATAFILE)) {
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
  if (mode === "modes") {
    if (process.env.MODE) await page.select("#mode", process.env.MODE);
    if (process.env.DEBUGKEYS) await page.evaluate((v) => { const b = document.getElementById("debugkeys"); b.checked = v === "1"; b.onchange(); }, process.env.DEBUGKEYS);
    if (process.env.SPINDASH) await page.select("#spindash", process.env.SPINDASH);
    if (process.env.OST) await page.select("#ost", process.env.OST);
    if (process.env.TSPEED) await page.select("#tspeed", process.env.TSPEED);
    if (process.env.CAMERA) await page.select("#camera", process.env.CAMERA);
    console.log("start row:", await page.$eval("#startrow", (e) => e.innerText.replace(/\s+/g, " ")));
  }
  if (process.env.START) { await page.select("#startat", process.env.START); await page.evaluate(() => document.getElementById("startat").onchange()); }
  await page.click("#play");
  await sleep(1500);
  await page.focus("#canvas");
  await sleep(6000);
  await shot("2-boot");
  if (process.env.PRESS_START) {
    await key("Enter", 150); await sleep(1500);
    await shot("3-after-enter");
  }
  if (mode === "trans") {
    // #19: one current transition (button / 9 / Shift+9), 1-4 time travel with it, instant = hard cut, localStorage, focus
    const toast = () => page.$eval("#toast", (e) => (e.classList.contains("on") ? e.textContent : ""));
    const label = () => page.$eval("#trbtn", (e) => e.textContent);
    const starts = () => logs.filter((l) => /TF: transition start/.test(l)).length;
    const focused = () => page.evaluate(() => document.activeElement && document.activeElement.id);
    console.log("legend:", JSON.stringify(await page.$$eval(".legend table td", (t) => t.map((x) => x.textContent.trim()).filter(Boolean).slice(0, 40))));
    console.log("button at start:", await label());
    await page.keyboard.down("ArrowRight"); await sleep(2500);
    let n0 = starts();
    await key("2", 60); await sleep(150); await shot("t-key2-tiles-0"); await sleep(150); await shot("t-key2-tiles-1"); await sleep(900);
    console.log("key 2 with", await label(), "-> new transitions:", starts() - n0, logs.filter((l) => /transition start/.test(l)).slice(-1)[0]);
    await page.click("#trbtn"); await sleep(250);
    console.log("after button click:", await label(), "| canvas focused:", await focused(), "| toast:", await toast());
    for (let n = 0; n < 7; n++) { await key("9", 60); await sleep(200); console.log("after 9:", await label(), "|", await toast()); }
    await page.keyboard.down("Shift"); await key("9", 60); await page.keyboard.up("Shift"); await sleep(200);
    console.log("after Shift+9:", await label());
    for (let n = 0; n < 12 && !/instant/.test(await label()); n++) { await page.click("#trbtn"); await sleep(250); }
    console.log("selected:", await label());
    n0 = starts();
    await key("3", 60); await sleep(150); await shot("t-key3-instant-0"); await sleep(1000);
    console.log("key 3 with instant -> new transitions:", starts() - n0, "(0 = hard cut)");
    await page.click("#trbtn"); await sleep(250);
    console.log("after click:", await label());
    n0 = starts();
    await key("4", 60); await sleep(150); await shot("t-key4-tiles-0"); await sleep(150); await shot("t-key4-tiles-1"); await sleep(900);
    console.log("key 4 with", await label(), "-> new transitions:", starts() - n0, logs.filter((l) => /transition start/.test(l)).slice(-1)[0]);
    for (let n = 0; n < 2; n++) await page.click("#trbtn");
    await sleep(300); await key("1", 60); await sleep(150); await shot("t-key1-sweep-0"); await sleep(150); await shot("t-key1-sweep-1"); await sleep(900);
    // #44: tick a pool of three on the page: the button says Random (3), and the next travels each pick one of them
    for (const st of ["anchored", "warpstrip"]) await page.click(`#trpool input[value="${st}"]`);
    await sleep(300);
    console.log("pool ticked:", await label(), "|", await toast());
    for (const k of ["2", "1", "2"]) { await key(k, 60); await sleep(1600); }
    console.log("pool picks:", logs.filter((l) => /random transition/.test(l)).join(" / "));
    console.log("localStorage tfStyle:", await page.evaluate(() => { try { return localStorage.getItem("tfStyle"); } catch (e) { return "n/a"; } }));
    await page.keyboard.up("ArrowRight");
    console.log("TF log:", logs.filter((l) => /TF: (trans|swap frame|TimeFlash|quick)/.test(l)).join("\n"));
    console.log("ERRORS:", JSON.stringify(errors, null, 1));
    fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
    await browser.close();
    return;
  }
  if (mode === "modes") {
    const toast = () => page.$eval("#toast", (e) => (e.classList.contains("on") ? e.textContent : ""));
    const mlabel = () => page.$eval("#modebtn", (e) => e.textContent);
    const swaps = () => logs.filter((l) => /TF: swap frame=/.test(l)).length;
    const tfl = () => logs.filter((l) => /TF: (game mode|swap frame|transition (start|end|style)|soundtrack|music load)/.test(l));
    console.log("engine:", tfl().join(" | "), "| button:", await mlabel());
    await page.keyboard.down("ArrowRight"); await sleep(2000);
    let n0 = swaps();
    await key("a", 80); await sleep(1200); await shot("m-1-after-a");
    console.log("A (Past) in", await mlabel(), "-> swaps:", swaps() - n0, "(free: 1; rings: 0, it starts with 0 rings)");
    await key("5", 80); await sleep(300);
    console.log("after 5:", await mlabel(), "| toast:", await toast()); await shot("m-3-after-5");
    for (let n = 0; n < 4 && !/free/.test(await mlabel()); n++) { await page.click("#modebtn"); await sleep(300); }
    console.log("selected:", await mlabel(), "| focus:", await page.evaluate(() => document.activeElement.id));
    n0 = swaps();
    await key("a", 80); await sleep(250); await shot("m-4-free-past-flash"); await sleep(1300);
    console.log("free A (Past) -> swaps:", swaps() - n0);
    n0 = swaps();
    await key("d", 80); await sleep(1500); await shot("m-5-free-future");
    console.log("free D (Future: Good first) -> swaps:", swaps() - n0, "|", logs.filter((l) => /TF: swap frame=/.test(l)).slice(-1)[0]);
    n0 = swaps();
    await key("d", 80); await sleep(1500);
    console.log("free D again (the other Future) -> swaps:", swaps() - n0, "|", logs.filter((l) => /TF: swap frame=/.test(l)).slice(-1)[0]);
    n0 = swaps();
    await key("1", 80); await sleep(1200); // he is in a Future now: 1 = back to the Present
    console.log("debug key 1 -> swaps:", swaps() - n0, "(debug keys", process.env.DEBUGKEYS === "0" ? "off" : "on", ")");
    await page.keyboard.up("ArrowRight");
    console.log("localStorage tfMode:", await page.evaluate(() => { try { return ["tfMode", "tfDebugKeys", "tfSpindash", "tfOst", "tfTSpeed", "tfCamera"].map((k) => k + "=" + localStorage.getItem(k)).join(" "); } catch (e) { return "n/a"; } }));
    console.log("legend:", JSON.stringify(await page.$$eval(".legend table td", (t) => t.map((x) => x.textContent.trim()).filter(Boolean).slice(10, 24))));
    console.log("TF log:", tfl().join("\n"));
    console.log("ERRORS:", JSON.stringify(errors, null, 1));
    fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
    await browser.close();
    return;
  }
  if (mode === "aspect") {
    // #34 / #39: Aspect dropdown live in the running stage (boot with ?list=3&pos=0 for the special stage), canvas keeps the pixel
    // aspect at every width (css size / engine size equal on both axes), screenshots of the canvas per ratio, Scale = integer
    const geo = () => page.evaluate(() => { const c = document.getElementById("canvas"), r = c.getBoundingClientRect(), L = window.__tfLayout;
      return { sel: document.getElementById("aspect").value, engine: L.width, backing: c.width + "x" + c.height, css: r.width.toFixed(1) + "x" + r.height.toFixed(1),
               sx: (r.width / L.width).toFixed(4), sy: (r.height / 240).toFixed(4), backingRatio: (c.width / c.height).toFixed(4), gameRatio: (L.width / 240).toFixed(4) }; });
    console.log("boot:", JSON.stringify(await geo()), logs.filter((l) => /TF: screen width|TF: loaded/.test(l)).join(" | "));
    const clip = async (n) => { const r = await page.$eval("#canvas", (c) => { const b = c.getBoundingClientRect(); return { x: b.x, y: b.y, width: b.width, height: b.height }; }); await page.screenshot({ path: `${out}/${n}.png`, clip: r }); };
    await clip("a-boot");
    for (const v of (process.env.ASPECTS || "320,384,424,530,560,fit").split(",")) {
      await page.select("#aspect", v); await sleep(1500);
      console.log("aspect", v, JSON.stringify(await geo()));
      await clip("a-" + v);
    }
    await page.select("#scale", "integer"); await page.select("#aspect", "424"); await sleep(1200);
    console.log("integer 424", JSON.stringify(await geo())); await shot("a-424-integer-page");
    await page.select("#scale", "sharp");
    console.log("engine log:", logs.filter((l) => /TF: screen width/.test(l)).join(" | "));
    console.log("localStorage:", await page.evaluate(() => ["tfAspect", "tfScale"].map((k) => k + "=" + localStorage.getItem(k)).join(" ")));
    console.log("ERRORS:", JSON.stringify(errors, null, 1));
    fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
    await browser.close();
    return;
  }
  if (mode === "record") {
    // #35: R starts the recorder, run right ~SECS s with a time travel (2 = Past) half way, R again; the .webm is written to <out>
    const secs = +(process.env.SECS || 10);
    await page.keyboard.down("ArrowRight"); await sleep(500);
    const f0 = await page.evaluate(() => Module.tfFrames | 0), t0 = Date.now();
    await key("r", 60);
    await page.waitForFunction(() => window.__tfRecorder.state === "recording", { timeout: 20000 });
    console.log("recording started, mode:", await page.evaluate(() => window.__tfRecorder.stats.mode + " " + window.__tfRecorder.stats.codec));
    // stop after SECS * 60 recorded frames (the engine's own frames; a slow headless browser runs below 60 fps), travel half way
    const recFrames = () => page.evaluate(() => { const s = window.__tfRecorder.stats; return s.mode === "webcodecs" ? s.frames : (performance.now() - s.t0) * 0.06; });
    await shot("r-recording-indicator");
    while ((await recFrames()) < secs * 30) await sleep(100);
    await key("2", 80); await shot("r-mid-travel");
    while ((await recFrames()) < secs * 60 - 3) await sleep(50);
    await key("r", 60);
    await page.waitForFunction(() => window.__tfRecStats || window.__tfRecError, { timeout: 300000 });
    await page.keyboard.up("ArrowRight");
    const st = await page.evaluate(() => window.__tfRecStats || window.__tfRecError);
    console.log("wall s:", ((Date.now() - t0) / 1000).toFixed(2), "engine frames:", (await page.evaluate(() => Module.tfFrames | 0)) - f0);
    console.log("stats:", JSON.stringify(st));
    const b64 = await page.evaluate(() => new Promise((res) => { const r = new FileReader(); r.onload = () => res(r.result.split(",")[1]); r.readAsDataURL(window.__tfRecorder.lastBlob); }));
    fs.writeFileSync(`${out}/${st.name || "rec.webm"}`, Buffer.from(b64, "base64"));
    console.log("file:", `${out}/${st.name}`);
    console.log("ERRORS:", JSON.stringify(errors, null, 1));
    fs.writeFileSync(`${out}/console.log`, logs.join("\n"));
    await browser.close();
    return;
  }
  if (mode === "quick") {
    // #19: Start at dropdown (START env = stage folder, e.g. R31A) boots straight into the stage; Restart at level
    console.log("quick start log:", logs.filter((l) => /quick start|StartStage/.test(l)).join(" | "));
    await shot("q-0-booted");
    await page.keyboard.down("ArrowRight"); await sleep(2500); await shot("q-1-running"); await page.keyboard.up("ArrowRight");
    await page.select("#startat", "R12A"); await page.click("#restart"); await sleep(3000); await shot("q-2-restart-R12A");
    console.log("restart log:", logs.filter((l) => /restart at/.test(l)).join(" | "), "| canvas focused:", await page.evaluate(() => document.activeElement.id));
    console.log("localStorage tfStart:", await page.evaluate(() => { try { return localStorage.getItem("tfStart"); } catch (e) { return "n/a"; } }));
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
