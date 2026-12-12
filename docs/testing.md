# Testing

TimeFlash is tested with a deterministic, frame-exact test harness built into the engine: scripted input, a per-frame trace and
screenshots, so a run can be repeated byte for byte and compared with an earlier build. The `tests/check_*.sh` scripts are the
regression suite; most other files in `tests/` are their input scripts (`*.input`) or media helpers that make contact sheets and GIFs.

## Setup

Everything needs your own `Data.rsdk` (the tests read the game data at runtime; nothing from it is committed).

```
tools/setup.sh /path/to/Data.rsdk   # builds the engine (dev build) into engine/build and prepares game/ (Data.rsdk stays local, gitignored)
tools/run.sh 8 shots/smoke          # headless run under Xvfb -> shots/smoke-final.png + .log
RSDK_DUMP=1 tools/run.sh 3 shots/dump   # dump stage lists + global variables
```

`tools/setup.sh` installs the build and test packages with apt (SDL2, GLEW, ogg / vorbis / theora, Xvfb, xdotool, ImageMagick,
ffmpeg) when they are missing. The test runs are CPU heavy; `tools/remote.sh '<command>'` syncs the repo (including your local
`game/Data.rsdk`) to a remote build host of your own over ssh, runs the command there and pulls `shots/` back
(host from `TF_HOST` or the gitignored `tools/.remote-host`).

## The harness
Engine-side, all opt-in via environment variables (vanilla behaviour is unchanged when none are set).
Code: `engine/RSDKv3/TestHarness.cpp`. The screenshot hook needs the software renderer (`HardwareRenderer=false`).

| Variable | Effect |
|---|---|
| `RSDK_TURBO=1` | no pacing at all (fast); results depend only on the engine frame count |
| `RSDK_FIXED_FPS=N` | sleep-pace the loop at N fps, works under Xvfb where vsync does not throttle |
| `RSDK_EXIT_FRAME=N` | exit cleanly after N engine frames (frame 0 is the first) |
| `RSDK_INPUT=file` | scripted input, lines `<frame> <button> down\|up`; `#` comments. Buttons: `up down left right A B C start`, or any SDL scancode name (`F1`, `Return`, ...), which is also delivered as a real SDL key event so hotkeys work. While a script is loaded the physical keyboard is ignored. Events for frame N are applied before frame N runs. |
| `RSDK_SHOT_FRAMES=a,b,c` + `RSDK_SHOT_DIR=dir` | write `dir/frameNNNNN.png` of the rendered frame (424x240, before the dim overlay) |
| `RSDK_TRACE=1\|file` | one line per frame: `frame list pos stage gameMode stageMode px py xvel yvel gvel ent0type ent0state` (px/py are `>>16`; `1` prints to stdout with a `TRACE ` prefix); more columns are listed below |
| `RSDK_SEED=N` | `rand()` seed, default 1 when any harness variable is set (vanilla seeds from the clock) |

Wrapper: `tools/play.sh <outdir> <exit-frame> [input-file] [shot-frames]` boots a stage
(`STAGE_LIST`/`STAGE_POS`, default `1/0` = R11A), runs the input and writes `trace.txt`, `run.log` and PNGs.
`PACE=turbo` (default) or `PACE=60`. Example:

```
tools/play.sh shots/run1 480 tests/r11a_run_right.input 200,320,350
tests/check_determinism.sh                       # runs twice, diffs trace + screenshots
```
Notes: in R11A Sonic gains control at about frame 196 (the intro runs first); the on-screen timer starts there.

### More harness switches

The sections of [how-it-works.md](how-it-works.md) list the switches that belong to each feature. The most used ones:

