// Headless-Chrome check of the in-engine front end on the web build (#36), run on the build droplet.
// usage: node tools/fe-web-test.js <bundled-url> <outdir>
// Checks: Start at defaults to the title, Play boots into the TimeFlash title (no Sega logo / original title), the canvas backing store
// follows the screen while the menus are up (sharp UI) and goes back to normal in the game, keyboard New game > slot 1 > Rings starts
// Palmtree Panic 1, the save slot files reach IndexedDB, a reload shows Continue, a tap on the canvas (phone) opens Load game.
// env: CHROME, PUPPETEER
const puppeteer = require(process.env.PUPPETEER || 'puppeteer');
const fs = require('fs');
const [url, out] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
setTimeout(() => { console.log('WATCHDOG'); process.exit(3); }, 10 * 60 * 1000);
let fails = 0;
const check = (name, ok, extra) => { if (!ok) ++fails; console.log((ok ? 'PASS ' : 'FAIL ') + name + (extra !== undefined ? '  ' + extra : '')); };

(async () => {
  const browser = await puppeteer.launch({
    executablePath: process.env.CHROME, headless: 'shell',
    args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required', '--mute-audio'],
  });
  const open = async (ctx, vp) => {
    const page = await ctx.newPage();
    await page.setViewport(vp);
    const logs = [], errors = [];
    page.on('console', (m) => { logs.push(m.text()); if (m.type() === 'error') errors.push(m.text()); });
    page.on('pageerror', (e) => errors.push('pageerror: ' + e.message));
    await page.goto(url, { waitUntil: 'load' });
    await page.waitForFunction('window.__tfReady', { timeout: 180000 });
    return { page, logs, errors };
  };
  const waitLog = async (logs, re, ms) => { const t = Date.now(); while (Date.now() - t < ms) { if (logs.some((l) => re.test(l))) return true; await sleep(200); } return false; };
  const canvasSize = (page) => page.evaluate(() => { const c = document.getElementById('canvas'), r = c.getBoundingClientRect(); return { w: c.width, h: c.height, cssW: Math.round(r.width), cssH: Math.round(r.height), dpr: devicePixelRatio }; });
  const key = async (page, k) => { await page.keyboard.down(k); await sleep(120); await page.keyboard.up(k); await sleep(450); };

  // ---- desktop: boot, keyboard new game, persistence ----
  const ctx = await browser.createBrowserContext();
  {
    const { page, logs, errors } = await open(ctx, { width: 1440, height: 900 });
    check('Start at defaults to the title', (await page.$eval('#startat', (e) => e.value)) === 'Title');
    await page.click('#play');
    check('boot opens the TimeFlash title', await waitLog(logs, /TF: front end open/, 60000));
    await sleep(2500);
    check('no Sega logo / original title stage loaded', !logs.some((l) => /stage.*\bTitle\b.*load|Loading.*Title/i.test(l) && !/front end/.test(l)));
    const big = await canvasSize(page);
    check('menus: canvas backing store follows the screen', big.w >= big.cssW * big.dpr - 4 && big.w > 1060, JSON.stringify(big));
    await page.screenshot({ path: `${out}/d1-title.png` });
    await key(page, 'Enter'); await sleep(600);
    await page.screenshot({ path: `${out}/d2-newgame-slots.png` });
    await key(page, 'Enter'); await sleep(600);
    await page.screenshot({ path: `${out}/d3-newgame-mode.png` });
    await key(page, 'Enter');
    check('New game > slot 1 > Rings starts R11A', await waitLog(logs, /new game in slot 1, mode rings -> stage list 1 position 0 \(R11A\)/, 20000));
    await sleep(4000);
    const small = await canvasSize(page);
    check('in the game: normal canvas size again', small.w === 530 * 2 || small.w < big.w, JSON.stringify(small));
    await page.screenshot({ path: `${out}/d4-ingame.png` });
    await sleep(3000); // the page copies changed save files to IndexedDB every 2 s
    const keys = await page.evaluate(() => new Promise((res) => { const r = indexedDB.open('timeflash', 1); r.onsuccess = () => { const q = r.result.transaction('files').objectStore('files').getAllKeys(); q.onsuccess = () => res(q.result); }; r.onerror = () => res([]); }));
    check('SData.bin and TimeFlashSaves.ini stored in IndexedDB', keys.includes('SData.bin') && keys.includes('TimeFlashSaves.ini'), JSON.stringify(keys));
    check('no console errors (desktop)', errors.length === 0, errors.slice(0, 3).join(' | '));
    await page.close();
  }
  {
    const { page, logs, errors } = await open(ctx, { width: 1440, height: 900 });
    await page.click('#play');
    check('reload: the title knows slot 1 (Continue)', await waitLog(logs, /front end open \(slots used: 1, last 1\)/, 60000), logs.filter((l) => /front end open/.test(l)).join(' '));
    await sleep(2500);
    await page.screenshot({ path: `${out}/d5-reload-continue.png` });
    await key(page, 'Enter');
    check('Continue plays slot 1 in Rings', await waitLog(logs, /continue slot 1, mode rings/, 20000));
    check('no console errors (reload)', errors.length === 0, errors.slice(0, 3).join(' | '));
    await page.close();
  }
  // ---- phone: touch ----
  {
    const pctx = await browser.createBrowserContext();
    const { page, logs, errors } = await open(pctx, { width: 390, height: 844, deviceScaleFactor: 2, isMobile: true, hasTouch: true });
    await page.click('#play');
    check('phone: title opens', await waitLog(logs, /TF: front end open/, 60000));
    await sleep(2500);
    await page.screenshot({ path: `${out}/p1-title.png` });
    // no saves in this context: New game / Load game / Settings / Extras (no Quit on the web): 4 entries, y0 = 96 + 1 * 21, Load game = 2nd
    const r = await page.$eval('#canvas', (c) => { const b = c.getBoundingClientRect(); return { x: b.x, y: b.y, w: b.width, h: b.height }; });
    await page.touchscreen.tap(r.x + r.w / 2, r.y + r.h * (117 + 21 + 8.5) / 240);
    await sleep(1200);
    await page.screenshot({ path: `${out}/p2-tap-load.png` });
    check('phone: a tap on Load game opens it', await waitLog(logs, /front end: screen slots \(load\)/, 3000), logs.filter((l) => /front end: screen/.test(l)).join(' | '));
    check('no console errors (phone)', errors.length === 0, errors.slice(0, 3).join(' | '));
    await pctx.close();
  }
  await browser.close();
  console.log(fails ? `FAILED ${fails}` : 'ALL OK');
  process.exit(fails ? 1 : 0);
})().catch((e) => { console.log('ERROR', e); process.exit(2); });
