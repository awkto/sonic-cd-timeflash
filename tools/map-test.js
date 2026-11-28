// Headless-browser check of the level map (#26), run on the build droplet against a bundled web build.
// usage: node tools/map-test.js <url-of-dist/web-bundled/> <outdir> overlay|standalone
//   overlay:    Play (START=R11A), run right, M opens the map over the paused game; zoom in / out, period switcher, object toggles,
//               player marker; M closes it and the game goes on (frame counter moves again, no console errors)
//   standalone: map.html, every act in ACTS (default R11,R31,R41,R51,R61,R71,R81) in all its periods, zoomed out and in
// env: PUPPETEER=/path/to/puppeteer  CHROME=/path/to/chrome  START=R11A  ACTS=R11,R12  PHONE=1 (390x844 @2x viewport)
const puppeteer = require(process.env.PUPPETEER || 'puppeteer');
const fs = require('fs');
const [url, out, mode = 'overlay'] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
(async () => {
  const browser = await puppeteer.launch({
    executablePath: process.env.CHROME, headless: true,
    args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required', '--mute-audio'],
  });
  const errors = [], logs = [];
  const page = await browser.newPage();
  const phone = process.env.PHONE === '1';
  await page.setViewport(phone ? { width: 390, height: 844, deviceScaleFactor: 2, isMobile: true, hasTouch: true } : { width: 1280, height: 800 });
  page.on('console', (m) => { logs.push(m.type() + ': ' + m.text()); if (m.type() === 'error') errors.push(m.text()); });
  page.on('pageerror', (e) => errors.push('pageerror: ' + e.message));
  const shot = async (n) => { await page.screenshot({ path: `${out}/${n}.png` }); console.log('shot', n); };
  const key = async (k, hold = 80) => { await page.keyboard.down(k); await sleep(hold); await page.keyboard.up(k); };
  const waitIdle = async (obj) => {
    await page.waitForFunction(`window.${obj} && window.${obj}.perf && window.${obj}.perf.capture !== undefined`, { timeout: 120000 });
    await sleep(1200); // chunk bitmaps of the first view
  };
  const setCam = (obj, x, y, z) => page.evaluate((o, x, y, z) => { const v = window[o]; v.cam.z = z; v.cam.x = x - innerWidth / 2 / z; v.cam.y = y - innerHeight / 2 / z; v.scheduleDraw(); }, obj, x, y, z);
  const settle = async (obj, ms = 1500) => { await sleep(ms); };
  const perf = (obj) => page.evaluate((o) => JSON.stringify(window[o].perf), obj);
  const periods = (obj) => page.evaluate((o) => [...window[o].periodsEl.querySelectorAll('button')].map((b) => ({ pos: +b.dataset.pos, text: b.textContent, disabled: b.disabled })), obj);
  const pickPeriod = async (obj, pos) => {
    await page.evaluate((o, p) => { window[o].perf.capture = undefined; window[o].periodButtons[p].click(); }, obj, pos);
    await waitIdle(obj);
  };

  if (mode === 'overlay') {
    await page.goto(url, { waitUntil: 'load' });
    await page.waitForFunction('window.__tfReady', { timeout: 180000 });
    if (process.env.START) await page.evaluate((s) => { const e = document.getElementById('startat'); e.value = s; e.onchange(); }, process.env.START);
    await page.click('#play');
    await sleep(2000);
    await page.focus('#canvas');
    await sleep(9000);
    await page.keyboard.down('ArrowRight'); await sleep(5000); await page.keyboard.up('ArrowRight'); await sleep(600);
    await shot('o0-game-before');
    const f0 = await page.evaluate(() => Module.tfFrames | 0);
    await key('m');
    await waitIdle('__tfMap');
    const f1 = await page.evaluate(() => Module.tfFrames | 0); await sleep(1000);
    const f2 = await page.evaluate(() => Module.tfFrames | 0);
    console.log('engine frames while the map is open (should not move):', f1, f2, f2 === f1 ? 'PAUSED' : 'RUNNING');
    console.log('map perf (current period):', await perf('__tfMap'));
    await shot('o1-map-open');
    const pl = await page.evaluate(() => window.__tfMap.player);
    console.log('player', JSON.stringify(pl));
    await setCam('__tfMap', pl.x, pl.y, 4); await settle(); await shot('o2-player-zoom4');
    await setCam('__tfMap', pl.x, pl.y, 0.5); await settle(); await shot('o3-zoom0.5');
    await setCam('__tfMap', pl.x + 2000, pl.y, 0.12); await settle(2500); await shot('o4-zoom0.12');
    await setCam('__tfMap', 5500, 1000, 0.04); await settle(3000); await shot('o5-zoom0.04-whole-act');
    // object groups off: everything but the terrain, then back on
    await setCam('__tfMap', pl.x + 300, pl.y, 1); await settle();
    await page.click('.tfm .bar button.icon'); await sleep(300);
    await shot('o6-burger-menu');
    await page.evaluate(() => { for (const b of document.querySelectorAll('.tfm .menu button')) if (b.dataset.key && !['backdrop'].includes(b.dataset.key) && b.classList.contains('on')) b.click(); });
    await sleep(400); await shot('o7-objects-off');
    await page.evaluate(() => { for (const k of ['rings', 'monitors', 'enemies', 'springs', 'timeposts', 'machines', 'breakable', 'gimmicks']) { const b = document.querySelector(`.tfm .menu button[data-key=${k}]`); if (!b.classList.contains('on')) b.click(); } document.querySelector('.tfm .menu').classList.remove('open'); });
    await sleep(400); await shot('o8-objects-on');
    const ps = await periods('__tfMap');
    console.log('periods:', JSON.stringify(ps));
    for (const p of ps) {
      if (p.disabled) continue;
      await pickPeriod('__tfMap', p.pos);
      console.log('period', p.text, 'perf', await perf('__tfMap'));
      await setCam('__tfMap', pl.x + 300, pl.y, 1); await settle(); await shot(`o9-period-${p.text.replace(/\W+/g, '')}`);
    }
    // the Past machine, if this act has one
    for (const p of ps) {
      if (!/Past/.test(p.text)) continue;
      await pickPeriod('__tfMap', p.pos);
      const m = await page.evaluate(() => window.__tfMap.objects.filter((o) => o.group === 'machines').map((o) => [o.name, o.x, o.y]));
      console.log('machines in the Past:', JSON.stringify(m));
      for (const [n, x, y] of m) { await setCam('__tfMap', x, y, 1.5); await settle(); await shot(`o10-past-${n}`); }
      const tp = await page.evaluate(() => window.__tfMap.objects.filter((o) => o.group === 'timeposts').map((o) => [o.name, o.x, o.y]));
      console.log('time posts in the Past:', JSON.stringify(tp));
    }
    // fling: a quick drag keeps gliding after the release
    {
      const c0 = await page.evaluate(() => window.__tfMap.cam.x);
      await page.mouse.move(900, 500); await page.mouse.down();
      for (let i = 1; i <= 6; i++) { await page.mouse.move(900 - i * 60, 500); await sleep(10); }
      await page.mouse.up();
      const c1 = await page.evaluate(() => window.__tfMap.cam.x); await sleep(600);
      const c2 = await page.evaluate(() => window.__tfMap.cam.x);
      console.log('fling: camera x', Math.round(c0), '-> release', Math.round(c1), '-> 0.6 s later', Math.round(c2), c2 > c1 + 5 ? 'GLIDES' : 'NO GLIDE');
      await shot('o10b-after-fling');
    }
    console.log('status line:', await page.$eval('.tfm .status', (e) => e.innerText));
    await key('m'); await sleep(1500);
    const open = await page.evaluate(() => !!window.__tfMap);
    const f3 = await page.evaluate(() => Module.tfFrames | 0); await sleep(1000);
    const f4 = await page.evaluate(() => Module.tfFrames | 0);
    console.log('after M: map open', open, '| engine frames', f3, '->', f4, f4 > f3 ? 'RUNNING' : 'STUCK', '| frames before the map', f0);
    await shot('o11-game-after');
    await page.keyboard.down('ArrowRight'); await sleep(1500); await page.keyboard.up('ArrowRight');
    await shot('o12-game-continues');
    // the button and Esc
    await page.click('#mapbtn'); await waitIdle('__tfMap'); await key('Escape'); await sleep(500);
    console.log('button + Esc: map open after Esc =', await page.evaluate(() => !!window.__tfMap));
  } else {
    const acts = (process.env.ACTS || 'R11,R31,R41,R51,R61,R71,R81').split(',');
    await page.goto(url + 'map.html', { waitUntil: 'load' });
    await page.waitForFunction('window.__map && window.__map.perf && window.__map.perf.capture !== undefined', { timeout: 240000 });
    await sleep(1500);
    for (const act of acts) {
      const a = await page.evaluate((k) => (window.__mapActs().find((x) => x.key === k) || {}).positions, act);
      if (!a) { console.log('no act', act); continue; }
      const first = a.A !== undefined ? a.A : a.C;
      await page.evaluate((p) => { window.__map.perf.capture = undefined; return window.__mapShow(p); }, first);
      await waitIdle('__map');
      console.log(act, 'load+open perf', await perf('__map'));
      const ps = await periods('__map');
      for (const p of ps) {
        if (p.disabled) continue;
        await pickPeriod('__map', p.pos);
        const tag = `${act}-${p.text.replace(/\W+/g, '')}`;
        const fg = await page.evaluate(() => window.__map.fg);
        await setCam('__map', fg.w / 2, fg.h / 2, Math.min(1280 / fg.w, 700 / fg.h) * 0.95); await settle(3000); await shot(`s-${tag}-whole`);
        const st = await page.evaluate(() => { const r = window.__map.startPoint(); return r; });
        await setCam('__map', st.x + 250, st.y - 40, 1); await settle(1800); await shot(`s-${tag}-start-1x`);
        console.log(tag, await perf('__map'), 'status:', await page.$eval('.tfm .status', (e) => e.innerText.replace(/\n/g, ' | ')));
      }
    }
  }
  console.log('console errors:', errors.length, JSON.stringify(errors.slice(0, 10)));
  fs.writeFileSync(`${out}/console.log`, logs.join('\n'));
  await browser.close();
})().catch((e) => { console.error('FAILED', e); process.exit(1); });