| Variable / input line | Effect |
|---|---|
| `<frame> tfpast\|tfpresent\|tffuture down\|up` | press the TimeFlash X / Y / B buttons through their configured keys |
| `<frame> tfset <name> <n>` | change a live setting as the Android / web pages do (`soundtrack`, `spindash`, `tspeed`, `camera`, `jumpsound`, `jumpvolume`, `rules`, `noboss`, `noflightassist`, `gamemode`, `zoom`, `zoomcycle`, `ffspeed`, `skipactend`, `tpool`, `tcycle`) |
| `<frame> teleport <x> <y> [speed]` | move the player (also snaps the camera) |
| `<frame> global <name> <value>`, `<frame> gprint <global>` | set / print a script global |
| `<frame> pvalue <n> <value>` | set `Player.ValueN` |
| `<frame> music <track>`, `<frame> sfx <id> [loop]` | call `PlayMusic` / `PlaySfx` |
| `<frame> objs <name\|*> [x1 x2]` | list live entities whose type name contains `<name>` |
| `<frame> tile <cx> <cy> [chunk]`, `<frame> tinfo <x> <y>` | print (and set) a foreground layout entry, print the 16x16 tile at a pixel |
| `<frame> map` | run the level map self test inside that frame (must not change the game) |
| `LShift` / `RShift` / `LCtrl` as buttons | set the modifier on injected key events |
| `RSDK_SFX_LOG=1` | log every sound effect (`TF: sfx frame=N id=25 Tired` = a refused travel) |
| `RSDK_AUDIO_DUMP=out.wav` | write the final mixed audio (SDL dummy driver; run with `PACE=60`) |
| `RSDK_SFX_MUTE=1` | music only (`2`: mute the game SFX but keep the warpstrip sound slice) |
| `RSDK_MUSIC_EXPORT=dir` | write the oggs the act uses, for analysis only (never commit them) |
| `RSDK_SWAP_RELOAD=1` | use the old reload path for a swap instead of the snapshots (for comparisons) |
| `RSDK_SWAP_HASH=1` | print hashes of all loaded state before / after each swap |
| `RSDK_SWAP_FAIL=1` | pretend no safe landing spot exists (tests the rollback) |
| `RSDK_LAYOUT_MAP=1`, `RSDK_SPAWN_DEBUG=1` | ASCII solidity map of each layout, the column around a moved spawn |
| `RSDK_OBJ_LIST=<text>`, `RSDK_OBJ_VALUES=1`, `RSDK_WATCH_ENT=<n>` | list matching objects at load, add values 0-7 to listings, print one entity per frame |
| `RSDK_TRANS_SEED=N`, `RSDK_TRANS_WARPSHEET=file` | seed of the random transition picks, a replacement warpstrip sheet |
| `RSDK_UI_SHOT_SCALE=N` | scale of the front end layer in harness screenshots (default 3) |
| `RSDK_MAP_TYPES=file` | append "type name / script" of every compiled script (input of `tools/gen-object-groups.py`) |

Trace columns after the 13 base ones: `wtimer wdest ssh inv top` (time post charge, destination, shoes, invincibility, top speed;
`rings` is `Player.Value0`), then `tfsel tfarmed tfcredits tfflash soundtrack origctl` (play modes), then `angle cmode grav plane
clock ptimer` (player angle, collision mode, gravity, collision plane, control lock, timer).

`tools/play.sh` takes `TF_MODE=ini` / `DEBUG_SWAP=ini` to let settings.ini decide, and defaults `RSDK_TRANS_STYLE=instant` for
debug-key runs, so the F1-F4 swap tests keep their hard cut.

## Regression tests

Run each from the repo root after `tools/setup.sh`; each exits non-zero on a failure.

