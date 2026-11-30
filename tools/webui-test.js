// Headless-Chrome check of the web page layout (#49).
// usage: node tools/webui-test.js <byo-url> <bundled-url|-> <data-url> <outdir>
//   <byo-url>:     dist/web served (bring your own Data.rsdk, as on GitHub Pages)
//   <bundled-url>: dist/web-bundled served (LAN build), or "-" to skip
//   <data-url>:    a Data.rsdk served from another origin path, used to simulate a drag-and-drop of the real file
// env: PUPPETEER, CHROME, DATAFILE (path of Data.rsdk for the file input)
// Checks: first-run screen, invalid files (too small, wrong header, RSDKvB), choosing the file (input), the front screen, mode cards,
// settings slide-over (live changes), Play, frames advance, aspect live resize, fast-forward button, map overlay, reload remembers the
// file, Forget, drag-and-drop of the real file, phone (390x844) and desktop (1440x900) screenshots, horizontal overflow, console errors.
const puppeteer = require(process.env.PUPPETEER || 'puppeteer');
const fs = require('fs');
const [byoUrl, bundledUrl, dataUrl, out] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
fs.mkdirSync(out, { recursive: true });
setTimeout(() => { console.log('WATCHDOG'); process.exit(3); }, 15 * 60 * 1000);
const results = [];
const check = (name, ok, extra) => { results.push([name, !!ok]); console.log((ok ? 'PASS ' : 'FAIL ') + name + (extra !== undefined ? '  ' + extra : '')); };

async function newPage(browser, vp) {
  const ctx = await browser.createBrowserContext(); // fresh IndexedDB / localStorage per context
  const page = await ctx.newPage();
  await page.setViewport(vp);
  const logs = [], errors = [];
  page.on('console', (m) => { logs.push(m.type() + ': ' + m.text()); if (m.type() === 'error') errors.push(m.text()); });
  page.on('pageerror', (e) => errors.push('pageerror: ' + e.message));
  return { ctx, page, logs, errors };
}
const DESK = { width: 1440, height: 900 };
const PHONE = { width: 390, height: 844, deviceScaleFactor: 2, isMobile: true, hasTouch: true };
const frames = (page) => page.evaluate(() => Module.tfFrames | 0);
const overflow = (page) => page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth);

