// TimeFlash level map (#26): the map view shared by the in-game overlay (index.html, Map button / M) and the standalone map page
// (map.html). The engine (engine/RSDKv3/TFMap.cpp) draws everything from the user's own Data.rsdk; this file only shows it:
//  - the foreground in 256 px chunks with mip levels when zoomed out, kept in an LRU cache that never drops a chunk drawn in the
//    current frame (no flicker), a few chunk renders per frame
//  - a still backdrop drawn by the engine's own parallax code, dimmed
//  - objects drawn by their own scripts ("stamps", deduplicated in the engine), in toggleable groups
//  - the player as the game draws him (current period), and a faint copy of him in the other periods (where you would land)
//  - Sonic CD: a period switcher (Present / Past / Good Future / Bad Future) for the same act, time posts, the Past machine and
//    the Metal Sonic projector highlighted, and whether they are destroyed
// Usage: const v = new TFMapView({ M: Module, root, standalone, onClose, title }); await v.openInGame(); ... v.close()
(function () {
  'use strict';
  const CHUNK = 256, MAX_BITMAPS = 160, BACK_W = 424, BACK_H = 240, BUDGET = 6;
  const GROUPS = [
    ['rings', 'Rings', true], ['monitors', 'Item boxes', true], ['enemies', 'Enemies', true], ['springs', 'Springs', true],
    ['timeposts', 'Time posts', true], ['machines', 'Machine / projector', true], ['breakable', 'Breakables', true],
    ['gimmicks', 'Gimmicks', true], ['logic', 'Logic (invisible)', false],
  ];
  const PERIOD_ORDER = { A: 0, B: 1, C: 2, D: 3 };
  const PERIOD_SHORT = { A: 'Present', B: 'Past', C: 'Good Future', D: 'Bad Future' };
  const PERIOD_COLOR = { A: '#7cc4ff', B: '#d7b46a', C: '#7ce08a', D: '#e07a7a' };
  let groupsJson = null;

  const css = `
  .tfm { position: fixed; inset: 0; z-index: 50; background: #0d0f1e; color: #f0f1fa; font: 14px/1.35 ui-sans-serif, system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
         overflow: hidden; overscroll-behavior: none; -webkit-user-select: none; user-select: none; touch-action: none; }
  .tfm canvas.view { position: absolute; inset: 0; display: block; cursor: grab; touch-action: none; }
  .tfm .bar { position: absolute; left: 0; right: 0; top: 0; display: flex; align-items: center; gap: 6px; padding: calc(6px + env(safe-area-inset-top)) 8px 6px;
              background: rgba(17,20,42,.94); border-bottom: 1px solid #30355c; flex-wrap: wrap; }
  .tfm .bar .title { font-weight: 800; font-style: italic; color: #ffc429; padding: 0 4px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; max-width: 40vw; }
  .tfm .bar .grow { flex: 1; }
  .tfm.ingame .bar { padding-right: 56px; }
  .tfm .bar #tfm-close { position: absolute; right: 8px; top: calc(6px + env(safe-area-inset-top)); }
  .tfm button { background: #181b32; color: #f0f1fa; border: 1px solid #30355c; border-radius: 10px; padding: 6px 11px; font: inherit; font-weight: 600; min-height: 36px; cursor: pointer; }
  .tfm button:hover { border-color: #969bbe; }
  .tfm button.icon { width: 40px; font-size: 18px; padding: 0; }
  .tfm .periods { display: flex; gap: 4px; flex-wrap: wrap; }
  .tfm .periods button { font-size: 13px; padding: 5px 9px; }
  .tfm .periods button.sel { color: #0c0c14; font-weight: 700; }
  .tfm .periods button.cur::after { content: ' \\25CF'; font-size: 10px; vertical-align: middle; }
  .tfm .periods button:disabled { opacity: .35; cursor: default; }
  .tfm .menu { position: absolute; left: 8px; z-index: 2; display: none; flex-direction: column; gap: 6px; padding: 8px; background: rgba(17,20,42,.98);
               border: 1px solid #30355c; border-radius: 10px; max-height: 70vh; overflow: auto; }
  .tfm .menu.open { display: flex; }
  .tfm .menu button { text-align: left; min-width: 190px; }
  .tfm .menu button.on { background: #ffc429; color: #221600; border-color: #ffc429; font-weight: 600; }
  .tfm .status { position: absolute; left: 8px; bottom: calc(8px + env(safe-area-inset-bottom)); background: rgba(17,20,42,.92); border: 1px solid #30355c;
                 border-radius: 8px; padding: 6px 9px; color: #969bbe; font-size: 12px; max-width: calc(100% - 16px); }
  .tfm .status b { color: #f0f1fa; }
  .tfm .status .bad { color: #f08a8a; } .tfm .status .good { color: #8ae09a; }
  `;
  function injectCss() {
    if (document.getElementById('tfm-css')) return;
    const s = document.createElement('style');
    s.id = 'tfm-css';
    s.textContent = css;
    document.head.appendChild(s);
  }
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; };
  const letterOf = (folder) => folder.slice(-1);

  async function loadGroups() {
    if (groupsJson) return groupsJson;
    try { groupsJson = await fetch('object-groups.json').then((r) => r.json()); } catch (e) { groupsJson = {}; }
    const out = {};
    for (const k of Object.keys(groupsJson)) out[k] = new Set(groupsJson[k]);
    groupsJson = out;
    return out;
  }

  class TFMapView {
    constructor(opts) {
      injectCss();
      this.M = opts.M;
      this.standalone = !!opts.standalone;
      this.onClose = opts.onClose || (() => {});
      this.root = el('div', this.standalone ? 'tfm' : 'tfm ingame');
      this.root.tabIndex = -1;
      this.canvas = el('canvas', 'view');
      this.g = this.canvas.getContext('2d');
      this.root.appendChild(this.canvas);
      this.show = {};
      for (const [k, , on] of GROUPS) this.show[k] = on;
      this.show.backdrop = true;
      this.show.labels = false;
      this.cam = { x: 0, y: 0, z: 1 };
      this.cache = new Map(); this.lastUsed = new Map(); this.bitmapCount = 0; this.frameNo = 0; this.usedThisFrame = 0;
      this.stamps = new Map(); // id -> {ox, oy, w, h, bmp}
      this.period = null; this.info = null; this.objects = []; this.backdrop = null; this.playerBmp = null;
      this.fling = { vx: 0, vy: 0, t: 0 };
      this.perf = {};
      this.buildUi(opts.extraBar);
      (opts.parent || document.body).appendChild(this.root);
      this.alloc();
      this.bindInput();
      this.resize();
      this.onResize = () => this.resize();
      addEventListener('resize', this.onResize);
      this.drawQueued = false;
    }

    alloc() {
      const M = this.M;
      this.buf = M._malloc(CHUNK * CHUNK * 4);
      this.sprBuf = M._malloc(512 * 240 * 4);
      this.backBuf = M._malloc(BACK_W * BACK_H * 4);
    }

    buildUi(extraBar) {
      const bar = el('div', 'bar');
      this.burger = el('button', 'icon', '☰');
      this.burger.title = 'Object groups, backdrop, labels';
      this.burger.onclick = () => this.toggleMenu();
      bar.appendChild(this.burger);
      if (extraBar) bar.appendChild(extraBar);
      this.titleEl = el('div', 'title', 'Map');
      if (extraBar) this.titleEl.style.display = 'none'; // the standalone page has its act picker there
      bar.appendChild(this.titleEl);
      this.periodsEl = el('div', 'periods');
      bar.appendChild(this.periodsEl);
      bar.appendChild(el('div', 'grow'));
      if (!this.standalone) {
        const close = el('button', 'icon', '✕');
        close.title = 'Back to the game (M / Esc)';
        close.onclick = () => this.close();
        close.id = 'tfm-close';
        bar.appendChild(close);
      }
      this.bar = bar;
      this.root.appendChild(bar);
      const menu = el('div', 'menu');
      for (const [k, label] of GROUPS) menu.appendChild(this.chip(label, k));
      menu.appendChild(this.chip('Backdrop', 'backdrop'));
      menu.appendChild(this.chip('Labels', 'labels'));
      if (!this.standalone) {
        const me = el('button', '', 'Find me');
        me.onclick = () => { this.toggleMenu(false); this.centerOnPlayer(); };
        menu.appendChild(me);
      }
      this.menu = menu;
      this.root.appendChild(menu);
      this.statusEl = el('div', 'status', 'Opening map…');
      this.root.appendChild(this.statusEl);
    }

    chip(label, key) {
      const b = el('button', this.show[key] ? 'on' : '', label);
      b.dataset.key = key;
      b.onclick = () => { this.show[key] = !this.show[key]; b.classList.toggle('on', this.show[key]); this.scheduleDraw(); };
      return b;
    }

    toggleMenu(force) {
      const open = force === undefined ? !this.menu.classList.contains('open') : force;
      this.menu.classList.toggle('open', open);
      this.menu.style.top = (this.bar.offsetHeight + 6) + 'px';
    }

    status(html) { this.statusEl.innerHTML = html; }

    // ---- open / periods -----------------------------------------------------------------------------------------------
    // in-game: the engine is parked by the caller (tf_map_pause); reads the stage being played
    async open() {
      const t0 = performance.now();
      this.groups = await loadGroups();
      const M = this.M;
      this.info = JSON.parse(M.UTF8ToString(M._tf_map_open()));
      this.perf.open = performance.now() - t0;
      const inf = this.info;
      const actNum = (inf.folder.match(/^R\d(\d)/) || [])[1] || '';
      this.titleEl.textContent = stageTitle(inf.name, inf.folder);
      void actNum;
      this.player = inf.player;
      if (inf.player.ok && inf.player.stamp && !this.standalone) {
        const [ox, oy, w, h] = inf.player.stamp;
        M._tf_map_player_stamp(this.sprBuf);
        const px = new Uint8ClampedArray(M.HEAPU8.buffer, this.sprBuf, w * h * 4).slice();
        this.playerStamp = { ox, oy, w, h };
        this.playerBmp = await createImageBitmap(new ImageData(px, w, h));
      }
      this.buildPeriods();
      const cur = inf.periods.find((p) => p.current) || inf.periods[0];
      this.firstView = true;
      await this.selectPeriod(cur.pos);
      return inf;
    }

    buildPeriods() {
      this.periodsEl.innerHTML = '';
      const ps = [...this.info.periods].sort((a, b) => PERIOD_ORDER[letterOf(a.folder)] - PERIOD_ORDER[letterOf(b.folder)]);
      this.periodButtons = {};
      for (const p of ps) {
        const L = letterOf(p.folder);
        const b = el('button', p.current && !this.standalone ? 'cur' : '', PERIOD_SHORT[L] || p.label || p.folder);
        b.title = `${p.folder}${p.current && !this.standalone ? ' (you are here)' : ''}${p.visited ? ' (as you left it)' : ''}`;
        b.disabled = !p.available;
        b.dataset.pos = p.pos;
        b.style.borderColor = PERIOD_COLOR[L] || '';
        b.onclick = () => this.selectPeriod(p.pos);
        this.periodButtons[p.pos] = b;
        this.periodsEl.appendChild(b);
      }
    }

    async selectPeriod(pos) {
      const M = this.M;
      const t0 = performance.now();
      const pj = JSON.parse(M.UTF8ToString(M._tf_map_period(pos)));
      if (!pj.ok) { this.status('This period is not available here.'); return; }
      this.perf.select = performance.now() - t0;
      const p = this.info.periods.find((x) => x.pos === pos);
      for (const [k, b] of Object.entries(this.periodButtons)) {
        const sel = +k === pos, L = letterOf(this.info.periods.find((x) => x.pos === +k).folder);
        b.classList.toggle('sel', sel);
        b.style.background = sel ? PERIOD_COLOR[L] : '';
      }
      this.clearCaches();
      this.period = { pos, folder: p.folder, live: pj.live, current: p.current, layers: pj.layers };
      this.fg = pj.layers.find((l) => l.index === 0) || pj.layers[0];
      this.objects = pj.objects.map(([name, x, y, slot, prop, state, drawOrder], i) => ({
        i, name, x, y, slot, prop, state, drawOrder, group: this.groupOf(name, drawOrder), stamp: -2,
      })).filter((o) => o.group !== 'hidden');
      this.byIndex = new Map(pj.objects.map((_, i) => [i, null]));
      for (const o of this.objects) this.byIndex.set(o.i, o);
      if (this.firstView) { this.firstView = false; this.fitStart(); } else this.keepViewInLayout();
      this.renderBackdrop();
      this.status(`${PERIOD_SHORT[letterOf(p.folder)] || p.folder}: drawing objects…`);
      this.scheduleDraw();
      await this.captureStamps(this.period);
      if (this.period && this.period.pos === pos) this.summary();
    }

    groupOf(name, drawOrder) {
      const G = this.groups;
      const has = (k) => G[k] && G[k].has(name);
      if (has('hidden') || drawOrder >= 6) return 'hidden';
      // the machine and the projector only exist (and only matter) in the Past; elsewhere they are scenery
      if (has('machines') && this.period && letterOf(this.period.folder) !== 'B') return 'gimmicks';
      for (const k of ['rings', 'monitors', 'timeposts', 'machines', 'springs', 'enemies', 'breakable']) if (has(k)) return k;
      if (/Spring/.test(name)) return 'springs';
      if (/Break|Crumble|Collapse/.test(name)) return 'breakable';
      if (/^(Boss|Eggman)/.test(name)) return 'enemies';
      return 'gimmicks';
    }

    summary() {
      const c = {};
      for (const o of this.objects) c[o.group] = (c[o.group] || 0) + 1;
      const f = this.info.flags || {};
      const L = letterOf(this.period.folder);
      const actNo = +((this.info.folder.match(/^R\d(\d)/) || [])[1] || 0);
      let s = `<b>${PERIOD_SHORT[L] || this.period.folder}</b>${this.period.current && !this.standalone ? ' (you are here)' : ''} · ` +
        `${c.rings || 0} rings · ${c.monitors || 0} item boxes · ${c.enemies || 0} enemies · ${c.timeposts || 0} time posts`;
      const mach = this.objects.filter((o) => o.name === 'Transporter' && o.group === 'machines').length, proj = this.objects.filter((o) => o.name === 'MSProjector' && o.group === 'machines').length;
      if (mach) s += ` · machine here`;
      if (proj) s += ` · Metal Sonic projector here`;
      if (!this.standalone && actNo && actNo < 3) {
        const d = (v) => (v ? '<span class="good">destroyed</span>' : '<span class="bad">intact</span>');
        s += `<br>Past machine: ${d(f.Transporter_Destroyed)} (the Good Future needs it destroyed) · Metal Sonic projector: ${d(f.MetalSonic_Destroyed)}`;
      }
      this.status(s);
    }

    // ---- stamps: objects drawn by their own scripts, in batches so the page stays responsive ------------------------------
    async captureStamps(forPeriod) {
      const M = this.M, n = this.byIndex.size;
      const t0 = performance.now();
      let first = 0, made = 0;
      while (first < n) {
        if (this.period !== forPeriod || this.closed) return;
        const r = JSON.parse(M.UTF8ToString(M._tf_map_capture(first, 48)));
        if (!r.done) break;
        first += r.done;
        for (const [id, ox, oy, w, h] of r.stamps) {
          M._tf_map_stamp(id, this.sprBuf);
          const px = new Uint8ClampedArray(M.HEAPU8.buffer, this.sprBuf, w * h * 4).slice();
          const st = { ox, oy, w, h, bmp: null };
          this.stamps.set(id, st);
          made++;
          createImageBitmap(new ImageData(px, w, h)).then((b) => { if (this.period === forPeriod) { st.bmp = b; this.scheduleDraw(); } else b.close(); });
        }
        for (const [i, sid] of r.objs) {
          const o = this.byIndex.get(i);
          if (!o) continue;
          o.stamp = sid;
          if (sid < 0 && o.group === 'gimmicks') o.group = 'logic';
        }
        this.scheduleDraw();
        await sleep(0);
      }
      this.perf.capture = performance.now() - t0;
      this.perf.objects = n;
      this.perf.stamps = made;
    }

    // ---- backdrop -----------------------------------------------------------------------------------------------------
    renderBackdrop() {
      const M = this.M;
      const p = this.player && this.player.ok && !this.standalone ? this.player : this.startPoint();
      const t0 = performance.now();
      M._tf_map_backdrop(Math.round(p.x - BACK_W / 2), Math.round(p.y - BACK_H / 2), BACK_W, BACK_H, this.backBuf);
      this.perf.backdrop = performance.now() - t0;
      const px = new Uint8ClampedArray(M.HEAPU8.buffer, this.backBuf, BACK_W * BACK_H * 4).slice();
      const forP = this.period;
      createImageBitmap(new ImageData(px, BACK_W, BACK_H)).then((b) => {
        if (this.period !== forP) { b.close(); return; }
        if (this.backdrop) this.backdrop.close();
        this.backdrop = b;
        this.scheduleDraw();
      });
    }

    startPoint() {
      const rings = this.objects.filter((o) => o.name === 'Ring').sort((a, b) => a.x - b.x);
      const o = rings[0] || this.objects[0];
      return o ? { x: o.x, y: o.y } : { x: this.fg ? this.fg.w / 2 : 0, y: this.fg ? this.fg.h / 2 : 0 };
    }

    // ---- caches -------------------------------------------------------------------------------------------------------
    clearCaches() {
      for (const v of this.cache.values()) if (v && v !== 'pending') v.close();
      this.cache.clear(); this.lastUsed.clear(); this.bitmapCount = 0;
      for (const s of this.stamps.values()) if (s.bmp) s.bmp.close();
      this.stamps.clear();
      if (this.backdrop) { this.backdrop.close(); this.backdrop = null; }
    }

    evict() {
      const cap = Math.max(MAX_BITMAPS, this.usedThisFrame * 2);
      if (this.bitmapCount <= cap) return;
      for (const [k, v] of this.cache) {
        if (this.bitmapCount <= cap * 0.8) break;
        if (this.lastUsed.get(k) === this.frameNo) continue; // never a chunk drawn in this frame (the zoomed-out flicker)
        if (v && v !== 'pending') { v.close(); this.bitmapCount--; }
        this.cache.delete(k);
        this.lastUsed.delete(k);
      }
    }

    chunk(layer, cx, cy, L, key) {
      const M = this.M;
      this.cache.set(key, 'pending');
      const t0 = performance.now();
      M._tf_map_render(layer, (cx * CHUNK) << L, (cy * CHUNK) << L, CHUNK, CHUNK, L, this.buf);
      const dt = performance.now() - t0;
      const pf = this.perf.chunks || (this.perf.chunks = {});
      const e = pf[L] || (pf[L] = { n: 0, ms: 0 });
      e.n++; e.ms += dt;
      const px = new Uint8ClampedArray(M.HEAPU8.buffer, this.buf, CHUNK * CHUNK * 4);
      let any = false;
      for (let i = 3; i < px.length; i += 4) if (px[i]) { any = true; break; }
      if (!any) { this.cache.set(key, null); return null; }
      const copy = px.slice();
      const forP = this.period;
      createImageBitmap(new ImageData(copy, CHUNK, CHUNK)).then((bmp) => {
        if (this.period === forP && this.cache.get(key) === 'pending') { this.cache.set(key, bmp); this.bitmapCount++; this.scheduleDraw(); } else bmp.close();
      });
      return 'pending';
    }

    // ---- drawing ------------------------------------------------------------------------------------------------------
    scheduleDraw() {
      if (this.drawQueued || this.closed) return;
      this.drawQueued = true;
      requestAnimationFrame(() => { this.drawQueued = false; this.draw(); });
    }

    resize() {
      const dpr = devicePixelRatio || 1;
      this.canvas.width = Math.round(innerWidth * dpr);
      this.canvas.height = Math.round(innerHeight * dpr);
      this.canvas.style.width = innerWidth + 'px';
      this.canvas.style.height = innerHeight + 'px';
      this.scheduleDraw();
    }

    draw() {
      if (this.closed) return; // buffers are freed
      const g = this.g, cv = this.canvas, dpr = devicePixelRatio || 1;
      this.stepFling();
      g.setTransform(1, 0, 0, 1, 0, 0);
      g.fillStyle = '#0b0b10';
      g.fillRect(0, 0, cv.width, cv.height);
      if (!this.period) return;
      const s = this.cam.z * dpr;
      if (this.show.backdrop && this.backdrop) {
        const k = Math.max(cv.width / BACK_W, cv.height / BACK_H);
        g.imageSmoothingEnabled = true;
        g.drawImage(this.backdrop, (cv.width - BACK_W * k) / 2, (cv.height - BACK_H * k) / 2, BACK_W * k, BACK_H * k);
        g.fillStyle = 'rgba(11,11,16,0.45)';
        g.fillRect(0, 0, cv.width, cv.height);
      }
      const L = Math.max(0, Math.min(6, Math.floor(Math.log2(1 / s) + 1e-6)));
      g.imageSmoothingEnabled = s * (1 << L) < 1;
      g.imageSmoothingQuality = 'high';
      this.budget = BUDGET;
      this.frameNo++;
      this.usedThisFrame = 0;
      if (this.fg) this.drawLayer(this.fg, s, L);
      this.evict();
      this.drawObjects(s);
      this.drawPlayer(s);
      if (this.fling.vx || this.fling.vy || this.pulse) this.scheduleDraw();
    }

    drawLayer(l, s, L) {
      const g = this.g, cv = this.canvas;
      const size = CHUNK << L;
      const offX = -this.cam.x * s, offY = -this.cam.y * s;
      const mx = Math.ceil(l.w / size) - 1, my = Math.ceil(l.h / size) - 1;
      const x0 = Math.max(0, Math.floor(-offX / s / size)), x1 = Math.min(mx, Math.floor((cv.width - offX) / s / size));
      const y0 = Math.max(0, Math.floor(-offY / s / size)), y1 = Math.min(my, Math.floor((cv.height - offY) / s / size));
      // centre-out order so the middle of the screen fills in first
      const cxm = (x0 + x1) / 2, cym = (y0 + y1) / 2, list = [];
      for (let cy = y0; cy <= y1; cy++) for (let cx = x0; cx <= x1; cx++) list.push([cx, cy, (cx - cxm) ** 2 + (cy - cym) ** 2]);
      list.sort((a, b) => a[2] - b[2]);
      for (const [cx, cy] of list) {
        const key = `${l.index}:${L}:${cx}:${cy}`;
        let c = this.cache.get(key);
        this.lastUsed.set(key, this.frameNo);
        this.usedThisFrame++;
        if (c === undefined) {
          // fall back to a coarser level that is already there while this one renders
          if (this.budget-- <= 0) { this.drawFallback(l, cx, cy, L, s, offX, offY); this.scheduleDraw(); continue; }
          c = this.chunk(l.index, cx, cy, L, key);
        } else if (c && c !== 'pending') { this.cache.delete(key); this.cache.set(key, c); }
        if (c && c !== 'pending') {
          const dx0 = Math.round(offX + cx * size * s), dy0 = Math.round(offY + cy * size * s);
          const dx1 = Math.round(offX + (cx + 1) * size * s), dy1 = Math.round(offY + (cy + 1) * size * s);
          g.drawImage(c, dx0, dy0, dx1 - dx0, dy1 - dy0);
        } else if (c === 'pending') this.drawFallback(l, cx, cy, L, s, offX, offY);
      }
    }

    drawFallback(l, cx, cy, L, s, offX, offY) {
      for (let up = 1; up <= 3 && L + up <= 6; up++) {
        const P = L + up, f = 1 << up, pcx = Math.floor(cx / f), pcy = Math.floor(cy / f);
        const c = this.cache.get(`${l.index}:${P}:${pcx}:${pcy}`);
        if (!c || c === 'pending') continue;
        this.lastUsed.set(`${l.index}:${P}:${pcx}:${pcy}`, this.frameNo);
        const sub = CHUNK / f, sx = (cx - pcx * f) * sub, sy = (cy - pcy * f) * sub, size = CHUNK << L;
        const dx0 = Math.round(offX + cx * size * s), dy0 = Math.round(offY + cy * size * s);
        const dx1 = Math.round(offX + (cx + 1) * size * s), dy1 = Math.round(offY + (cy + 1) * size * s);
        this.g.drawImage(c, sx, sy, sub, sub, dx0, dy0, dx1 - dx0, dy1 - dy0);
        return;
      }
    }

    drawObjects(s) {
      const g = this.g, z = this.cam.z, dpr = devicePixelRatio || 1;
      g.setTransform(s, 0, 0, s, -this.cam.x * s, -this.cam.y * s);
      const vx0 = this.cam.x - 160, vy0 = this.cam.y - 160, vx1 = this.cam.x + innerWidth / z + 160, vy1 = this.cam.y + innerHeight / z + 160;
      const labels = [];
      const ringSt = this.ringStamp();
      for (const o of this.objects) {
        if (!this.show[o.group]) continue;
        if (o.x < vx0 || o.x > vx1 || o.y < vy0 || o.y > vy1) continue;
        const st = o.stamp >= 0 ? this.stamps.get(o.stamp) : null;
        if (o.name === 'SpecialRing' && ringSt && ringSt.bmp) {
          const k = Math.max(2.5, 0.6 / z);
          g.imageSmoothingEnabled = false;
          g.drawImage(ringSt.bmp, o.x - (ringSt.w * k) / 2, o.y - (ringSt.h * k) / 2, ringSt.w * k, ringSt.h * k);
          if (z >= 0.15) labels.push([o, 'Special Ring', '#ffe070']);
          continue;
        }
        if (st && st.bmp) {
          g.imageSmoothingEnabled = s < 1;
          g.drawImage(st.bmp, o.x + st.ox, o.y + st.oy);
        } else if (o.stamp === -2 || !st) {
          g.fillStyle = colorFor(o.name);
          g.beginPath(); g.arc(o.x, o.y, 3.5 / z, 0, Math.PI * 2); g.fill();
        }
        if (o.group === 'breakable') {
          const bx = st ? o.x + st.ox : o.x - 16, by = st ? o.y + st.oy : o.y - 16, bw = st ? st.w : 32, bh = st ? st.h : 32;
          g.fillStyle = 'rgba(255,150,40,.18)'; g.fillRect(bx, by, bw, bh);
          g.setLineDash([6 / z, 4 / z]); g.lineWidth = 2 / z; g.strokeStyle = 'rgba(255,150,40,.9)'; g.strokeRect(bx, by, bw, bh); g.setLineDash([]);
        }
        if (o.group === 'timeposts' || o.group === 'machines') {
          // keep the ones that matter for the Good Future findable at any zoom
          const isPast = o.name === 'PastPost', col = o.group === 'machines' ? '#ff6060' : isPast ? '#d7b46a' : '#7cc4ff';
          const r = Math.max(o.group === 'machines' ? 48 : 26, 9 / z);
          g.lineWidth = 3 / z; g.strokeStyle = col;
          g.beginPath(); g.arc(o.x, o.y - (st ? st.h / 4 : 0), r, 0, Math.PI * 2); g.stroke();
          if (z < 0.5) { g.fillStyle = col; g.beginPath(); g.arc(o.x, o.y, 5 / z, 0, Math.PI * 2); g.fill(); }
          const text = o.name === 'Transporter' ? 'Machine' : o.name === 'MSProjector' ? 'Metal Sonic projector' : isPast ? 'Past post' : 'Future post';
          if (o.group === 'machines' || z >= 0.3) labels.push([o, text, col]);
        } else if (this.show.labels && z >= 0.75) labels.push([o, o.name, '#fff']);
      }
      g.font = `${13 / z}px system-ui, sans-serif`;
      g.textBaseline = 'bottom';
      for (const [o, text, col] of labels) {
        g.fillStyle = col; g.strokeStyle = 'rgba(0,0,0,.85)'; g.lineWidth = 3 / z;
        const tx = o.x + 16 / z, ty = o.y - 18 / z;
        g.strokeText(text, tx, ty); g.fillText(text, tx, ty);
      }
      void dpr;
    }

    ringStamp() {
      for (const o of this.objects) if (o.name === 'Ring' && o.stamp >= 0) { const s = this.stamps.get(o.stamp); if (s && s.bmp) return s; }
      return null;
    }

    drawPlayer(s) {
      this.pulse = false;
      if (this.standalone || !this.player || !this.player.ok) return;
      const g = this.g, z = this.cam.z, here = this.period.current;
      // in another period the swap keeps X/Y but clamps into that period's layout (spawn safety, #6)
      const p = here || !this.fg ? this.player : Object.assign({}, this.player, {
        x: Math.max(16, Math.min(this.fg.w - 16, this.player.x)), y: Math.max(16, Math.min(this.fg.h - 24, this.player.y)) });
      g.setTransform(s, 0, 0, s, -this.cam.x * s, -this.cam.y * s);
      // pulsing ring where he is (in another period: where he would land, faint)
      const ph = (performance.now() % 1200) / 1200;
      const r = Math.max(22, 18 / z) * (1 + ph * 0.6);
      g.lineWidth = 3 / z;
      g.strokeStyle = `rgba(255,220,80,${(here ? 1 : 0.5) * (1 - ph)})`;
      g.beginPath(); g.arc(p.x, p.y, r, 0, Math.PI * 2); g.stroke();
      this.pulse = true;
      g.globalAlpha = here ? 1 : 0.45;
      if (this.playerBmp) {
        const k = Math.max(1, 0.5 / z), st = this.playerStamp;
        g.imageSmoothingEnabled = false;
        g.drawImage(this.playerBmp, p.x + st.ox * k, p.y + st.oy * k, st.w * k, st.h * k);
      } else {
        const a = 12 / z, dir = p.dir ? -1 : 1;
        g.fillStyle = '#ff5050';
        g.beginPath(); g.moveTo(p.x + dir * a, p.y); g.lineTo(p.x - dir * a * 0.7, p.y - a * 0.8); g.lineTo(p.x - dir * a * 0.3, p.y);
        g.lineTo(p.x - dir * a * 0.7, p.y + a * 0.8); g.closePath(); g.fill();
      }
      g.globalAlpha = 1;
      if (!here && z >= 0.3) {
        g.font = `${12 / z}px system-ui, sans-serif`; g.fillStyle = 'rgba(255,220,80,.8)'; g.textBaseline = 'top';
        g.fillText('you would arrive about here', p.x + 18 / z, p.y + 10 / z);
      }
    }

    // ---- camera -------------------------------------------------------------------------------------------------------
    fitStart() {
      if (!this.standalone && this.player && this.player.ok) { this.cam.z = 1.5; this.centerOnPlayer(); return; }
      const top = this.bar.offsetHeight, w = this.fg ? this.fg.w : 1000;
      const st = this.startPoint();
      this.cam.z = Math.min(1, Math.max(0.35, innerWidth / w));
      this.cam.x = st.x - innerWidth / this.cam.z / 3;
      this.cam.y = st.y - (top + (innerHeight - top) / 2) / this.cam.z;
    }

    // periods differ in size (R11A has 8 more chunk rows than R11B-D): keep the view centre inside the shown layout
    keepViewInLayout() {
      if (!this.fg) return;
      const cx = this.cam.x + innerWidth / 2 / this.cam.z, cy = this.cam.y + innerHeight / 2 / this.cam.z;
      this.cam.x += Math.max(0, Math.min(this.fg.w, cx)) - cx;
      this.cam.y += Math.max(0, Math.min(this.fg.h, cy)) - cy;
    }

    centerOnPlayer() {
      if (!this.player) return;
      this.fling.vx = this.fling.vy = 0;
      this.cam.x = this.player.x - innerWidth / 2 / this.cam.z;
      this.cam.y = this.player.y - innerHeight / 2 / this.cam.z;
      this.scheduleDraw();
    }

    zoomAt(sx, sy, f) {
      const wx = this.cam.x + sx / this.cam.z, wy = this.cam.y + sy / this.cam.z;
      this.cam.z = Math.min(8, Math.max(0.015, this.cam.z * f));
      this.cam.x = wx - sx / this.cam.z;
      this.cam.y = wy - sy / this.cam.z;
      this.scheduleDraw();
    }

    stepFling() {
      const f = this.fling;
      if (!f.vx && !f.vy) return;
      const now = performance.now(), dt = Math.min(0.05, (now - f.t) / 1000);
      f.t = now;
      this.cam.x += f.vx * dt; this.cam.y += f.vy * dt;
      const decay = Math.exp(-3.2 * dt);
      f.vx *= decay; f.vy *= decay;
      if (Math.abs(f.vx) * this.cam.z < 20 && Math.abs(f.vy) * this.cam.z < 20) f.vx = f.vy = 0;
    }

    bindInput() {
      const cv = this.canvas, ptrs = new Map();
      let track = [];
      cv.addEventListener('pointerdown', (e) => {
        cv.setPointerCapture(e.pointerId);
        ptrs.set(e.pointerId, { x: e.clientX, y: e.clientY });
        this.fling.vx = this.fling.vy = 0;
        track = [[performance.now(), e.clientX, e.clientY]];
        this.toggleMenu(false);
      });
      cv.addEventListener('pointermove', (e) => {
        const p = ptrs.get(e.pointerId);
        if (!p) return;
        if (ptrs.size === 1) {
          this.cam.x -= (e.clientX - p.x) / this.cam.z;
          this.cam.y -= (e.clientY - p.y) / this.cam.z;
          track.push([performance.now(), e.clientX, e.clientY]);
          if (track.length > 6) track.shift();
        } else if (ptrs.size === 2) {
          const [a, b] = [...ptrs.values()];
          const d0 = Math.hypot(a.x - b.x, a.y - b.y);
          p.x = e.clientX; p.y = e.clientY;
          const [a2, b2] = [...ptrs.values()];
          const d1 = Math.hypot(a2.x - b2.x, a2.y - b2.y);
          if (d0 > 0) this.zoomAt((a2.x + b2.x) / 2, (a2.y + b2.y) / 2, d1 / d0);
          track = [];
        }
        p.x = e.clientX; p.y = e.clientY;
        this.scheduleDraw();
      });
      const up = (e) => {
        ptrs.delete(e.pointerId);
        if (ptrs.size === 0 && track.length >= 2) { // fling: keep gliding with the release speed
          const [t0, x0, y0] = track[0], [t1, x1, y1] = track[track.length - 1];
          const dt = (t1 - t0) / 1000;
          if (dt > 0 && performance.now() - t1 < 80) {
            this.fling.vx = -(x1 - x0) / dt / this.cam.z;
            this.fling.vy = -(y1 - y0) / dt / this.cam.z;
            this.fling.t = performance.now();
            this.scheduleDraw();
          }
        }
        track = [];
        if (this.onView) this.onView();
      };
      cv.addEventListener('pointerup', up);
      cv.addEventListener('pointercancel', up);
      cv.addEventListener('wheel', (e) => { e.preventDefault(); this.zoomAt(e.clientX, e.clientY, Math.exp(-e.deltaY * 0.0015)); if (this.onView) this.onView(); }, { passive: false });
      cv.addEventListener('dblclick', (e) => this.zoomAt(e.clientX, e.clientY, 2));
    }

    // keyboard (called by the page): arrows pan, + / - zoom, [ ] previous / next period; returns true if used
    key(e) {
      const step = 120 / this.cam.z;
      switch (e.key) {
        case 'ArrowLeft': this.cam.x -= step; break;
        case 'ArrowRight': this.cam.x += step; break;
        case 'ArrowUp': this.cam.y -= step; break;
        case 'ArrowDown': this.cam.y += step; break;
        case '+': case '=': this.zoomAt(innerWidth / 2, innerHeight / 2, 1.25); return true;
        case '-': case '_': this.zoomAt(innerWidth / 2, innerHeight / 2, 0.8); return true;
        case '[': case ']': {
          const bs = [...this.periodsEl.querySelectorAll('button:not(:disabled)')];
          const i = bs.findIndex((b) => b.classList.contains('sel'));
          const n = bs[(i + (e.key === ']' ? 1 : bs.length - 1)) % bs.length];
          if (n) n.click();
          return true;
        }
        default: return false;
      }
      this.scheduleDraw();
      return true;
    }

    close() {
      if (this.closed) return;
      this.closed = true;
      this.clearCaches();
      if (this.playerBmp) this.playerBmp.close();
      const M = this.M;
      M._tf_map_close();
      M._free(this.buf); M._free(this.sprBuf); M._free(this.backBuf);
      removeEventListener('resize', this.onResize);
      this.root.remove();
      this.onClose();
    }
  }

  function colorFor(name) {
    let h = 0;
    for (const ch of name) h = (h * 31 + ch.charCodeAt(0)) >>> 0;
    return `hsl(${h % 360} 85% 60%)`;
  }
  // "PALMTREE PANIC ZONE 1 A" -> "Palmtree Panic Zone 1"
  function stageTitle(name, folder) {
    let t = titleCase(name).replace(/\s+[A-D]$/, '');
    if (!/\d/.test(t) && folder) t += ' ' + folder[2];
    return t;
  }
  function titleCase(s) { return String(s || '').toLowerCase().replace(/\b\w/g, (c) => c.toUpperCase()); }

  window.TFMapView = TFMapView;
  window.TFMapTitleCase = titleCase;
  window.TFMapStageTitle = stageTitle;
})();
