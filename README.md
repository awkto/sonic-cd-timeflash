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
Known limits: R11A is 2048 px tall but R11B/C/D are 1024 px, so swapping in R11A's start area (y ~1900) puts Sonic out of the
target layout (he dies); other layouts in R11/R12/R31 match.