(async () => {
  const browser = await puppeteer.launch({
    // 'shell' (chrome-headless-shell): with the new headless mode the game never left the title card on the test host (2026-11-29,
    // the old page and an older build alike), so the audio / stage start is not exercised there
    executablePath: process.env.CHROME, headless: process.env.HEADLESS === 'new' ? true : 'shell',
    args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required', '--mute-audio'],
  });
  const shot = async (page, n, full) => { await page.screenshot({ path: `${out}/${n}.png`, fullPage: !!full }); console.log('shot', n); };

  // ---------- desktop, bring your own ----------
  {
    const { ctx, page, logs, errors } = await newPage(browser, DESK);
    await page.goto(byoUrl, { waitUntil: 'load' });
    await page.waitForSelector('#pickbtn', { visible: true, timeout: 90000 });
    await sleep(500);
    await shot(page, 'd01-first-run');
    check('first run: picker shown, no front controls', await page.evaluate(() => !document.getElementById('pick').hidden && document.getElementById('startrow').hidden));
    // invalid files through the input
    const tmp = '/tmp/tfw'; fs.mkdirSync(tmp, { recursive: true });
    fs.writeFileSync(`${tmp}/small.rsdk`, Buffer.alloc(5000, 1));
    const junk = Buffer.alloc(3 * 1048576); for (let i = 0; i < junk.length; i += 4096) junk[i] = (i * 7) & 255; junk.writeUInt32LE(0xffffffff, 0);
    fs.writeFileSync(`${tmp}/junk.rsdk`, junk);
    const v4 = Buffer.alloc(2 * 1048576); v4.write('RSDKvB', 0); fs.writeFileSync(`${tmp}/Data-s2.rsdk`, v4);
    const input = await page.$('#file');
    for (const [f, want] of [['small.rsdk', /too small/], ['junk.rsdk', /not a Sonic CD Data\.rsdk/], ['Data-s2.rsdk', /newer Retro Engine/]]) {
      await input.uploadFile(`${tmp}/${f}`);
      await sleep(600);
      const err = await page.$eval('#err', (e) => e.textContent);
      check(`invalid file ${f} -> clear error, picker stays`, want.test(err) && await page.evaluate(() => !document.getElementById('pick').hidden), JSON.stringify(err));
    }
    await shot(page, 'd02-invalid-file');
    // invalid file by drag-and-drop
    await page.evaluate(() => {
      const dt = new DataTransfer(); dt.items.add(new File([new Uint8Array(2 * 1048576)], 'zeros.bin'));
      window.dispatchEvent(new DragEvent('dragenter', { dataTransfer: dt, bubbles: true, cancelable: true }));
      window.dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }));
    });
    await sleep(600);
    check('invalid file by drop -> error', /not a Sonic CD/.test(await page.$eval('#err', (e) => e.textContent)));
    // the real file
    await input.uploadFile(process.env.DATAFILE);
    await page.waitForFunction('window.__tfReady', { timeout: 240000 });
    await sleep(400);
    check('valid file accepted, error cleared', (await page.$eval('#err', (e) => e.textContent)) === '');
    await shot(page, 'd03-front');
    // mode cards
    await page.click('#modecards button[data-mode="free"]');
    check('mode card -> select + localStorage', await page.evaluate(() => document.getElementById('mode').value === 'free' && localStorage.getItem('tfMode') === 'free'));
    // settings slide-over before Play
    await page.click('#gearbtn'); await sleep(500);
    await shot(page, 'd04-settings-before-play');
    await page.click('#g-display .seg button[data-value="424"]');
    await page.click('#g-controls .seg button[data-value="mania"]');
    await page.click('#trpool input[value="wind"]'); // #50: anchored is in the default pool now, so tick one that is not
    await page.click('#warpsound');
    check('settings before Play: aspect / camera / pool', await page.evaluate(() => localStorage.getItem('tfAspect') === '424' && localStorage.getItem('tfCamera') === 'mania' && /wind/.test(localStorage.getItem('tfStyle'))),
      await page.evaluate(() => [localStorage.getItem('tfAspect'), localStorage.getItem('tfCamera'), localStorage.getItem('tfStyle')].join(' ')));
    await page.keyboard.press('Escape'); await sleep(400);
    check('Esc closes settings', await page.evaluate(() => !document.getElementById('settings').classList.contains('on')));
    await page.select('#startat', 'R11A');
    await page.click('#play');
    await sleep(2000); await page.focus('#canvas'); await sleep(8000);
    const ini = await page.evaluate(() => Module.FS.readFile('/game/settings.ini', { encoding: 'utf8' }).split('\n').filter((l) => /^(GameMode|TransitionStyle|CameraStyle|ScreenWidth|StartStage|WarpStripSound|JumpSound)=/.test(l)).join(' '));
    check('settings.ini at Play', /GameMode=free/.test(ini) && /CameraStyle=mania/.test(ini) && /ScreenWidth=424/.test(ini) && /TransitionStyle=.*wind/.test(ini) && /WarpStripSound=false/.test(ini) && /JumpSound=cd/.test(ini), ini);
    const f0 = await frames(page); await sleep(2000); const f1 = await frames(page);
    check('game runs (frames advance)', f1 - f0 > 20, `${f1 - f0} frames in 2 s`);
    await page.keyboard.down('ArrowRight'); await sleep(2500); await page.keyboard.up('ArrowRight');
    await shot(page, 'd05-game-desktop');
    check('desktop: no horizontal overflow', (await overflow(page)) <= 0);
    console.log('layout', JSON.stringify(await page.evaluate(() => window.__tfLayout)), 'canvas', await page.evaluate(() => { const c = document.getElementById('canvas'), r = c.getBoundingClientRect(); return `${c.width}x${c.height} css ${r.width.toFixed(0)}x${r.height.toFixed(0)} @${r.left.toFixed(0)},${r.top.toFixed(0)}`; }));
    // live settings while playing
    const n0 = logs.length;
    await page.click('#gearbtn2'); await sleep(500);
    await shot(page, 'd06-settings-in-game');
    await page.click('#g-controls .seg button[data-value="classic"]'); await sleep(300);
    await page.click('#g-audio .seg button[data-value="us"]'); await sleep(300);
    await page.click('#g-audio .seg button[data-value="hybrid"]'); await sleep(300); // #60
    await page.click('#g-time .seg button[data-value="normal"]'); await sleep(300);
    await page.click('#g-game .seg button[data-value="rings"]'); await sleep(600);
    await page.click('#g-display .seg button[data-value="320"]'); await sleep(1200);
    const live = logs.slice(n0).filter((l) => /TF: /.test(l));
    console.log('engine log after live changes:', live.slice(0, 12).join(' | '));
    check('live jump sound: hybrid loaded into the jump slot (#60)', logs.slice(n0).some((l) => /TF: jump sound hybrid: global sfx \d+ <- Data\/SoundFX\/Global\/JumpHybrid\.wav/.test(l)) && await page.evaluate(() => localStorage.getItem('tfJumpSound') === 'hybrid'));
    check('live mode change came back from the engine', await page.evaluate(() => document.querySelector('#modebtn .v').textContent === 'Rings'));
    const cw = await page.evaluate(() => document.getElementById('canvas').width);
    check('aspect live resize to 4:3', (await page.evaluate(() => window.__tfLayout.width)) === 320 && cw % 320 === 0, `canvas.width ${cw}`);
    await page.click('#setdone'); await sleep(400);
    check('Done closes settings, canvas focused', await page.evaluate(() => !document.getElementById('settings').classList.contains('on') && document.activeElement.id === 'canvas'));
    await shot(page, 'd07-game-4x3');
    // fast-forward: hold the toolbar button
    const bb = await (await page.$('#ffbtn')).boundingBox();
    await page.mouse.move(bb.x + bb.width / 2, bb.y + bb.height / 2); await page.mouse.down();
    await sleep(2000);
    check('ff button lit while held', await page.evaluate(() => document.getElementById('ffbtn').classList.contains('on') && Module.tfFF === 1));
    await page.mouse.up(); await sleep(300);
    // tfFrames counts shown frames; the engine logs how many engine frames ran while it was held
    const ffl = logs.filter((l) => /TF: fast-forward off: (\d+) engine frames in (\d+) shown/.test(l)).pop() || '';
    const fm = /(\d+) engine frames in (\d+) shown/.exec(ffl);
    check('fast-forward runs faster (engine log)', fm && +fm[1] >= 3 * +fm[2], ffl);
    check('ff released', await page.evaluate(() => Module.tfFF === 0 && !document.getElementById('ffbtn').classList.contains('on')));
    // Tab hold keeps the focus on the game
    await page.focus('#canvas'); await page.keyboard.down('Tab'); await sleep(800); await page.keyboard.up('Tab');
    check('Tab keeps focus on canvas', await page.evaluate(() => document.activeElement.id === 'canvas'));
    // map overlay
    await page.click('#mapbtn');
    await page.waitForFunction('window.__tfMap && window.__tfMap.perf && window.__tfMap.perf.capture !== undefined', { timeout: 120000 }).catch(() => {});
    await sleep(1500);
    check('map opened (button)', await page.evaluate(() => !!window.__tfMap));
    await shot(page, 'd08-map');
    await page.keyboard.press('Escape'); await sleep(600);
    check('map closed (Esc)', await page.evaluate(() => !window.__tfMap));
    await page.keyboard.press('m');
    await page.waitForFunction('window.__tfMap', { timeout: 30000 }).catch(() => {});
    check('M opens the map', await page.evaluate(() => !!window.__tfMap));
    await sleep(1500); await page.keyboard.press('m'); await sleep(600);
    check('M closes the map', await page.evaluate(() => !window.__tfMap));
    // help card
    await page.click('#help > summary'); await sleep(300);
    await shot(page, 'd09-help-open', true);
    // reload: remembered
    await page.goto(byoUrl, { waitUntil: 'load' });
    await page.waitForFunction('window.__tfReady', { timeout: 240000 });
    check('reload: file remembered, no picker', await page.evaluate(() => document.getElementById('pick').hidden));
    check('reload: mode remembered', await page.evaluate(() => document.querySelector('#modecards [aria-pressed="true"]').dataset.mode === 'rings'));
    console.log('data info:', await page.evaluate(() => document.getElementById('datatitle').textContent + ' / ' + document.getElementById('datasub').textContent));
    // forget
    await page.click('#gearbtn'); await sleep(400);
    await page.click('#forget');
    await page.waitForSelector('#pickbtn', { visible: true, timeout: 90000 });
    check('forget: picker again', await page.evaluate(() => !document.getElementById('pick').hidden));
    // the real file by drag-and-drop (fetched in the page from the test server, then dropped)
    await page.evaluate(async (u) => {
      const b = await fetch(u).then((r) => r.blob());
      const dt = new DataTransfer(); dt.items.add(new File([b], 'Data.rsdk'));
      window.dispatchEvent(new DragEvent('dragenter', { dataTransfer: dt, bubbles: true, cancelable: true }));
      window.dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }));
    }, dataUrl);
    await page.waitForFunction('window.__tfReady', { timeout: 240000 }).catch(() => {});
    check('drag-and-drop of the real file -> ready', await page.evaluate(() => !!window.__tfReady));
    await page.goto(byoUrl, { waitUntil: 'load' });
    await page.waitForFunction('window.__tfReady', { timeout: 240000 }).catch(() => {});
    check('dropped file stored (reload)', await page.evaluate(() => !!window.__tfReady && document.getElementById('pick').hidden));
    // map.html with the stored data, and in a fresh context without
    await page.goto(new URL('map.html', byoUrl).href, { waitUntil: 'load' });
    await page.waitForFunction('window.__map && window.__map.perf && window.__map.perf.capture !== undefined', { timeout: 180000 }).catch(() => {});
    await sleep(2000);
    await shot(page, 'd10-map-page');
    check('map.html opens an act', await page.evaluate(() => !!window.__map));
    const e1 = errors.filter((e) => !/favicon/.test(e));
    check('desktop: no console errors', e1.length === 0, JSON.stringify(e1));
    fs.writeFileSync(`${out}/desktop-console.log`, logs.join('\n'));
    await ctx.close();
  }

  // ---------- phone, bring your own ----------
  {
    const { ctx, page, logs, errors } = await newPage(browser, PHONE);
    await page.goto(new URL('map.html', byoUrl).href, { waitUntil: 'load' });
    await page.waitForSelector('#gate', { visible: true, timeout: 60000 }).catch(() => {});
    await sleep(500);
    await shot(page, 'p00-map-no-data');
    await page.goto(byoUrl, { waitUntil: 'load' });
    await page.waitForSelector('#pickbtn', { visible: true, timeout: 90000 });
    await sleep(400);
    await shot(page, 'p01-first-run', true);
    check('phone first run: no horizontal overflow', (await overflow(page)) <= 0, await overflow(page));
    await (await page.$('#file')).uploadFile(process.env.DATAFILE);
    await page.waitForFunction('window.__tfReady', { timeout: 240000 });
    await sleep(400);
    await shot(page, 'p02-front', true);
    check('phone front: no horizontal overflow', (await overflow(page)) <= 0, await overflow(page));
    await page.tap('#gearbtn'); await sleep(500);
    await shot(page, 'p03-settings');
    check('phone settings: drawer full width', await page.evaluate(() => Math.round(document.getElementById('settings').getBoundingClientRect().width) === innerWidth));
    await page.tap('#setdone'); await sleep(400);
    await page.tap('#play');
    await sleep(2000); await sleep(8000);
    const f0 = await frames(page); await sleep(2000); const f1 = await frames(page);
    check('phone: game runs', f1 - f0 > 15, `${f1 - f0} frames in 2 s`);
    await shot(page, 'p04-game');
    check('phone game: no horizontal overflow', (await overflow(page)) <= 0, await overflow(page));
    const tb = await page.evaluate(() => { const r = document.getElementById('toolbar').getBoundingClientRect(); return [r.left, r.right, r.height]; });
    check('phone toolbar inside the viewport', tb[0] >= 0 && tb[1] <= 390, JSON.stringify(tb));
    const e2 = errors.filter((e) => !/favicon/.test(e));
    check('phone: no console errors', e2.length === 0, JSON.stringify(e2));
    fs.writeFileSync(`${out}/phone-console.log`, logs.join('\n'));
    await ctx.close();
  }

  // ---------- bundled (LAN build) ----------
  if (bundledUrl && bundledUrl !== '-') {
    const { ctx, page, logs, errors } = await newPage(browser, DESK);
    await page.goto(bundledUrl, { waitUntil: 'load' });
    await page.waitForFunction('window.__tfReady', { timeout: 240000 });
    check('bundled: ready without picker', await page.evaluate(() => document.getElementById('pick').hidden && document.getElementById('forget').hidden));
    await shot(page, 'b01-front');
    await page.click('#play');
    await sleep(10000);
    const f0 = await frames(page); await sleep(2000); const f1 = await frames(page);
    check('bundled: game runs', f1 - f0 > 20, `${f1 - f0} frames`);
    await shot(page, 'b02-game');
    const e3 = errors.filter((e) => !/favicon/.test(e));
    check('bundled: no console errors', e3.length === 0, JSON.stringify(e3));
    fs.writeFileSync(`${out}/bundled-console.log`, logs.join('\n'));
    await ctx.close();
  }
  await browser.close();
  const bad = results.filter((r) => !r[1]);
  console.log(`\n${results.length - bad.length}/${results.length} passed` + (bad.length ? '; failed: ' + bad.map((r) => r[0]).join(', ') : ''));
  process.exit(bad.length ? 1 : 0);
})().catch((e) => { console.error('TEST CRASH', e); process.exit(2); });
