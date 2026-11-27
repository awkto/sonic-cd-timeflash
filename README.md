# sonic-cd-timeflash

Experiments in **realtime / instant time travel** for Sonic CD (2011) on the RSDKv3 decompilation.
See [PLAN.md](PLAN.md). Issues live at gitlab.dnsif.ca/github/sonic-cd-timeflash.

```
tools/setup.sh /path/to/Data.rsdk   # your own copy of the game data; never committed
tools/run.sh 8 shots/smoke          # headless run under Xvfb -> shots/smoke-final.png + .log
RSDK_DUMP=1 tools/run.sh 3 shots/dump   # dump stage lists + global variables
```

## Credits / license
- Engine: [RSDKv3-Decompilation](https://github.com/RSDKModding/RSDKv3-Decompilation) by the RSDKModding team
  (Rubberduckycooly, RMGRich and contributors). Original RSDK by Christian "Taxman" Whitehead.
  Licensed under `engine/LICENSE.md`: non-commercial, Plus DLC disabled in any shared builds, no game assets.
- Scripts: [RSDKv3-Script-Decompilation](https://github.com/RSDKModding/RSDKv3-Script-Decompilation),
  original scripts by Christian Whitehead.
- This project is not affiliated with SEGA. You need your own copy of Sonic CD.

## Test harness (deterministic, frame-exact)
Engine-side, all opt-in via environment variables (vanilla behaviour is unchanged when none are set).
Code: `engine/RSDKv3/TestHarness.cpp`. The screenshot hook needs the software renderer (`HardwareRenderer=false`).

| Variable | Effect |
|---|---|
| `RSDK_TURBO=1` | no pacing at all (fast); results depend only on the engine frame count |
| `RSDK_FIXED_FPS=N` | sleep-pace the loop at N fps, works under Xvfb where vsync does not throttle |
| `RSDK_EXIT_FRAME=N` | exit cleanly after N engine frames (frame 0 is the first) |
| `RSDK_INPUT=file` | scripted input, lines `<frame> <button> down\|up`; `#` comments. Buttons: `up down left right A B C start`, or any SDL scancode name (`F1`, `Return`, ...), which is also delivered as a real SDL key event so hotkeys work. While a script is loaded the physical keyboard is ignored. Events for frame N are applied before frame N runs. |
| `RSDK_SHOT_FRAMES=a,b,c` + `RSDK_SHOT_DIR=dir` | write `dir/frameNNNNN.png` of the rendered frame (424x240, before the dim overlay) |
| `RSDK_TRACE=1\|file` | one line per frame: `frame list pos stage gameMode stageMode px py xvel yvel gvel ent0type ent0state` (px/py are `>>16`; `1` prints to stdout with a `TRACE ` prefix) |
| `RSDK_SEED=N` | `rand()` seed, default 1 when any harness variable is set (vanilla seeds from the clock) |

Wrapper: `tools/play.sh <outdir> <exit-frame> [input-file] [shot-frames]` boots a stage
(`STAGE_LIST`/`STAGE_POS`, default `1/0` = R11A), runs the input and writes `trace.txt`, `run.log` and PNGs.
`PACE=turbo` (default) or `PACE=60`. Example:

```
tools/remote.sh 'tools/play.sh shots/run1 480 tests/r11a_run_right.input 200,320,350'
tools/remote.sh 'tests/check_determinism.sh'    # runs twice, diffs trace + screenshots
```
Notes: in R11A Sonic gains control at about frame 196 (the intro runs first); the on-screen timer starts there.

## Debug time-period swap (issue #3)
Set `[TimeFlash] DebugSwap=true` in `settings.ini` (or `RSDK_DEBUG_SWAP=1`; `tools/play.sh` enables it unless `DEBUG_SWAP=0`).
F1/F2/F3/F4 then request Present/Past/Good Future/Bad Future instead of their usual dev-menu/fullscreen meaning.
The engine writes the mod global `TimeFlash.Request` (declared in `mod/TimeFlash/Data/Game/Game.xml`); the player's
`ObjectMain` calls `TimeFlash_Swap` (Global/StageSetup.txt), which saves the player, sets `TimeFlash.Active` and calls
`LoadStage()`. The engine then loads the new stage and runs its first update, camera and draw in the same frame, logging
`TF: swap ... load=NN ms`. Every `TitleCards/R?_TitleCard.txt` ends its startup with `TimeFlash_Arrive`, which restores the
player and skips the fade and title card. Tests: `tests/r11a_debug_swap.input`, `tests/r31a_debug_swap.input`,
`tests/check_swap_determinism.sh`.

### Zero-hitch swap: per-period snapshots (issue #8)
A swap used to reload the target period from Data.rsdk (about 55 ms on the 2 vCPU droplet: ~25 ms parsing the global scripts,
~12 ms the stage scripts, ~10 ms startup objects, plus SFX, tileset, a mod-folder rescan). Now, when a normal stage load starts for
an act with several periods (R11A-D, R13C/D, ...), every other period of the act is loaded once through the slow path ("act start",
about +200 ms once per act) and the loaded state is copied out (`engine/RSDKv3/TimeFlash.cpp`, "Per-period stage snapshots"):
tileset, collision masks, 128x128 chunks, layouts and parallax, palette bank 0, compiled script code/jump tables/function and object
tables/type names, object placement, boundaries, title card text, stage SFX buffers (adopted, not copied), sprite-sheet surfaces and
pixels, and caches of the animation files, the static text file and the music file bytes that the startup scripts read.
A swap restores that with memcpy and still runs `ProcessStartupObjects` live (its disk reads are now cache hits), so object state,
`TimeFlash_Arrive` and the camera behave as before. Snapshots are only built when DebugSwap is on, and only for the act being played
(about 7.4 MB + 3-4 MB SFX + 3-5 MB music files for a four-period act). The mod folder is no longer rescanned during a swap.
- `RSDK_SWAP_RELOAD=1` keeps the old reload path (for comparisons).
- `RSDK_SWAP_HASH=1` prints FNV hashes of all loaded state before/after the startup scripts of every swap.
- `tests/check_swap_snapshot.sh` runs R11A, R31A, R13C (act 3) and a 110-swap stress run in both modes and compares trace, screenshots
  and state hashes. `tests/swap_perf.sh <r11a|r31a> [runs]` prints per-swap load time and swap-frame wall time.
- The run log has `TF: prof ...` (per-phase ms of every load) and, at exit, `TF: frametime ...` (swap frame vs neighbours).
Limits: snapshots are of the freshly loaded state, so runtime edits made by scripts (tiles, palette, layouts) in the period you left
are not carried over; they are reset to the pristine period exactly as the reload path did. HW renderer: `UpdateHardwareTextures` still
runs on every swap (not measured on the droplet, which has no GPU). Music still restarts (issue #7).

### Spawn safety and refused swaps (issue #6)
The swap keeps absolute X/Y, but the target period's layout differs (R11A is 86x16 chunks, R11B/C/D are 86x8; elsewhere the sizes match
but the terrain does not). After the target period is loaded and the player restored, `TF_FixSpawn` (`TimeFlash.cpp`) checks the landing spot
against the new layout, using the real collision masks of the player's collision plane:
- The hitbox (current animation frame) must not overlap solid or top-only tiles (the bottom 4 rows are ignored so slopes work), must be inside the
  layout and the camera boundaries (current and new), and there must be something to land on below (otherwise he would fall out of the level).
- Position remap: all periods of an act share their top-left origin (R11A's extra 8 chunk rows are an underground area below the shared part),
  so X/Y are kept as they are, then clamped into the target layout/boundaries (R11A start y=1898 becomes the bottom row of R11B).
- If the spot is not safe: search vertically (up first, then down, 4 px steps, +-400 px), then sideways (+-16..64 px) with the same vertical search.
  If he lands on ground the Y velocity is zeroed (angle and collision mode reset to floor); momentum is otherwise kept.
- If nothing is found the swap is rolled back: the script globals are restored, the previous period is loaded again in the same frame and
  `TimeFlash.Refused` makes the player script play a sound (`SFX_G_TIRED`). Cost of a refused swap is two loads (about 5 ms).
- Script-side refusals (`TimeFlash_Swap`, `Global/StageSetup.txt`) also set `TimeFlash.Refused`: death, drowning, hit/hurt, outta-here, tube, spinning top,
  water current, 3D ramp, hang bar, hugged, size change, control taken away (signpost/act finish), a Time Warp or ActFinish object present, act 3 F1/F2,
  and (act 3 only) a boss object near the camera (`TimeFlash.Boss`, set by the engine from object type names containing Boss/Eggman/Metal Sonic).
  A paused game never gets a swap (the hotkey is ignored unless the stage is running).
- Water (Tidal Tempest): the Water object's Y and the global `Stage.NewWaterLevel` are carried across a swap (otherwise its startup resets them to
  the stage's placement level). The target period's own level triggers still move the water afterwards.
- Env: `RSDK_LAYOUT_MAP=1` prints an ASCII solidity map of each loaded layout, `RSDK_SPAWN_DEBUG=1` prints the column around a moved spawn,
  `RSDK_SWAP_FAIL=1` pretends no safe spot exists (tests the rollback).
- Tests: `tests/check_spawn_safety.sh` (inputs `tests/spawn_*.input`, `r13c_boss_swap.input`, `swap_sweep.input`).
Known gaps: the vertical search can move him up to 400 px (the camera snaps to follow); in-level boundary and water triggers of the target period are
not replayed (boundaries are the target period's start values, clamped to contain the player); a player standing on a moving platform or inside a
loop/corkscrew is treated like any other position; Tails / 2P follower not handled; with `RSDK_SWAP_RELOAD=1` behaviour is the same (the check runs on the live layout).

### Visual transition swap (issue #14)
**Shift+F1-F4** (web: **5-8**) swap like F1-F4, but the old period stays visible for `TransitionFrames` frames (default 40)
and the new one spreads through it. F1-F4 / 1-4 are still instant. **F6** (web **9**) cycles the effect, **F7** (web **0**) toggles live/frozen;
the choice is printed, put in the window title and shown as a toast on the web page. Settings: `[TimeFlash] TransitionStyle=tiles|dither|radial|blinds`,
`TransitionFrames=40`, `TransitionLive=true`; env overrides `RSDK_TRANS_STYLE`, `RSDK_TRANS_FRAMES`, `RSDK_TRANS_LIVE`.
- Gameplay is not affected: physics, collision and objects are the new period from the swap frame on (same swap path, same cost).
- **Live mode** (default, code in `engine/RSDKv3/TFTransition.cpp`): at the swap, before the new period loads, the old period's
  drawing data is copied (layouts of the active layers, parallax, chunk visuals, tileset pixels, palettes: about 0.8 MB, 0.15-0.65 ms).
  Every transition frame, before each tile-layer slot of `DrawStageGFX`, the frame so far is copied into a ghost buffer and the
  OLD period's layer of that slot is drawn into it (the SW layer functions read their data through `tfDraw`, which normally points at
  the live globals). After the new layer is drawn, the masked pixels are taken from the ghost buffer. Objects are drawn between the
  slots as usual, so sprites and the HUD always come from the new period and sit on top of both. Both periods scroll, parallax and
  animate their BG scroll live; the old period's palette and animated tiles are frozen at the swap.
- **Frozen mode**: the last pre-HUD frame of the old period is shifted by the camera movement and composited before the HUD.
- Masks are anchored to the world (they move with the terrain). "Near Sonic" = distance to the segment from where he swapped to where he is now.
  - `tiles`: 16x16 world tiles flip in a hashed order biased towards Sonic, each flashes when it flips.
  - `dither`: 2x2-pixel Bayer dissolve with a soft front spreading from Sonic.
  - `radial`: a circle grows from Sonic with a bright, sparkling rim.
  - `blinds`: 16 px slats open from the middle, near Sonic first.
- Cost on the 2 vCPU droplet: 1.0-2.3 ms extra per transition frame on average (tiles cheapest, blinds/dither most; single frames up to about 4 ms),
  frozen mode 0.6-1.2 ms. The swap itself is unchanged (2.2-2.4 ms; the ghost copy adds 0.15-0.65 ms). Normal frames are unchanged
  (median 5.37 ms vs 5.52-5.56 ms on main for the R11A swap test).
- SW renderer only (the web build uses it); under the HW renderer or in HQ 3D modes the swap is instant.
- Tests: `tests/r11a_trans.input`, `tests/r12a_trans.input`, `tests/trans_sheets.sh [styles] [live]` (contact sheet + GIF per style in `shots/issue14/`, via `tools/trans_sheet.py`).
  `tests/check_trans_determinism.sh` (every style twice: identical traces and screenshots, and the trace equals an instant swap's).
  `node tools/wasm-test.js <url> <outdir> trans` checks the web keys (5-8, 9 + toast, Shift+F3).
  The harness accepts `LShift`/`RShift`/`LCtrl` in input files and sets the modifier on injected key events.

## Web build (WebAssembly, issue #10)
`tools/build-wasm.sh` builds the engine with Emscripten (emsdk 3.1.74, installed on demand; run it on the build droplet:
`tools/remote.sh 'tools/build-wasm.sh --bundle game/Data.rsdk'`). SDL2, ogg and vorbis come from Emscripten ports, the
software renderer is used (SDL_Renderer on WebGL), the loop is `emscripten_set_main_loop`, theora is replaced by a stub (videos are
skipped), and the Plus code is off. Output (plain static files):
- `dist/web/`: `index.html`, `config.js`, `RSDKv3.{js,wasm,data}`. **No game data.** The page asks for your own `Data.rsdk` once and keeps it
  in IndexedDB (never uploaded). This is the build for GitHub Pages (#11).
- `dist/web-bundled/`: the same plus `Data.rsdk` next to it (`config.js` says `bundled`). **Never publish this one** (#12, LAN only).
- `RSDKv3.data` holds `settings.ini` (`web/settings.web.ini`: DevMenu off, DebugSwap on), `mods/TimeFlash` and `modconfig.ini`.
- Controls: arrows, Z/X/C jump, Enter start. F1-F4 or 1-4 swap period, 5-8 swap with a transition, 9 next effect, 0 live/frozen (F-keys are `preventDefault`ed by the page).
- Saves (`SData.bin`, `SGame.bin`) are copied to IndexedDB when the game rewrites them. `?list=1&pos=4` boots straight into a stage
  (StartingCategory/StartingScene), `?fps=1` shows an engine fps counter.
- `tools/wasm-test.js` is the headless-Chrome check (puppeteer, SwiftShader) used for verification.
- Credit: the idea follows the upstream web-build PR RSDKModding/RSDKv3-Decompilation#197 (some100); the code here is our own.

## Native test builds (Linux / Windows)

`tools/remote.sh 'tools/package-native.sh [linux|windows|all]'` builds `dist/timeflash-linux-x86_64.tar.gz`
(ubuntu:22.04 container, SDL2/ogg/vorbis/theora bundled in `lib/`, rpath `$ORIGIN/lib`, `run.sh`) and
`dist/timeflash-windows-x64.zip` (mingw-w64 cross build, static single .exe; toolchain `engine/platforms/mingw-w64.cmake`,
platform file `engine/platforms/MinGW.cmake`). Both have DLC off, the software renderer, `settings.ini` with `DebugSwap=true`,
the mod, and no game data (users add their own `Data.rsdk`). `tools/native/verify.sh linux|container|wine` runs a package
under Xvfb with scripted swaps and screenshots (needs `game/Data.rsdk`, test only).
