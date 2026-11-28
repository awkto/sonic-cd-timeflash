// TimeFlash web: 60 fps gameplay recorder (#35).
//
// Main path (WebCodecs): the engine calls Module.tfOnFrame() right after every presented frame. Each call wraps the canvas in a
// VideoFrame stamped with the engine's own frame count (n / 60 s), so the video is an exact 60 fps copy of what the game drew,
// whatever the browser's frame rate does. The game audio is taken from SDL's WebAudio ScriptProcessorNode (its output buffer is
// copied after SDL fills it) and stamped by sample count. VP9 (or VP8) + Opus, muxed to WebM by webm-muxer (MIT, pinned below).
// Fallback (no WebCodecs): canvas.captureStream(60) + the SDL audio node into a MediaStreamDestination, MediaRecorder.
// Nothing here blocks the game: encoding is asynchronous; frames are never dropped (the encoder queue may grow instead).
(function () {
  "use strict";
  var MUXER_URL = "https://cdn.jsdelivr.net/npm/webm-muxer@5.1.4/build/webm-muxer.js";
  var MUXER_SRI = "sha384-7htgd8/QoXFkiw1wQVAGeC7VgGWAaWO92DSetKAptXdb3dhClQ8AGGUtzCsZ3olv";
  var FPS = 60;

  function loadMuxer() {
    if (window.WebMMuxer) return Promise.resolve(window.WebMMuxer);
    return new Promise(function (res, rej) {
      var s = document.createElement("script");
      s.src = MUXER_URL; s.integrity = MUXER_SRI; s.crossOrigin = "anonymous";
      s.onload = function () { window.WebMMuxer ? res(window.WebMMuxer) : rej(new Error("webm-muxer did not load")); };
      s.onerror = function () { rej(new Error("could not load the WebM muxer from " + MUXER_URL)); };
      document.head.appendChild(s);
    });
  }
  function sdlAudio(M) { var a = M.SDL2 && M.SDL2.audio; return a && a.scriptProcessorNode ? { ctx: M.SDL2.audioContext, node: a.scriptProcessorNode } : null; }
  function pad(n) { return (n < 10 ? "0" : "") + n; }
  function fileName() {
    var d = new Date();
    return "timeflash-" + d.getFullYear() + pad(d.getMonth() + 1) + pad(d.getDate()) + "-" + pad(d.getHours()) + pad(d.getMinutes()) + pad(d.getSeconds()) + ".webm";
  }

  function TFRecorder(opts) {
    this.M = opts.M; this.canvas = opts.canvas; this.onState = opts.onState || function () {};
    this.state = "idle"; // idle | starting | recording | stopping
    this.stats = null;
  }
  TFRecorder.supported = function () { return !!(window.VideoEncoder && window.VideoFrame) || !!(window.MediaRecorder && HTMLCanvasElement.prototype.captureStream); };
  TFRecorder.prototype.toggle = function () { return this.state === "recording" ? this.stop() : this.state === "idle" ? this.start() : Promise.resolve(); };
  TFRecorder.prototype.seconds = function () {
    if (!this.stats) return 0;
    return this.stats.mode === "webcodecs" ? this.stats.frames / FPS : (performance.now() - this.stats.t0) / 1000;
  };

  TFRecorder.prototype.start = function () {
    var self = this;
    if (this.state !== "idle") return Promise.resolve();
    this.state = "starting"; this.onState(this.state);
    var p = window.VideoEncoder && window.VideoFrame && window.AudioEncoder && !/[?&]rec=mediarecorder/.test(location.search)
      ? this.startCodecs().catch(function (e) { console.warn("TF rec: WebCodecs path failed, using MediaRecorder:", e); return self.startMediaRecorder(); })
      : this.startMediaRecorder();
    return p.then(function () { self.state = "recording"; self.onState(self.state); }, function (e) { self.state = "idle"; self.onState("error", e); throw e; });
  };

  // ---- WebCodecs: exact frames ----
  TFRecorder.prototype.startCodecs = function () {
    var self = this, M = this.M, cv = this.canvas, W = cv.width, H = cv.height, au = sdlAudio(M);
    var vcands = [{ codec: "vp09.00.10.08", mux: "V_VP9" }, { codec: "vp8", mux: "V_VP8" }];
    var vbase = { width: W, height: H, bitrate: 12e6, framerate: FPS, latencyMode: "quality" };
    var sr = au ? au.ctx.sampleRate : 48000;
    var abase = { codec: "opus", sampleRate: sr, numberOfChannels: 2, bitrate: 160000 };
    return loadMuxer().then(function (WM) {
      return Promise.all(vcands.map(function (c) { return VideoEncoder.isConfigSupported(Object.assign({ codec: c.codec }, vbase)).then(function (r) { return r.supported ? c : null; }, function () { return null; }); }))
        .then(function (ok) {
          var vc = ok.filter(Boolean)[0];
          if (!vc) throw new Error("no VP9/VP8 encoder");
          return (au ? AudioEncoder.isConfigSupported(abase) : Promise.resolve({ supported: false })).then(function (ar) { return [WM, vc, au && ar.supported]; });
        });
    }).then(function (x) {
      var WM = x[0], vc = x[1], withAudio = x[2];
      var st = self.stats = { mode: "webcodecs", codec: vc.codec, width: W, height: H, frames: 0, audioFrames: 0, sampleRate: sr, audio: withAudio,
                              maxQueue: 0, t0: performance.now(), engineFrame0: M.tfFrames | 0, keyEvery: FPS * 2, error: null };
      var target = new WM.ArrayBufferTarget();
      var muxOpts = { target: target, video: { codec: vc.mux, width: W, height: H, frameRate: FPS }, firstTimestampBehavior: "offset" };
      if (withAudio) muxOpts.audio = { codec: "A_OPUS", sampleRate: 48000, numberOfChannels: 2 }; // Opus always decodes at 48 kHz
      var mux = new WM.Muxer(muxOpts);
      var fail = function (e) { st.error = st.error || e; console.error("TF rec:", e); };
      var venc = new VideoEncoder({ output: function (c, m) { mux.addVideoChunk(c, m); }, error: fail });
      venc.configure(Object.assign({ codec: vc.codec }, vbase));
      var aenc = null;
      if (withAudio) {
        aenc = new AudioEncoder({ output: function (c, m) { mux.addAudioChunk(c, m); }, error: fail });
        aenc.configure(abase);
        // copy what SDL just wrote into the output buffer (SDL sets onaudioprocess once, at open)
        var node = au.node, orig = node.onaudioprocess;
        self._audioUndo = function () { node.onaudioprocess = orig; };
        node.onaudioprocess = function (e) {
          orig.call(this, e);
          if (!self._aenc) return;
          var b = e.outputBuffer, n = b.length, ch = Math.min(2, b.numberOfChannels), data = new Float32Array(n * 2);
          data.set(b.getChannelData(0), 0); data.set(b.getChannelData(ch - 1), n);
          var ad = new AudioData({ format: "f32-planar", sampleRate: b.sampleRate, numberOfFrames: n, numberOfChannels: 2,
                                   timestamp: Math.round(st.audioFrames * 1e6 / b.sampleRate), data: data });
          self._aenc.encode(ad); ad.close();
          st.audioFrames += n;
        };
      }
      self._venc = venc; self._aenc = aenc; self._mux = mux; self._target = target;
      M.tfOnFrame = function () {
        if (!self._venc) return;
        var n = st.frames, f;
        try { f = new VideoFrame(cv, { timestamp: Math.round(n * 1e6 / FPS), duration: Math.round(1e6 / FPS) }); }
        catch (e) { fail(e); return; }
        self._venc.encode(f, { keyFrame: n % st.keyEvery === 0 }); f.close();
        st.frames = n + 1;
        if (self._venc.encodeQueueSize > st.maxQueue) st.maxQueue = self._venc.encodeQueueSize;
      };
    });
  };

  // ---- fallback: MediaRecorder (real-time capture, frame timing is the browser's) ----
  TFRecorder.prototype.startMediaRecorder = function () {
    var self = this, au = sdlAudio(this.M);
    if (!window.MediaRecorder || !this.canvas.captureStream) return Promise.reject(new Error("this browser cannot record (no WebCodecs, no MediaRecorder)"));
    var stream = this.canvas.captureStream(FPS);
    if (au) {
      var dest = au.ctx.createMediaStreamDestination();
      au.node.connect(dest);
      dest.stream.getAudioTracks().forEach(function (t) { stream.addTrack(t); });
      this._audioUndo = function () { try { au.node.disconnect(dest); } catch (e) { /* gone */ } };
    }
    var types = ["video/webm;codecs=vp9,opus", "video/webm;codecs=vp8,opus", "video/webm"];
    var mime = types.filter(function (t) { return MediaRecorder.isTypeSupported(t); })[0] || "";
    var rec = new MediaRecorder(stream, { mimeType: mime, videoBitsPerSecond: 12e6 });
    var chunks = [];
    rec.ondataavailable = function (e) { if (e.data && e.data.size) chunks.push(e.data); };
    this._rec = rec; this._chunks = chunks;
    this.stats = { mode: "mediarecorder", codec: mime, width: this.canvas.width, height: this.canvas.height, audio: !!au, t0: performance.now(), engineFrame0: this.M.tfFrames | 0 };
    rec.start(1000);
    return Promise.resolve();
  };

  TFRecorder.prototype.stop = function () {
    var self = this, st = this.stats;
    if (this.state !== "recording") return Promise.resolve(null);
    this.state = "stopping"; this.onState(this.state);
    if (this.M.tfOnFrame) this.M.tfOnFrame = null;
    st.engineFrames = (this.M.tfFrames | 0) - st.engineFrame0;
    st.wallSeconds = (performance.now() - st.t0) / 1000;
    var done;
    if (st.mode === "webcodecs") {
      var venc = this._venc, aenc = this._aenc; this._venc = null; this._aenc = null;
      if (this._audioUndo) this._audioUndo();
      done = Promise.all([venc.flush(), aenc ? aenc.flush() : null]).then(function () {
        venc.close(); if (aenc) aenc.close();
        self._mux.finalize();
        return new Blob([self._target.buffer], { type: "video/webm" });
      });
    } else {
      done = new Promise(function (res) {
        self._rec.onstop = function () { res(new Blob(self._chunks, { type: "video/webm" })); };
        self._rec.stop();
        self._rec.stream.getTracks().forEach(function (t) { t.stop(); });
      }).then(function (b) { if (self._audioUndo) self._audioUndo(); return b; });
    }
    return done.then(function (blob) {
      st.bytes = blob.size; st.name = fileName();
      self.lastBlob = blob; self._audioUndo = null;
      var a = document.createElement("a"); a.href = URL.createObjectURL(blob); a.download = st.name;
      document.body.appendChild(a); a.click(); a.remove();
      setTimeout(function () { URL.revokeObjectURL(a.href); }, 60000);
      if (st.mode === "webcodecs") st.engineFps = +(st.frames / st.wallSeconds).toFixed(1); // below ~58: the game itself ran slow, the sound (real time) is longer
      console.log("TF rec: " + JSON.stringify(st));
      self.state = "idle"; self.onState("saved", st);
      return blob;
    }, function (e) { self.state = "idle"; self.onState("error", e); throw e; });
  };

  window.TFRecorder = TFRecorder;
})();