| Script | Checks |
|---|---|
| `tests/check_determinism.sh` | the same run twice gives the identical trace and screenshots |
| `tests/check_swap_determinism.sh` | the same for a debug-key swap |
| `tests/check_swap_snapshot.sh` | snapshot swaps give the same trace, screenshots and state hashes as the reload path (R11A, R31A, R13C, a 110-swap stress run) |
| `tests/check_trans_determinism.sh` | every transition style twice: identical, and the trace equals an instant swap's; anchored end conditions, warpstrip fallback, the random pool |
| `tests/check_spawn_safety.sh` | landing spot search, blocked player states, act 3 / boss refusals, rollback |
| `tests/check_gameplay_warp.sh` | Classic mode: time posts warp in place with the transition, carry-over, refusals, DashOnly |
| `tests/check_modes.sh` | the play modes, their buttons, costs and refusals, live settings, the transition pool and cycle |
| `tests/check_rules.sh` | the play rules (#73): `NoBoss` / `NoFlightAssist` in settings.ini, env and per slot (`RSDK_SLOT_DUMP`, `SaveSlots.java`), the script globals, live changes, a running slot keeps its own; `BASE=<dir with a build of main>` also compares act-end traces with main byte for byte |
| `tests/check_future.sh` | the Future mode (#74): a new game in R11C, act ends R11C -> R12C -> R13C -> R31C, Good Future credits, level select, no travel, switching a slot's mode in both directions |
| `tests/check_period.sh` | the Past, Present and Bad Future only modes (#79): start stage, act ends in the same period, saves, level select, no travel, mode names, switching a slot's mode, No boss endings |
| `tests/check_noboss.sh` | the No boss rule (#75): act 2 end -> next zone act 1 in every zone and period, saved like a finished act 3, Metallic Madness 2 -> the ending and a finished slot |
| `tests/check_noflightassist.sh` | the Tails flight off rule (#76): Tails' second jump press does nothing in the air and under water, Sonic unchanged |
| `tests/check_jumpsound.sh` | `JumpSound=cd\|classic\|hybrid` loads the right file into the jump's slot, live switches between all three, jumping right after a switch and switching during a jump |
| `tests/check_music_sync.sh` | music continuity across swaps (needs numpy, matplotlib, ffmpeg; uses `tests/music_verify.py`) |
| `tests/check_audio_stall.sh` | the audio lock: static check, the busy-channel ring pickup, the watchdog, random soaks (`tests/audio_soak.py`) |
| `tests/check_object_continuity.sh` | rings, badniks, monitors, platforms, the generator, lamp posts across swaps |
| `tests/check_continuity.sh` | period links: loops, swinging / rotating platforms, glass bumpers, keeping a grounded run grounded |
| `tests/check_machine.sh` | the Past machine and the Good Future credit: Free mode and the debug keys visit the Good Future without destroying it, a real destroy keeps it destroyed through all periods, credit only after a destroy; Classic / Rings unchanged |
| `tests/check_camera.sh` | `classic` matches the golden file `tests/check_camera.golden` byte for byte; `mania` follow rules |
| `tests/check_zoom.sh` | zoom levels, HUD anchoring, object activation, live switching, Zoom 0 identical to a build without zoom (`BASE=<dir>`) |
| `tests/check_zoom_wrap.sh` | zoomed in Tidal Tempest 2 / 3's vertical wraps: Sonic falls through the loop without dying, as often as at the default level |
| `tests/check_skip_ff.sh` | fast-forward gives the same game state as normal speed; act-end skip score and timing |
| `tests/check_front.sh` | front end: new game, save slots 1-8, mode lock, delete, overwrite warning, classic menus, quick play |
| `tests/check_native.sh` | the native front mode of the Android app (`NativeFront`): new game / continue / level select from `NativeStart`, the pause menu's Exit and game over quit instead of opening the title, intro, classic menus; the app's Java slot reader (`SaveSlots.java`, needs a JDK) gives the same slot data as the engine, and its delete / change mode are what the engine then sees |
| `tests/check_map.sh` | opening the level map does not change the game (identical trace, state hash) |
| `tests/swap_perf.sh <r11a\|r31a> [runs]` | per-swap load time and swap-frame wall time (a measurement, not a pass / fail test) |

Media helpers (`tests/*_sheets.sh`, `tests/issue*_media.sh`, `tests/gw_sheet.sh`, `tests/obj_sheets.sh`, `tools/trans_sheet.py`,
`tools/issue37_sheet.py`) write contact sheets, GIFs and videos into `shots/` (gitignored) for looking at a change by eye.
Their file names are historical.

## Web and browser checks

Headless Chrome (puppeteer) scripts against a local web build, `dist/web` (bring your own data) or `dist/web-bundled` (built with
`tools/build-wasm.sh --bundle game/Data.rsdk`; never publish that one):

| Script | Checks |
|---|---|
| `tools/wasm-test.js <url> <outdir> [mode]` | boot, keys, modes, transitions, aspect, recording |
| `tools/webui-test.js` | page layout: front screen, toolbar, settings panel |
| `tools/fe-web-test.js` | the in-engine front end on the web |
| `tools/ff-web-test.js` | fast-forward and act-end skip |
| `tools/zoom-web-test.js` | zoom: URL option, V key, toolbar, a travel while zoomed |
| `tools/map-test.sh [overlay\|standalone]` | the level map overlay and `map.html` (via `tools/map-test.js`) |

Set `CHROME` to a Chrome / chrome-headless-shell binary and `PUPPETEER` to a puppeteer install if they are not found.

## Native packages

`tools/native/verify.sh linux|container|wine` extracts a package from `dist/`, drops in `game/Data.rsdk` (for the test only), boots
R11A under Xvfb with scripted swaps and takes screenshots.
