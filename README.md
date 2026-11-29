# sonic-cd-timeflash

Experiments in **realtime / instant time travel** for Sonic CD (2011) on the RSDKv3 decompilation.
See [PLAN.md](PLAN.md). Issues live at gitlab.dnsif.ca/github/sonic-cd-timeflash.

## Play in your browser
**https://awkto.github.io/sonic-cd-timeflash/** (GitHub Pages, built from `main`). Bring your own `Data.rsdk` from Sonic CD (2011:
Steam / PC, Android or iOS): choose it (or drop it on the page) once; it is checked, kept in your browser's IndexedDB and never uploaded.
Play opens the TimeFlash title with 8 save slots (#36). Settings (gear) has the mode, start stage, transitions, controls, soundtrack and screen
shape; "Forget stored Data.rsdk" removes the file.
Android APK and Linux / Windows builds: see Releases below.

```
tools/setup.sh /path/to/Data.rsdk   # your own copy of the game data; never committed
tools/run.sh 8 shots/smoke          # headless run under Xvfb -> shots/smoke-final.png + .log
RSDK_DUMP=1 tools/run.sh 3 shots/dump   # dump stage lists + global variables
```

## Credits / license
- Gameplay warp rules: the dash-only trigger and the shorter run time follow **Sonic CD Restored** (TheStoneBanana, gamebanana 534792); the power-up carry-over idea comes from the Time Travel Overhaul by the same author. No files were taken from either.
- Engine: [RSDKv3-Decompilation](https://github.com/RSDKModding/RSDKv3-Decompilation) by the RSDKModding team
  (Rubberduckycooly, RMGRich and contributors). Original RSDK by Christian "Taxman" Whitehead.
  Licensed under `engine/LICENSE.md`: non-commercial, Plus DLC disabled in any shared builds, no game assets.
- Scripts: [RSDKv3-Script-Decompilation](https://github.com/RSDKModding/RSDKv3-Script-Decompilation),
  original scripts by Christian Whitehead.
- Front-end font: [Inter](https://github.com/rsms/inter) by Rasmus Andersson, SIL Open Font License 1.1 (`engine/dependencies/all/inter/OFL.txt`).
  Text rendering: [stb_truetype](https://github.com/nothings/stb) by Sean Barrett (public domain / MIT).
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
| `RSDK_TRACE=1\|file` | one line per frame: `frame list pos stage gameMode stageMode px py xvel yvel gvel ent0type ent0state` (px/py are `>>16`; `1` prints to stdout with a `TRACE ` prefix); more columns below (play modes 24-29, continuity 30-35) |
| `RSDK_SEED=N` | `rand()` seed, default 1 when any harness variable is set (vanilla seeds from the clock) |

Wrapper: `tools/play.sh <outdir> <exit-frame> [input-file] [shot-frames]` boots a stage
(`STAGE_LIST`/`STAGE_POS`, default `1/0` = R11A), runs the input and writes `trace.txt`, `run.log` and PNGs.
`PACE=turbo` (default) or `PACE=60`. Example:

```
tools/remote.sh 'tools/play.sh shots/run1 480 tests/r11a_run_right.input 200,320,350'
tools/remote.sh 'tests/check_determinism.sh'    # runs twice, diffs trace + screenshots
```
Notes: in R11A Sonic gains control at about frame 196 (the intro runs first); the on-screen timer starts there.

## Play modes (issues #20, #21, #22, #23, #27)
`[TimeFlash] GameMode=rings|free|modern|classic|debug` (shipped default **`rings`** in all three ini files; env `RSDK_TF_GAMEMODE`).
**F5** in game (web: **5**, the **Mode** button, or the Mode dropdown next to Start at) cycles classic -> modern -> free -> rings, with a short
on-screen notice (drawn with a built-in 5x7 pixel font, no game assets), the window title and, on the web page, a toast. Shift+F5 goes back. While
TimeFlash is on, the dev menu's "reload all assets" moves to **Ctrl+F5**. The names live in one table (`tfGameModeNames` in `TimeFlash.cpp`; the
ini comments, `web/index.html` and the legend repeat them), so a rename is easy.

| Mode | Time posts | Buttons (X / Y / B, #27) | Cost |
|---|---|---|---|
| `rings` | scenery (do nothing) | **X** one period back (Present -> Past, Future -> Present), **B** one forward (Past -> Present, Present -> Future by the vanilla rule), Y unused | `RingCost=10` rings per travel |
| `free` | scenery | **X** Past, **Y** Present, **B** Future (Good first; in a Future B switches Good <-> Bad) | none |
| `modern` | each post touched = **one credit** (either direction), no charge starts; the posts say **TIME** | **X** / **B** arm a warp back / forward, it fires after `ModernRunFrames=90` of top-speed running; same button again cancels, the other re-targets | one credit, spent on arrival |
| `classic` | vanilla: hit a post, run at top speed for `RunFrames` (the old `Mode=gameplay`, #5) | ignored (X / B jump as in vanilla) | none |
| `debug` | vanilla Time Warp cutscene and reload | ignored | none |

- **Buttons** (#27, engine-side, keyboard, gamepad and the Android pad at the same time, `Input.cpp`): one press travels, there is no selector.
  **X** = Past (`KeyPast=4` A / `PadPast=2` X), **Y** = Present (`KeyPresent=22` S / `PadPresent=3` Y), **B** = Future (`KeyFuture=7` D /
  `PadFuture=1` B). Key* are SDL scancodes, Pad* SDL controller buttons (-1 = none). The gamepad uses the same face buttons as the Android screen,
  not LB/RB. **Jump conflict**: RSDK maps its buttons A, B and C to jump, and the default pad has B = button B and X = button C, so X and B used to
  jump too. In Modern / Free / Rings, while a zone stage is running (not paused, not in menus or special stages), a key or pad button that is a
  TimeFlash button does not also press its RSDK button (`TF_PadOwned` / `TF_KeyOwned`): **A is the only jump** on a gamepad and on the Android
  pad (keyboard Z/X/C stay jump, A/S/D never were). Classic / debug, the pause menu and the menus keep the vanilla mapping (B = back).
  Migration: a settings.ini from 0.1 (`KeyTravel` / `PadTravel` present) is read by position, so keyboard A / S / D stay A / S / D, and the old
  default pad buttons LB / RB / Y become X / Y / B; custom pad buttons keep their slot. The new names are written on exit.
  The engine writes the press bits to `TimeFlash.Buttons` every step (1 X, 2 Y, 4 B); the player script reads and clears them (`TimeFlash_Buttons`,
  `Global/StageSetup.txt`), so a press during a pause or a swap frame is never handled twice; one button per frame (X before Y before B). Key-down
  events of these keys are latched as well, so a tap shorter than one frame (slow browser, low fps) is not lost.
- **Targets**: Free goes to the period of the button (from the Present or the Past, B is the Good Future; in a Future, B is the other Future).
  Rings follows `Global/TimeWarp.txt`: Present -> Future is the Good Future only if the Past machine was destroyed (`Transporter_Destroyed`), so no
  cheating; B in a Future and X in the Past have nowhere to go. Hidden setting `RingsFutureChoice=vanilla|good|toggle` (ini only, default
  vanilla; env `RSDK_TF_RINGSFUTURE`): good = always the Good Future, toggle = good first and B in a Future switches. **Act 3** has only the Good
  and Bad Future (`TimeFlash_Swap` already refuses anything else): Free B switches them, X / Y are refused; Rings and Modern refuse everything.
  The period you are in, a way that does not exist, outside the zone stage list = the tired sound.
- **HUD**: Free / Rings have no selector state any more; right after a travel the vanilla time post sign next to the lives (HUD frames 15/16)
  flashes the way you went for about a second (Past = back, Future = forward; `TimeFlash.Flash` / `FlashDir`, set on a real arrival only, not on
  a rollback). Modern keeps its display: solid sign = a warp is armed, flickering = charging (posts in Classic: from `Warp.Timer` 100, as vanilla),
  "x N" credits after the sign with the HUD's own yellow X and digits, and with credits and nothing armed a faint sign that alternates Past /
  Future once a second.
- **Modern posts say TIME** (#27): a post is a credit, not a direction, so in Modern its PAST / FUTURE head is replaced by a neutral sign:
  a white-edged blue plate with TIME in a 5x7 pixel font, drawn with `DrawRect` in the post's own draw slot (`TimeFlash_PostSign` in
  `Global/StageSetup.txt`, called from `Global/PastPost.txt` / `FuturePost.txt`; no game art is copied or added). The narrow spin frames
  stay vanilla (they have no text); a used post shows the plate with dim text. Classic keeps the vanilla posts, Free / Rings posts are scenery.
- **Rings / Free** travel uses the normal swap path (`TimeFlash_Swap`, spawn check and rollback, the current transition, music sync, object
  continuity). Refusals (hurt, death, tube, act finish, boss in act 3, no safe spot, ...) = tired sound. Rings: fewer than `RingCost` = tired sound and
  no travel. The rings are taken in `TimeFlash_Arrive`, i.e. in the new period, and only when `Stage.ListPos != TimeFlash.From`: an engine rollback
  restores the pre-swap globals and arrives back at `From`, so it never charges (the rings carry across a swap in `Warp.Rings`, `Player.Value0`).
- **Modern credits** (`TimeFlash.Credits`): a post touched in Modern spins and plays its sound as usual but only adds a credit; it does not set
  `Warp.Destination` and starts no vanilla charge. X or B with a credit arms the warp (`Warp.Destination` = the direction, `TimeFlash.Armed`,
  `TimeFlash.Select` = the direction, post sound); the vanilla charge machinery does the rest (Warp Star sparkles, badnik invincibility, HUD flicker), with `RunFrames = MinFrames = LateFrames
  = ModernRun` while armed, so the "stopped too late, post lost" window is closed: slowing down just restarts the charge, the warp stays armed, and
  DashOnly does not apply. The same button again **cancels** (credit kept); the other one **re-targets** (the charge continues); Y does
  nothing. Without a credit, or a direction that does not exist from here, the press plays the tired sound. The credit is spent in `TimeFlash_Arrive` (`TimeFlash.Spend`, same From rule as
  the rings), so a script refusal, an engine rollback (the arm and the pick are restored too, it retries) or a cancel keeps it. Credits survive time
  travel within the act and reset on every normal stage load (next act, death, restart; the posts come back then too).
  **ModernRunFrames=90** (1.5 s): long enough that it needs a real run at top speed (the threshold is the vanilla `0x5F5C2`), short enough to aim at a
  stretch of the level; vanilla 204 frames is about 3.4 s and is the main reason nobody uses the posts deliberately.
- **Debug keys**: `DebugKeys=true|false` (env `RSDK_TF_DEBUGKEYS`): F1-F4 (web 1-4) jump to Present / Past / Good Future / Bad Future in any mode.
  Shipped: native **false**, dev and web **true** (the web page has a "Debug keys 1-4" checkbox next to Play, default on, remembered; `?debugkeys=0|1`).
  `debug` mode does not force them on. F6/F7 (web 9/0, the Transition button) work in every TimeFlash mode.
- **Old settings**: `Mode=debug|gameplay|both` still works when there is no `GameMode` (gameplay = classic with the keys forced off, both = classic,
  debug = debug), and `DebugSwap` is read when there is no `DebugKeys`. Precedence: `RSDK_TF_GAMEMODE` > `RSDK_TF_MODE` > ini `GameMode` > ini `Mode`;
  keys: `RSDK_TF_DEBUGKEYS` > (legacy gameplay forces off) > `RSDK_DEBUG_SWAP` > ini `DebugKeys` > ini `DebugSwap`. Env `RSDK_TF_RINGCOST`, `RSDK_TF_MODERNRUN`.
- **Web**: `?mode=rings|free|modern|classic|debug`, the dropdown, the Mode button (`Module.tfReq = 100 + mode`, engine order debug, classic, modern,
  free, rings) and key 5; the engine reports changes back with `Module.tfMode`. Remembered in localStorage (`tfMode`, `tfDebugKeys`).
- Script globals (`Data/Game/Game.xml`): `TimeFlash.GameMode/RingCost/ModernRun/PostRun/PostMin/PostLate/RingsFuture` (pushed by the engine on
  every load and mode switch), `Buttons`, `Select`, `Armed`, `Cost`, `Credits`, `Spend`, `Flash`, `FlashDir`, `Controls`.
- Harness: input lines `<frame> tfpast|tfpresent|tffuture down|up` press X / Y / B through their configured keys, `<frame> tfset
  soundtrack|spindash|tspeed <n>` makes the live settings change the Android / web pages make; trace columns 24-29
  `tfsel tfarmed tfcredits tfflash soundtrack origctl`, then (#41) 30-35 `angle cmode grav plane clock ptimer` (Player angle, collision mode, gravity, collision plane, control lock, timer); `RSDK_SFX_LOG=1` logs every sound effect (`TF: sfx frame=N id=25 Tired` = refused). `tools/play.sh` takes `TF_MODE=ini`
  / `DEBUG_SWAP=ini` to let settings.ini decide. Tests: `tests/check_modes.sh` (inputs `tests/md_*.input`), media: `tests/issue27_sheets.sh` -> `shots/issue27/` (Modern TIME posts vs Classic, HUD per mode; the older `tests/issue20_sheets.sh` shows the 0.1 selector), web: `DATAFILE=... MODE=rings DEBUGKEYS=1 node tools/wasm-test.js <url> <outdir> modes`.

### Game settings (issue #28): spindash style, soundtrack, transition speed
| Setting | Values (shipped default first) | Where | Live |
|---|---|---|---|
| `[Game] OriginalControls` | `0` Modern (Sonic 2 style), `1` Classic (Sega CD), `-1` the save decides | ini, Android settings "Spindash", web "Spindash" (also picks the peel-out variant, see below) | yes: `TF_SetSpindash` sets `Options.OriginalControls` and the save RAM byte, and the player script re-binds `ActionSpindash` / `ActionPeelout` and the camera style at once (`TimeFlash.Controls`) |
| `[Game] Soundtrack` | `jp` (JP/EU), `us`, `save` | ini, Android settings, web "Soundtrack"; env `RSDK_SOUNDTRACK` | yes, see below |
| `[TimeFlash] TransitionSpeed` | `slow` (x2 = 1.33 s), `normal` (TransitionFrames, 40 = 0.67 s), `slower` (x3 = 2 s) | ini, Android settings, web "Transition speed"; env `RSDK_TRANS_SPEED` | yes (next travel) |
| `[TimeFlash] CameraStyle` (#42) | `classic` (Sonic CD), `mania` (Sonic Mania vertical follow) | ini, Android settings "Camera", web "Camera" (`?camera=`); env `RSDK_TF_CAMERA` | yes, next frame (see "Camera style") |

- **Spindash default: Modern (Sonic 2 style).** It is what 0.1, the web build and the native packages already shipped (no surprise change for
  anyone who played them), it is the 2011 remaster's own default for a new save (`SaveRAM[35] = 0` in the options menu scripts), and it suits the
  touch pad (tap jump to rev, no precise hold timing); Classic is one switch away for purists. Both styles are the game's own code
  (`Player_Action_Spindash_S2` / `_CD`); Classic also turns on the original's air speed cap (`PlayerObject.txt`). The test trace shows the
  difference (`tests/check_modes.sh`, same input: ground speed right after the release differs).
- **Peel-out** (#31): the same switch also picks the 2011 game's two Super Peel Out functions (`Player_Action_Peelout_S2` / `_CD`,
  bound in `Player_Setup_Startup` and re-bound live by `TimeFlash.Controls`), exactly as in the 2011 remaster. In the 2011 scripts the two
  differ **only in the camera**: the CD one looks ahead while charging (`CAMERASTYLE_EXTENDED_OFFSET_L/R`) and releases into the extended
  camera, the S2 one keeps the camera and releases with `CAMERASTYLE_HLOCKED` + `ScrollDelay = 15`. Charge (+0x6000 a frame up to 12 px/frame,
  32 frames; 6 px/frame under water), the minimum to go (`0x5F5C2`, about 16 frames; less = Sonic stops), the release speed (= the charge,
  so 6 to 12 px/frame) and the cancel (leaving the ground) are identical. There is no separate peel-out option in the 2011 game.
- **Soundtrack default: JP/EU**, the original score. The setting is applied like `OriginalControls`: at start into the global and save RAM byte 38
  (which `Title/Sega.txt` copies back), and on every stage load, so the title cards (`TitleCards/R*_TitleCard.txt`) pick the JP/ or US/ track of
  each period, also on a time travel (the swap runs the title card's startup; the music sync of #7 then crossfades into it). `save` leaves it to
  the save file / in-game menu. **Live switch** (`TF_SetSoundtrack`, Android settings, web, harness `tfset soundtrack`): the loaded track names
  are swapped JP <-> US, the loop point of the other version is read from the same title card scripts (`Audio.cpp` `TF_OstScan`, parsed once
  from the mod's text scripts), and a playing stage track restarts in the other version with the usual crossfade (a different arrangement, so
  from the start; jingles keep playing and end into the new track). The Past tracks are the same in both. After a live switch the first swaps
  read the new oggs from the data file instead of the per-act memory cache (a few ms).
- **Transition style default: tiles** (#43, "tiles is the best one"): engine default, all three ini files, the Android app and the web
  page. As with the speed, a remembered `sweep` (the old default, stored by the 0.2 front screen and by the web page without a choice)
  moves to tiles once (Android `styleDefault43`, web `tfStyleDef43`); a style picked after that is kept.
- **Transition speed default: slow** (#31, 1.33 s, "the half speed transition looks much nicer"): engine default, all three ini files,
  the Android app (a stored `normal` from 0.2, which the old settings page wrote as soon as it was opened, moves to slow once) and the web page.
- **Transition speed** only stretches the picture: every style is driven by `frame / frames` (tiles / sweep flip thresholds and flashes, rip and
  radial edges, blinds, dither), wind's flight time is a fixed share of the duration and its dust streaks scale with it. The level switch is
  still instant, so the gameplay trace is identical at every speed (checked for all 7 styles at slow and slower).

- Known gaps: the mode switch takes effect immediately, but per-period snapshots are only built at the next act start when TimeFlash was fully off
  before (switching away from `debug` without keys: the first warps reload, about 55 ms); the HUD sign is drawn for Sonic's standard HUD (the mobile
  HUD has the same code, not tested); Tails / 2P not special-cased; no in-game options menu entry yet (F5 / settings.ini / web only); Mission/Origins
  post variants are untouched.

### Camera style (issue #42): classic | mania
`[TimeFlash] CameraStyle=classic|mania` (shipped default **classic** in all three ini files; env `RSDK_TF_CAMERA`; Android Settings > Game >
Camera; web "Camera" dropdown, `?camera=mania`, remembered as `tfCamera`; live: `Module.tfReq` 230 / 231, `nativeSetCameraStyle`, harness
`tfset camera 0|1`, on-screen notice "CAMERA: MANIA"). Code: `engine/RSDKv3/TFCamera.cpp`, hooked into the vertical half of the three
follow cameras in `Scene.cpp` (`SetPlayerScreenPosition`, `...CDStyle`, `...HLocked`); `classic` runs the old code untouched.

What Sonic Mania does (`SonicMania/Objects/Global/Camera.c`, `Player.c` of the Mania decompilation), next to Sonic CD (`Scene.cpp`):

| | Sonic CD (classic) | Sonic Mania (mania) |
|---|---|---|
| Focus row (Sonic's centre on the ground) | `SCREEN_SCROLL_UP` = centre - 16 = row 104 (100-102 after a landing: `yScrollMove` settles at 2 or 4) | `centerY` = centre - 16 = row 104 |
| In the air | `TrackScroll` window of +-32 px | `offset.y` = 32 px (`Player_Gravity_True`, `Player_Action_Jump`): the same window |
| After landing | `yScrollMove` = where he is, then 6 px a frame back to the focus: re-centred in about 6 frames | the window shrinks by 1/8 a frame (`offset -= offset >> 3`): the camera only moves when he is outside it, so it eases back over about 20-25 frames; on flat ground he lands at row 136 and drifts up |
| On the ground | locked (window 0) | locked once the window has shut |
| Max vertical speed | 16 px a frame (moves 16 when he is 17+ px out) | 24 px a frame (`Camera->centerBounds.y`) |
| Look up / down | 60-frame delay, 2 px a frame, up 112 px, down 96 px | 60-frame delay, 2 px a frame, 96 px both ways (added to the picture, not the follow target) |
| At a boundary | the camera position itself is clamped | only the picture is clamped (no lag when he comes back) |
| Ground speed | no effect | no effect (there are no speed-dependent caps in Mania's camera; those are Sonic 1-3 rules) |
| Horizontal | `CAMERASTYLE_FOLLOW`: +-8 px window, 16 px a frame | `offset.x` = 8 px, 16 px a frame: **the same rule** (checked case by case), so X is not changed. The Sega CD spindash setting's look-ahead camera (`CAMERASTYLE_EXTENDED`) stays as it is |

So `mania` ports the vertical rules one for one: own camera position (16.16), the 32 px air window (CD's `TrackScroll` is exactly "in the air",
and what the 3D ramp / launcher scripts set for this), the 1/8 window shrink on the ground, the 24 px cap, the focus row, look up capped at 96 px,
boundaries clamping only the picture, CD's rolling offset (`Screen.AdjustCameraY`, Mania's `adjustY`). Kept from CD: the boundary movement
(`newYBoundary*`, the level and boss scripts rely on it), the locked camera (`Screen.CameraEnabled = false`: cutscenes, the Time Warp, bosses
that take the camera), and the X axis. Only zone stages use it (`STAGELIST_REGULAR`); title, menus, special stages and the presentation stages
keep the classic camera (their traces are identical in both styles). Not in Mania: a safety net keeps Sonic's centre 32 px inside the picture when he
moves faster than 24 px a frame for a while (teleport, the spawn fix moving him on arrival, fast tubes); it does not act in normal play.
- **Sonic lower on the screen**: Mania's focus row is the same as CD's (centre - 16), so in a straight port he is not lower while standing. What
  makes Mania feel lower is the slack: after every jump or drop he lands at the bottom of the window (row 136, 16 px below the centre) and the
  camera takes its time. For a permanently lower Sonic there is an ini-only knob, `CameraOffsetY=0` (mania only, -64..64 px, env
  `RSDK_TF_CAMERA_OFFSETY`): 16 puts his centre on the screen centre, 32 a bit below.
- **Time travel**: the Mania camera state (position, window, the unclamped part) is engine-private and survives the swap's stage load (a
  normal load, death or next act starts it afresh), so the picture continues across a swap, also mid-air. When `TF_FixSpawn` moves him,
  the camera follows at 24 px a frame (the safety net takes over if he would leave the inner 32 px of the picture). Unlike Mania, a swap
  switches the boundaries at once (R11A is twice as tall as R11B-D), so the picture moves at most 24 px a frame unless the camera itself
  moved more; a boundary that shrinks still applies at once, as in classic.
- **Live switch**: the camera starts from the current picture (no jump); back to classic, CD's own landing ease takes it from there.
- **Default: classic.** It is the game's own camera and what every build so far shipped, the user asked for Mania as an option, and the
  difference is a matter of taste (Mania lets Sonic wander 32 px up and down; on a small phone screen that is more of the picture used by
  slack). One switch on the settings page.
- Test: `tests/check_camera.sh` (inputs `tests/cam_*.input`, golden `tests/check_camera.golden` = trace + screenshot md5s of 11 scenarios from
  the main build before #42: classic and no setting must match byte for byte; `BASE=<dir with a main build>` also compares live). Mania checks:
  Sonic on screen and the camera at most 24 px a frame in jump / run / fall / look / travel / spawn push / tube (R32A) / water (R41A) / boss (R13C),
  the jump window rows 77..141, the landing ease vs classic, look up 96 vs 112, the fall held at row 136, the camera carried across 4 swaps,
  special stage and title identical to classic, the same arena picture as classic at the R13C boss, the live switch without a jump.
  Media: `tests/issue42_media.sh` (side by side classic | mania).

### Zoom out (issue #52): Default | Zoom 1 | Zoom 2
See more of the level while playing. The game renders a larger part of the world into a taller game screen and the picture is
scaled into the same window / canvas / Android surface, so everything gets smaller and more of the act fits.

| Level | Game screen (web/desktop 530 wide, Android portrait 320, landscape 424) | Factor |
|---|---|---|
| `0` Default | 530x240 (320x240, 424x240) | the game's own view |
| `1` Zoom 1 | 662x300 (400x300, 530x300) | 1.25x in both directions (1.56x the area) |
| `2` Zoom 2 | 794x360 (480x360, 636x360) | 1.5x in both directions (2.25x the area) |

- **Why 1.25x / 1.5x**: the height is a whole number of lines (300 / 360) and the width grows by the same factor, so the aspect ratio
  and square pixels are kept; 360 lines is exactly 2x on a 720p screen and 3x on 1080p. 1.5x is about the most before Sonic (a 40 px sprite)
  and the HUD get small on a phone screen, and more zoom would show more of what lies beyond boss arenas and other camera-locked spots
  (the acts were laid out for 320-424 x 224-240).
- **Setting**: `[TimeFlash] Zoom=0|1|2` (shipped default `0` in all three ini files; env `RSDK_TF_ZOOM`). **Live** in a running zone:
  keyboard **V** (desktop and web; `KeyZoom=25`, an SDL scancode, `-1` = none) cycles Default -> Zoom 1 -> Zoom 2 -> Default, **Shift+V**
  goes back; web toolbar **Zoom** button (shows the level) and Settings > Display > Zoom (`?zoom=0|1|2`, remembered as `tfZoom`,
  `Module.tfReq` 240-242, the page follows the V key through `Module.tfZoom`); Android: the **magnifier button** next to the map button
  (`controls_layout.json` `zoom`, two dots show the level) and Settings > Screen > Zoom (`nativeSetZoom`); harness `tfset zoom N` /
  `tfset zoomcycle 1|-1`. A short notice says "ZOOM 1" etc.
- **Only zone stages** (ENGINE_MAINGAME, `STAGELIST_REGULAR`, the TimeFlash front end not shown). Special stages, the title, the menus and
  the front end, the dev menu, videos, the intro and the continue screen run at the default size; the level map always draws at 240 lines.
- **When it applies**: **at once** in a running zone, between two engine steps; the camera keeps the centre of the picture (Sonic does
  not move on the screen; the next camera update applies the level boundaries). It **waits** while the game is paused (the paused stage
  does not redraw its tile layers), during a time travel transition and while the level map is open, and applies on the first normal
  frame after. A stage load (next act, death, a time travel's load) picks the size before anything of the new stage runs.
- **Engine** (`engine/RSDKv3/TFZoom.cpp`): `SCREEN_YSIZE` is now a variable (240 by default; `SCREEN_YSIZE_MAX` 480 for the per-scanline
  tables), `TF_ScreenSetSize` makes the frame buffers and the SDL screen textures (or the GL retro buffers of the dev build) again at the
  new size without touching the window, and everything that already followed the screen size follows the height too: camera
  (`SCREEN_SCROLL_*`), object activation (`OBJECT_BORDER_X2` / `Y2`), tile layers, parallax, water, sprite clipping, the transition
  buffers (wind keeps up to 2048 flying tiles when zoomed), the scripts' `Screen.XSize / YSize / CenterX / CenterY`. Fixes for 240-line
  assumptions: palette line banks written "to the bottom" as 240 or 256 lines reach the zoomed bottom; the background deformation
  tables (periodic, 256 lines; the scripts fill 576 entries) are extended before each zoomed draw.
- **Overlays laid out for 240 lines** (only while zoomed, so the default level is untouched): title cards, act results, the pause menu and
  game over / time over are centred vertically (`TitleCard`, `ActFinish`, `PauseMenu`, `DeathEvent`; a rectangle covering the 240-line
  height is stretched to the full height); the HUD stays in the top left and its lower half (lives, the time travel sign, coins) is
  anchored to the bottom. The pause menu script tiles its edge and its white cover over the whole height (`Global/PauseMenu.txt`, the same
  pixels at the default size). The HUD keeps its pixel size, so it is smaller on the screen (1/1.25, 1/1.5).
- **Determinism**: at `Zoom=0` nothing changes: `tests/check_zoom.sh` with `BASE=<main build>` compares R11A and R31A (title card, HUD,
  pause, a tiles transition to the Past) with main byte for byte, and the whole regression suite passes. Zoomed, the game runs the same
  code, but a bigger screen means what a wider `ScreenWidth` means: more objects inside the activation range (badniks 128 px beyond the
  new edge already move), a different camera clamp near level edges, and the title card / results slide a little longer (their text
  travels from the screen edge), so traces differ from the default level.
- **Test**: `tests/check_zoom.sh` (R11A and R31A at each level: no crash, screen size, HUD SCORE top left and lives bottom left by pixel
  match, edge objects active (the two R11A Mosqui badniks beyond the default range move at Zoom 1 / 2, none at Default), pause menu,
  Free mode travel to the Past with the tiles transition; live switches 0 -> 1 -> 2 -> 0 -> 2 keep Sonic at the picture centre; a change
  while paused waits; act end at Zoom 2 (results, R12A zoomed); special stage at Zoom 2 stays 240 lines; Zoom 0 vs main). Web:
  `tools/zoom-web-test.js` (headless Chrome: `?zoom=1`, settings.ini at Play, V, the toolbar button, Shift+V, the canvas keeps its size,
  a travel at Zoom 2, console errors). Screenshots: `results/issue52/` (outside the repo).
- Known gaps: Zoom 1 is not an integer scale of common screens (300 lines into 720 / 1080: nearest-neighbour rows of uneven height
  unless ScalingMode is sharp / smooth); the title card's red bar (200 px) does not reach the top / bottom at Zoom 2; boss arenas and other
  camera-locked spots show what lies beyond their walls; the touch pad of the original mobile HUD (`HUD_DrawMobile`, `TouchControls`) is not
  re-anchored (the TimeFlash Android app draws its own controls).

### Fast-forward while held (issue #33) and skipping the act end (issue #32)
| Setting | Values (shipped default first) | Where | Live |
|---|---|---|---|
| `[TimeFlash] FastForwardSpeed` | `4`, `2`, `3`, `6` (engine frames per shown frame, 2-8 accepted) | ini, Android Settings > Game > Fast-forward, web "Fast-forward" next to Play (`?ff=`, remembered as `tfFFSpeed`); env `RSDK_TF_FFSPEED` | yes (`nativeSetFastForwardSpeed`, `Module.tfFFSpeed`, harness `tfset ffspeed N`) |
| `[TimeFlash] KeyFastForward` / `PadFastForward` | `43` (Tab) / `-2` (right trigger RT / R2; `-3` left trigger, `-1` none, or an SDL controller button) | ini | |
| `[TimeFlash] SkipActEnd` | `true`, `false` | ini, Android Settings > Game > Skip act end, web "Skip act end" checkbox (`?skipend=0`, `tfSkipEnd`); env `RSDK_TF_SKIPACTEND` | yes (`nativeSetSkipActEnd`, `Module.tfSkip`, harness `tfset skipactend 0/1`) |

**Fast-forward** (#33), modelled on the sister app sonicmania-mobile (`>>` button in the touch panel, "while held", speed setting; Mania's engine
runs `gameSpeed` updates per frame). Hold: the Android **>>** button (top right of the touch panel, opposite the gear and the map button;
`controls_layout.json` `ff`; it stays when a gamepad hides the other controls), the gamepad **right trigger** (RT / R2, free in every mode), the
keyboard **Tab** (free in the engine; the web page keeps the browser from moving the focus), or the web page's **Hold: fast-forward** button.
Only in a running game (not the dev menu, a video, the engine's focus pause or the level map). A small `>>` marker is drawn in the top right.
- **Engine** (`RetroEngine::Run`, `TFFast.cpp`): per shown frame, `FastForwardSpeed` whole engine steps run, each with its own event poll,
  `ProcessInput`, stage update and draw, and only the last picture is flipped to the screen. Every extra step is also a harness frame (trace
  line, scripted input, screenshot), so nothing in the game knows about the speed: **the game state is identical to normal speed with the same
  input per engine frame** (`tests/check_skip_ff.sh`: trace and screenshots byte for byte at 2x, 3x, 4x, 6x, through a time travel with the
  tiles transition, through an act end). The draw is not skipped on purpose: RSDKv3 object draw scripts animate, so skipping it would change
  the game. The dev menu's Backspace fast-forward (`[Dev] FastForwardSpeed`, now only written back when the file has it) uses the same path.
- **Audio**: as in Sonic Mania, the music keeps playing at its normal tempo (the stream is clocked by the audio device, not by frames) and the
  sound effects fire as often as the sped-up game asks for them. Jingles and the music sync of a time travel (#7) are unaffected. The
  audio watchdog (#29) stays quiet: 1200 fast-forwarded engine frames with music and jumps at 60 fps pacing, no lock leak or stall, and
  the mixed audio runs for the whole wall-clock time.
- **Transitions** play at the sped-up rate (they advance per engine frame, so a 1.33 s transition takes 0.33 s at 4x) and look the same frame for frame.
- Performance: each step costs a full software render; on a slow phone 6x may not reach 6x (the engine just falls behind, no catching up).

**Skip the act end** (#32), like Mania's skippable results. With `SkipActEnd` on, **jump (A / B / C) or Start** skips:
- the **sign post** spin and run-out (`Global/SignPost.txt`; ignored for the first ~24 frames of the spin, which is where the jump that
  carried you past the post lands, and Start only counts once the player has no control, so it never also opens the pause menu),
- the **boss capsule** of act 3 (`FlowerPod/R*_FlowerPod.txt`: explosions, seeds, run-out; ignored for 16 frames after the hit),
- the **results** (`Global/ActFinish.txt`: slide-in, the jingle wait of 299 / 429 frames, the tally, the 160 frame final wait),
- the **special stage results** (`Special/StageFinish.txt`: from the moment the text comes in; the white-out of the special stage itself is not skipped).

A skip adds the time and ring bonus at once (exactly the tally's total; the tally adds 100 a frame, so the sum is the same), plays the total
sound, puts the text in place and fades out 4x faster (24 frames, 32 for a special ring) into whatever the vanilla fade out does: Good Future
count, next act / zone, special stage, save slot. 1-ups from the score come from StageSetup, which checks one 50000 step per frame as during a
tally (three steps = three frames of the fade); the special stage results add them in a loop (same count as its tally). Time stones are set
before the results (`STAGEFINISH_INIT`), so they are not touched. The skip state is the global `TimeFlash.Skipping` (reset on every normal
load), the setting `TimeFlash.SkipEnd` (pushed by the engine on every load and live); the shared check is `TimeFlash_SkipCheck` in
`Global/StageSetup.txt`. Not in the trial build (its callbacks hang off the vanilla fade timers).
- **Default: on.** It was asked for, it changes nothing until you press a button, and a press there in vanilla does nothing useful (the player
  has no control; vanilla only lets the results be paused). Without a press the run is byte for byte vanilla (identical trace).
- Not skipped: the Stardust Speedway 3 Amy / Metal Sonic cutscene (scripted; its results are), the game's ending after Metallic Madness 3, the
  Time Warp cutscene of `debug` mode.
- Measured (`tests/check_skip_ff.sh`, R11A): the act end takes 1256 frames (21 s) from the post to R12A; a press in the spin loads R12A
  1190-1200 frames (20 s) sooner, during the jingle 932, during the tally 332. Score and lives are the same in every case, also with 999
  rings and three 1-ups (159900, 6 lives), in act 3 at the capsule (R13C -> R31A) and on the special stage results (SS1).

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
Limits: snapshots are of the freshly loaded state. Runtime edits of the foreground layout and of the chunk definitions are kept per period by object
continuity (see "Object continuity" below, issues #9 and #40); edits of the tileset pixels and palettes (animations, redone by their scripts every frame)
are reset to the pristine period exactly as the reload path did. HW renderer: `UpdateHardwareTextures` still
runs on every swap (not measured on the droplet, which has no GPU). Music continuity: see "Music continuity across swaps" (issue #7).

### Music continuity across swaps (issue #7)
`[TimeFlash] MusicSync=crossfade|seek|restart` (default `crossfade`) and `MusicFadeMs=300` (env `RSDK_MUSIC_SYNC`, `RSDK_MUSIC_FADE_MS`); shipped in all three ini files.
- `restart`: vanilla (the new period's track starts from 0). `seek`: the new period's track starts at the position the old one had reached, hard cut.
  `crossfade`: the same, and the old stream keeps playing underneath while the new one fades in (equal power, `MusicFadeMs`, starting on the swap
  frame, so it overlaps the start of a visual transition). Crossfade is the default because the four themes are not beat-aligned (below): a hard cut between
  unrelated waveforms clicks, a 300 ms blend does not.
- Where it hooks in: stage scripts call `SetMusicTrack(file, 0, loopPoint)` during `ProcessStartupObjects` and `TimeFlash_Arrive` calls `PlayMusic`. During a
  swap load the engine only records that request (`PlayMusic` in `Audio.cpp`); `TF_MusicSwapCommit` runs it after the swap (and the spawn check) succeeded, so a
  refused swap never touches the music. Snapshots already hold the ogg bytes of every period (`TF_MusicCached`), so there is no file read.
- Position mapping: **same time offset**. Position = the old stream's decoder position minus the audio still queued in its SDL stream (what has really been
  mixed), in seconds; the new track is opened and `ov_pcm_seek`ed to the same offset; if that is beyond the new track's length it wraps into the new track's
  own loop region (`loopPoint + (pos - loopPoint) mod (length - loopPoint)`), and it loops with its own loop point afterwards. Proportional mapping was rejected:
  the lengths differ (R11 JP: A 113.1 s, B 92.3 s, C 85.5 s, D 88.9 s; US: 112.7/92.3/81.5/95.6 s, loop points differ too), so it would skew the clock by up to 25 %,
  and the same offset keeps the elapsed time of the song.
- Tempo check (`tests/music_tempo.py`, onset-envelope autocorrelation, JP set): the periods are not bar-aligned (Present ~139 bpm, Past ~118, Good Future ~187/2,
  Bad Future ~139 estimated; onset correlation with the Present at the same offset ~0), so the position is time-continuous, not beat-continuous. Only the US Present
  and Bad Future tracks come within a few 10 ms of each other. A beat-snapping step would need per-track tempo/phase tables (not done).
- Jingles (invincibility, speed shoes, boss, game over, zone clear = every track except 0) are never replaced by a swap: the arrival script's `PlayMusic` is ignored
  while one plays, so `Music.CurrentTrack` stays and the player script's own end-of-power-up `PlayMusic(0)` loads the stage track of the new period. That load starts at
  the position the stage track would have reached by then (position when the jingle started + wall time in the jingle), only after a swap happened during the jingle;
  otherwise vanilla behaviour (from 0).
- Threading: the main thread does the open/seek/crossfade set-up inside `LockAudioDevice()`; the audio callback only mixes (the old stream decodes in the callback
  like the main one) and advances the fade counter; the main thread frees the faded-out stream (`TF_MusicService`, once per frame). No threads are created, the web build runs the same code.
  Note: `LockAudioDevice()` used `SDL_LockAudio()`, which does nothing for a device opened with `SDL_OpenAudioDevice()` (a stage load could race the callback, and the swap's
  `MUSIC_LOADING` state produced up to 46 ms of silence); it now locks the real device.
- Audio lock leak (issue #29): with the real lock, an old upstream early return in `SetSfxAttributes` (the ring sound, when all four sound channels hold other
  sounds) left the device locked. The lock is a recursive mutex, so the game ran on while the audio callback blocked for good (no music, no sound effects) and the
  engine hung at exit. `SetSfxAttributes` and `TF_MusicSwapCommit` now use the scoped `AudioLock`. Safety net, log only: `TF_AudioWatch()` (once per frame) counts the
  lock depth and the callbacks and prints `TF: audio lock leak: depth N ...` (a lock still held at the start of a frame) and `TF: audio stall: no audio callback for N ms
  (lock depth N, callback not called|stuck inside the mixer, ...)` when the device should be playing but the callback has not run for 1 s of running frames (a long frame
  gap, e.g. the app in the background, restarts the measurement), then `TF: audio resumed after N ms`. On Android: `adb logcat -s TimeFlashEngine | grep "TF: audio"`.
  `RSDK_SFX_LOG=1` also logs `TF: sfx attr frame=N id=.. channel=c (channels: ...)` (channel -1 = no free channel). Harness lines `<frame> sfx <id> [loop]` (PlaySfx)
  and `<frame> audiolock` / `<frame> audiounlock` (test aids). `tests/check_audio_stall.sh`: a static check (no `return` while a `LockAudioDevice()` is held), the
  four-busy-channels ring pickup (`tests/audio_lock_leak.input`), the watchdog itself, and random Free-mode soaks (`tests/audio_soak.py`: rapid X/Y/B with refusals,
  pause, live soundtrack switch, jingle) that must produce as many seconds of mixed audio as they play.
- Cost: `ov_open` + `ov_pcm_seek` on the in-memory ogg is about 0.6-1.0 ms (seek) and 0.8-1.2 ms for the whole music swap on the 2 vCPU droplet; it is logged on every swap:
  `TF: music swap: old=... pos=... ms -> new=... pos=... ms ... seek=0.7 ms load=... audio_frame=...`.
- Audio verification, no sound card needed: `RSDK_AUDIO_DUMP=out.wav` writes the final mixed output (SDL dummy driver, run with `PACE=60`), `RSDK_SFX_MUTE=1` leaves only
  music, `RSDK_MUSIC_EXPORT=dir` writes the oggs the act uses (analysis only, never commit them), `RSDK_SOUNDTRACK=jp|us` picks the soundtrack
  (`Options.Soundtrack`: 0 JP/EU, 1 US, normally the options menu), harness line `<frame> music <track>` calls `PlayMusic`. `tests/music_verify.py` decodes the same oggs
  with ffmpeg and compares: output == expected mix (error 0.01 %), start sample exact (lag 0), jingle untouched, plus waveform PNGs. `tests/check_music_sync.sh` runs it
  for a debug swap (JP and US), seek, a longer fade, restart, a transition swap, a gameplay warp, the act 3 C/D swap and swaps during the invincibility jingle.
  Its timing limit (whole music swap < 5 ms) is noisy on the shared 2 vCPU droplet: one swap at 5-16 ms now and then fails it on main as well (#29); the audio checks are the real result.
Known gaps: swaps closer together than the fade length cut the older fade-out abruptly; the position is time-exact but not beat-aligned; Tails/2P is
not special-cased; SDL1 builds do seek but not crossfade; browser audio output was not listened to (headless).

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
- **Grounded stays grounded** (#41): when he was on the ground, the first search is straight up / down (up first, 48 px) for a free spot with a
  floor right under the feet; only then the general search. Before, a run whose spot in the new period overlapped a jump-through ledge was moved
  below it into the air, and in the air the Classic controls cap the speed at the top speed, so a red spring run (16 px/frame) arriving in the
  air dropped to 6 px/frame. Where the new period really has no floor he still arrives in the air; then `TimeFlash.AirKeep` (set by
  `TimeFlash_Arrive` when he is faster than the top speed, `Players/PlayerObject.txt`) switches the Classic air cap off until he has been back
  on the ground for 3 frames, so the speed he brought is not cut. Air drag (vanilla, both control styles, only while rising slowly) still
  applies. The control lock (16 frames after a horizontal spring, 30 on steep slopes) is carried too.
- **Standing on a platform** (#37): when he stood on an object (grounded, no tile under the feet) and a platform of the new period was linked to
  it (see "Period links"), the spot needs no floor tile (the platform is under him).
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
not replayed (boundaries are the target period's start values, clamped to contain the player); a player inside a corkscrew is treated like any
other position; Tails / 2P follower not handled; with `RSDK_SWAP_RELOAD=1` behaviour is the same (the check runs on the live layout).

### Gameplay mode: time posts warp in place (issue #5)
Now the `classic` play mode (see "Play modes" above); the rest of the modes reuse this machinery. The old key `[TimeFlash] Mode=debug|gameplay|both`
(env `RSDK_TF_MODE`) still works when there is no `GameMode`; a settings.ini with neither behaves as `debug`.
- `debug`: F1-F4 keys only, a time post still starts the vanilla Time Warp cutscene and reload.
- `gameplay`: the vanilla rules stay (hit a Past or Future post, then keep running at speed while `Warp.Timer` counts up, the sparkle
  charge-up and the HUD sign flicker are untouched), but when the timer reaches `RunFrames` the player script calls `TimeFlash_Warp`
  (`Global/StageSetup.txt`) instead of spawning the Time Warp object: no cutscene, no white flash, no reload frame, no title card,
  Sonic keeps his position and momentum and the visual transition (#14, configured style) plays over the new period. F1-F4 are off.
- `both`: gameplay warps and the debug keys.
- Target period: the same ListPos maths as `Global/TimeWarp.txt`. Present -> Past if the last post was a Past post, else Good Future if
  `Transporter_Destroyed` (the vanilla flag, set once the past generator is destroyed) else Bad Future. Past, Good Future and Bad Future
  always go back to the Present. Warp.Timer and Warp.Destination are reset on arrival like after a vanilla warp.
- `RunFrames=204` (vanilla): `Warp.Timer` value that fires the warp. The "stopped too late, post lost" window of the vanilla scripts
  (timer 99..203, flight 99..219) is scaled with it (`TimeFlash.MinFrames/RunFrames/LateFrames`).
- `DashOnly=false`: when true only a peel-out or spindash run (`TimeFlash.Dash`, set when the dash is released, cleared when he slows
  below the minimum speed) starts the charge; plain running through a post does not. The Drop Dash (Origins only) is not a trigger.
  The idea comes from **Sonic CD Restored** (TheStoneBanana), where the warp only starts from a dash.
- `WarpTransition=true`: play the transition on gameplay warps (style/length/live from the #14 settings); false = instant.
- Engine to script: `TF_PushGlobals` writes `TimeFlash.Mode/RunFrames/MinFrames/LateFrames/DashOnly/WarpTrans` into the script
  globals (declared in `mod/TimeFlash/Data/Game/Game.xml`) at the start of every stage load; scripts ask for the visual transition with
  `TimeFlash.Transition`. Env overrides: `RSDK_TF_MODE`, `RSDK_TF_RUNFRAMES`, `RSDK_TF_DASHONLY`, `RSDK_TF_WARPTRANS`.
- Carry-over: the warp uses the normal swap path, so position, speed, state, animation, rings, stage time, shield, invincibility and
  speed shoes carry (score and lives live outside the stage). The 8000-frame arrival invincibility of the vanilla warp is not given.
- Refusals (death, hurt, tube, boss, ... or no safe landing spot in the target period): the post stays armed. A script refusal restarts
  the charge (`Warp.Timer = 1`), an engine rollback restores `Warp.Destination` and the charge starts again by itself when he runs
  fast enough. Either way the "tired" sound plays and he tries again after another `RunFrames` of running.
- The music restarts at the warp for now (#7).
- Test aids in the harness (input file lines): `<frame> teleport <x> <y> [speed]` (also snaps the camera), `<frame> global <name> <value>`,
  `<frame> pvalue <n> <value>` (Player.ValueN), `<frame> music <track>` (PlayMusic), `<frame> sfx <id> [loop]` (PlaySfx); `RSDK_OBJ_LIST=<text>` lists matching objects at load, `RSDK_WATCH_ENT=<n>` prints an entity per frame.
  The trace has the extra columns `wtimer wdest ssh inv top`, and `rings` is now `Player.Value0` of the player entity.
- Tests: `tests/check_gameplay_warp.sh` (inputs `tests/gw_*.input`): flat-ground warp with identical X velocity and Y, the first Past post of R11A
  (natural run at RunFrames=100, vanilla 204), Future post to Bad / Good Future, carry-over, refused swap, Mode keys, Mode=debug cutscene, DashOnly.
  The 204-frame test uses a `teleport` along the route to keep the speed up (R11A is full of walls and loops).
  `tests/gw_sheet.sh` makes the contact sheet and GIF in `shots/issue5/`.
- Known gaps: a warp fired in a loop/corkscrew or against a wall lands like any hotkey swap does (#6 limits, e.g. the 204-frame test
  arrives inside terrain and bounces); Tails flying / drop dash charge rules are the vanilla ones; the TubeSwitch object still starts the charge
  without the DashOnly gate; in gameplay mode the dev-menu hotkeys F1-F4 keep their vanilla meaning.

### Visual transition swap (issues #14, #19, #43, #44, #45)
There is one **current transition**. **F1-F4** (web: **1-4**) time travel to Present / Past / Good Future / Bad Future with it, and the old period
stays visible for `TransitionFrames` frames (default 40) while the new one takes over. **F6** (web **9**, or the button under the web canvas)
cycles to the next one, **Shift+F6** / **Shift+9** to the previous. Cycle order: `instant` (the old hard cut), `tiles`, `anchored`, `sweep`, `wind`, `rip`,
`warpstrip`, `radial`, `dither`, `blinds`, then **Random** (the pool, below). The choice is printed, put in the window title and shown as a toast on the web page (the button label follows it and
the web page remembers it in localStorage). Gameplay-mode time-post warps use the current transition too (`instant` = hard cut).
**F7** (web **0**) toggles live / frozen (old period keeps rendering, or a frozen frame of it). Settings: `[TimeFlash] TransitionStyle=instant|tiles|anchored|sweep|wind|rip|warpstrip|radial|dither|blinds`, a comma list of them, or `random`
(starting value, default **`tiles`** (#43; `sweep` from #20 to 0.2), shipped in all three ini files, the web page and the Android app), `TransitionFrames=40`, `TransitionLive=true`, `TransitionRipDir=motion|reverse|ltr|rtl`; env overrides `RSDK_TRANS_STYLE`, `RSDK_TRANS_FRAMES`, `RSDK_TRANS_LIVE`, `RSDK_TRANS_RIPDIR`.
(The older Shift+F1-F4 / web 5-8 "swap with a transition" keys are gone: F1-F4 / 1-4 always use the current transition.)
- **Random pool** (#44): `TransitionStyle=tiles,anchored,wind` (two or more names, separated by commas) = every time travel picks one of them at
  random, never the same one twice in a row; `TransitionStyle=random` = from every style except `instant`; one name = that style (old values keep
  working; unknown names make the whole value invalid, so the default stays). The pick uses its own xorshift RNG, never `rand()`, so gameplay and the
  harness traces are untouched; it is seeded from `RSDK_SEED` under the test harness (`RSDK_TRANS_SEED` varies only the picks) and from the clock
  otherwise. Each pick is logged (`TF: random transition: wind (pool tiles,anchored,wind)`). The cycle (F6 / 9) goes through the single styles and
  then "random" with the pool (the start value's pool, or every style when it started as a single one). The web page has a row of style checkboxes
  under the canvas (tick several = Random; the button shows `Random (N)` and cycles the singles, then the ticked pool; `Module.tfReq` = 20000 +
  style bits), the Android app a multi-select (below). Engine ids (also the bits): instant 0, tiles 1, sweep 2, wind 3, rip 4, radial 5, dither 6,
  blinds 7, anchored 8, warpstrip 9.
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
  - `anchored` (#43, redesigned in #46): the tile flip starts at the screen edge Sonic is moving towards (his X velocity, or his facing
    when he is almost still) and the flip front stays put in the world, so he leaves it behind: terrain scrolling in from the leading
    edge is already the new period, the old period stays on the trailing side and drifts off the screen as he runs. The boundary is
    always a ragged band (48 px, plus a slow wave down the rows) of 16x16 map tiles flipping one by one with the `tiles` flash, never a
    line. The length depends on how far he runs: running fast (R12A) the old area is gone in about 1 s; standing still the band first
    pushes about 30% into the screen (half the transition length) and then creeps on slowly, accelerating, so both periods share the
    screen for a few seconds (new in front of him, old behind) and the old side has slid out after about 4.5 s. Safety cap: 4 / 5 / 6 s
    at normal / slow / slower (`180 + 1.5 x` the transition length, in frames); in the last 0.5 s before it, every old tile still on
    screen flips out in a hashed order. The transition ends as soon as no old tile (and no flash) is left on screen.
    Turning round: the old area is only the world strip that was on screen at the swap (between a rear edge just behind the swap screen
    and the front). Terrain behind that edge was never shown as the old period, so it scrolls in as the new period, through a band
    of flipping tiles that creeps forward while it is on screen. The old period keeps rendering live for any camera position (dual
    render, vertical scrolling included). In frozen mode the old picture is the swap-time screen, so terrain that scrolls into the old
    area from above, below or behind has no old picture and shows the new period.
  - `dither`: 2x2-pixel Bayer dissolve with a soft front spreading from Sonic.
  - `radial`: a circle grows from Sonic with a bright, sparkling rim.
  - `blinds`: 16 px slats open from the middle, near Sonic first.
  - `rip` (#15): a torn-paper edge sweeps across the whole screen (screen space, ease-in-out, crossing within `TransitionFrames`) and the new
    period is behind it. The edge is jagged per row (deterministic noise, part of it re-rolled every 2 frames), with a white torn rim, a glow on
    the new side, a dark curl shadow behind it on the old side and a few sparks. Works in live and frozen mode; cost about 1.0 ms/frame.
  - `wind` (#17): the old period's 16x16 tiles are blown off by a gust sweeping across the screen in the same direction as `rip`. Tiles on the
    side the gust comes from let go first (per-tile timing jitter, a bit of row gustiness); a tile that lets go flies downwind, accelerating,
    fluttering up or down and tumbling, shrinking and thinning out (Bayer dither) until it is gone, and the new period shows through the
    hole. Pale streaks of dust ride the gust. In live mode the flying tile keeps reading the old period live from its original position;
    in frozen mode it is cut out of the frozen frame. All tiles have let go (and finished flying) before `TransitionFrames` is up.
    Detach times are fixed per world tile relative to the camera at the swap, so tiles never come back while the camera scrolls.
  - `sweep` (#18): the `tiles` flip (same 16x16 in-place flip and flash, tiles do not move) but ordered by a horizontal sweep in the rip direction
    instead of by distance from Sonic: a ragged column of flipping tiles (per-tile jitter, a gentle wave down the rows) crosses the screen. The order is
    anchored to the world from the camera at the swap, so scrolling never flips a tile back. Live and frozen; same cost as `tiles`.
  - `warpstrip` (#45): a vertical band of the **original Time Warp background** slides across the screen like `rip` (eased in and out), old
    period ahead of it, new period behind it. The band is the vanilla cutscene's field (`Scripts/Global/TimeWarp.txt`): 32x32 cells from
    `Global/Items3.gif` (14 frames), each starting on its own frame, one frame every 2 game frames, randomly flipped, the field scrolling down
    4 px per frame, drawn with the stage's live palette like the vanilla sprite (so it has the same colours as the cutscene in that zone). The
    field moves with the band. Both edges have a bright rim, a glow, a soft inner shadow, sparks and a slow shared wave. Width 40 / 56 / 72 px at
    normal / slow / slower speed; the crossing takes the transition's length. The sheet is **read at runtime from the player's Data.rsdk** at
    the first warpstrip transition (decoded into a private buffer, about 64 KB; nothing is extracted or shipped). If it is missing or does not
    look like the time-warp sheet, the transition falls back to `rip` with a log line (`RSDK_TRANS_WARPSHEET` points it elsewhere, for the test).
    The band is drawn just before the HUD, so it passes over sprites too (Sonic goes "through" the warp for a few frames); the HUD stays on top.
    **Sound** (#47, `[TimeFlash] WarpStripSound=true`, env `RSDK_WARPSTRIP_SOUND=0|1`): the transition plays the start of the vanilla
    time-warp sound effect (the global SFX the Time Warp object plays, `PlaySfx(SFX_G_TIMEWARP)`, already loaded from the player's
    Data.rsdk with the other global sounds): as long as the strip takes, 0.5-1 s, the last 60% fading to silence, at 85% of the SFX
    volume. It is mixed on its own voice (none of the game's four SFX channels, no music change: the stage track keeps playing and the
    swap's music sync works as usual), under the scoped audio lock (#29). No time-warp sound in the data = silent, logged once.
    Logs `TF: warpstrip sound: ...` and `TF: warpstrip sound finished after N ms, music playing`. `RSDK_SFX_MUTE=2` mutes the game's
    sound effects but keeps the slice (test aid). Test: `tests/issue47_sound.sh`.
  - **Direction of `rip`, `wind`, `sweep` and `warpstrip`** (`TransitionRipDir`, env `RSDK_TRANS_RIPDIR`): the way the tear/gust travels on screen.
    `motion` (default) = **against Sonic's travel** (his X velocity, or his facing when he is almost still): running left sweeps
    left to right, running right sweeps right to left, so the new period comes from in front of him. `reverse` = with his travel
    (running right sweeps left to right), `ltr` / `rtl` = fixed left-to-right / right-to-left. (Before #17 `motion` was the opposite.)
- Cost of the #43-#45 styles (same droplet, R11A, live): `anchored` 1.1-1.5 ms per frame (as `tiles`), `warpstrip` about 2.0 ms (max 2.7), frozen
  0.7 / 1.0 ms. The first warpstrip transition also decodes the sheet (begin 1.3-1.5 ms instead of about 0.9 ms, once per run).
- Cost on the 2 vCPU droplet: 1.0-2.3 ms extra per transition frame on average (tiles cheapest, blinds/dither most; single frames up to about 4 ms),
  frozen mode 0.6-1.2 ms. The swap itself is unchanged (2.2-2.4 ms; the ghost copy adds 0.15-0.65 ms). Normal frames are unchanged
  (median 5.37 ms vs 5.52-5.56 ms on main for the R11A swap test).
- SW renderer only (the web build uses it); under the HW renderer or in HQ 3D modes the swap is instant.
- Tests: `tests/r11a_trans.input`, `tests/r12a_trans.input`, `tests/trans_sheets.sh [styles] [live]` (contact sheet + GIF per style in `shots/issue14/`, via `tools/trans_sheet.py`).
  `tests/check_trans_determinism.sh` (every style twice: identical traces and screenshots, and the trace equals an instant swap's; #46: anchored
  running fast / standing still / turning round end when the old area is left behind (and before the cap), anchored and warpstrip in frozen mode, the warpstrip -> rip fallback, warpstrip directions, and the random pool over six
  travels (`tests/pool_swaps.input`): the same picks / trace / pictures twice, trace == instant swaps, no repeats, another seed = other picks).
  `tests/issue43_media.sh` makes the #43-#45 GIFs, MP4s and contact sheets (anchored still / running, warpstrip both ways, a pool sequence).
  `tests/issue46_media.sh` does the same for the #46 anchored redesign (running fast, standing still, still then running back, turning round,
  running left, frozen).
  `tests/check_modes.sh` also checks both new styles at every speed, a comma list in settings.ini, the Android / web pool path (`tfset tpool <bits>`)
  and the cycle order with Random (`tfset tcycle 1|-1`).
  `node tools/wasm-test.js <url> <outdir> trans` checks the web keys (1-4, 9 + toast and button, quick start dropdown).
  The harness accepts `LShift`/`RShift`/`LCtrl` in input files and sets the modifier on injected key events. `tools/play.sh` defaults `RSDK_TRANS_STYLE=instant` for debug-mode runs, so the F1-F4 swap tests keep their hard cut.

### Object continuity between periods (issue #9)
`[TimeFlash] ObjectContinuity=world|period|off` (default `world`, shipped in all three ini files; env `RSDK_OBJ_CONT`). Code: `engine/RSDKv3/TimeFlash.cpp`, "Object continuity".
- What vanilla does (`StageSetup_SaveStageState` / `LoadStageState`, `Global/StageSetup.txt`): one `SaveRAM` word per layout slot (`SaveRAM[7168 + slot - 32]`, slots 32-1055).
  Bit *period* is set when the slot is a Blank Object, a Broken Monitor or a used Past/Future post; bit *period + 4* when it is a Flower. On arrival only rings
  (blanked), monitors (Broken Monitor, blank state), posts and flowers (blanked) are acted on. A destroyed badnik becomes a Flower in its own slot
  (`Player_BadnikBreak`), so it stays gone, but its flower vanishes. Everything else restarts from the layout. A ring collected just before the swap is still a
  Ring Sparkle (it stays one while off-screen, PRIORITY_BOUNDS objects are frozen), so it is not recorded and comes back. The bits are per slot and per period:
  the same slot is a different object in every period (R11A and R11B share 3 of about 330 slots by type and position), so rings and monitors at the same place in
  another period are separate. StageSetup's startup also resets `Ring.ExtraLife` to 100 on every arrival.
  With instant swaps that gave farming: the same ring and monitor once per period, rings that come back, a second power-up from the same box, and a new ring life
  after every swap (with 100+ rings: swap, take a ring, 1-up, repeat).
- `period`: the period you leave keeps its whole object table (slots 32-1183, 1152 x 68 B), and swapping back restores it over the freshly started period, after the
  startup scripts and `TimeFlash_Arrive`. Everything is exactly as you left it: dead badniks and their flowers, rings (sparkling ones too), broken monitors,
  crumbled ledges, used posts, lamp posts, the generator, platforms and badniks mid-patrol. Time stands still in a period you are not in. Slots 0-31 (players,
  shield, title card, StageSetup, HUD) and player-bound or manager types (`TF_WorldProtected`: Player/Tails Object, shields, Stage Setup, HUD, title cards,
  Time Warp, Warp Star/Sonic, ActFinish, Death Event, Pause Menu, Lose Ring, Dust Puff, ...) always come from the fresh load. Moving platforms in R1 follow the
  global `Oscillation`, so a platform you stand on is in the same phase in both periods (no teleport).
- `world` (default): the same, and rings and monitors collected or broken in one period are gone at the same position (within 8 px) in the others. When you
  leave a period its pristine placement (taken just before its startup scripts) is compared with the live table: a placed Ring that is no longer a Ring, or a Monitor
  that is no longer a Monitor, goes on the act's list. On arrival, live Rings at a listed position are blanked and Monitors become Broken Monitor (blank state),
  exactly what `LoadStageState` does. Badniks are per period: their placement differs too much (in R11 only 7 of the Present's 23 badniks have one of the same
  type within 8 px in the Past) and the vanilla Good Future rules already link the periods (`Transporter_Destroyed`, `Good_Future`, flowers).
- `off`: the pristine period with the vanilla SaveRAM rules (the behaviour before #9).
- In all modes except `off`, `Ring.ExtraLife` is carried across a swap (`TF_SaveCarryState`).
- Life cycle: the state belongs to the act being played (the A-D periods of one zone act) and is dropped by any non-swap stage load: death, restart, the vanilla
  warp cutscene (`Mode=debug` posts), the next act. That matches vanilla, which clears the SaveRAM words when it loads a stage without a warp.
- World flags: `Transporter_Destroyed`, `Good_Future`, `MetalSonic_Destroyed`, `Warp.*` and `LampPost.*` are script globals and were already continuous. The generator
  object (tested) and the Metal Sonic projector (same mechanism, not tested) now stay as you left them in the Past. Lamp posts only exist in the Present (checked: R1-R5 acts 1 and 2), `LampPost.Check` is
  a Present slot, and a period's slots never move, so the death respawn after swaps is still the lamp post. Dying in another period reloads that period from its
  start (vanilla Standalone `DeathEvent`).
- Cost (2 vCPU droplet): saving the table plus the collected-item pass on leave is 0.01-0.08 ms, the restore plus the pass on arrival 0.07-0.15 ms. The swap stays
  2.2-3.3 ms. Memory: 82 KB per period plus 4-8 KB of layout, about 350 KB for a four-period act. Deterministic (plain memcpy and fixed-order loops), and the same on the reload path
  (`RSDK_SWAP_RELOAD=1` gives the identical trace).
- The foreground layout (layer 0, the only layer the scripts edit: loop chunk swappers `Tile Trigger L/V`, R6/R7 tile swappers, ...) is kept per period
  the same way, so the objects and the chunks they swapped stay consistent (rows 0..ysize-1, 4-8 KB per period in R11).
- **Chunk definitions** (#40): `Set16x16TileInfo` edits the 128x128 chunk definitions themselves. Collision Chaos glass bumpers (`R3/GlassBumper.txt`)
  blank their four 16x16 tiles that way when they break (the R8 boss curtain is the only other user). The snapshot put the pristine definitions back on
  every arrival, so a broken bumper (object gone, kept by object continuity) was drawn again but had nothing to bounce off. Leaving a period now stores
  its difference to its snapshot (32-bit words of `tiles128x128`, 36 words for a few broken bumpers; a memcmp of 320 KB when nothing changed) and
  arriving puts it back. About 0.05-0.15 ms per swap. Snapshot path only (`RSDK_SWAP_RELOAD=1` has no pristine copy to compare with).
- **Period links** (#37, #38, `TF_LinkSwapOut` / `TF_LinkSwapIn`): state that has to line up at the same place in the other period.
  - Loops: Sonic CD loops are not collision planes (`Player.CollisionPlane` is carried, it was never the problem). R1's `Tile Trigger L/V/H` swap a 2x2
    block of layout chunks between the startup set and the "next" set (startup + 4) when he passes, which opens the loop's exit. In the target period
    the block had its own (pre-loop) state, so after a travel just behind a loop he ran into it again. Each Tile Trigger of the new period now takes the
    state of the same trigger (same type within 8 px) of the period you left. Stardust Speedway does the same in its setup scripts with fixed chunk ids
    (16-19 / 20-23 loops, 24-27 / 28-31 waves, 2x2 aligned); those blocks take the old period's block of the same kind. R7 path swappers use a global
    (`PathSwap_Flag`), already continuous.
  - Platforms: platforms driven by the global `Oscillation` (R1/R3 horizontal and vertical ones) were already in phase. Swinging and rotating ones
    (R12 Swing Platform, R7 RPlatform, the R5 platforms with their own counters, rise / fall / small platforms) keep their own timers, which start at
    0 in a fresh period or stand still in one you are not in. Every platform (type name contains `platform`, plus moving blocks) of the new period
    whose placement matches one of the old period (same type name and property value, within 8 px) now takes that platform's whole state (position,
    values, state, timers), shifted by the placement difference. Placements differing in the property value (R12 1897,427: a different start direction)
    stay as they are. Needs the placements, i.e. `ObjectContinuity=world|period`.
  - Cost: 0.03-0.06 ms per swap.
- Harness additions: `<frame> tinfo <x> <y>` prints the 16x16 tile index at a layer 0 pixel (#40), `RSDK_OBJ_VALUES=1` adds a `TH: ovals` line with
  values 0-7 to every `objs` listing (#37); `<frame> objs <name|*> [x1 x2]` lists live entities whose type name contains `<name>`, `<frame> gprint <global>` prints a script
  global, `<frame> tile <cx> <cy> [chunk]` prints (and sets, like `SetTileLayerEntry`) a foreground layout entry.
  `RSDK_OBJ_LIST=` (empty string) lists every object at each load; `tests/obj_dump.input` swaps through the four R11 periods for that.
- Tests: `tests/check_object_continuity.sh` (inputs `tests/obj_continuity.input`, `obj_platform.input`, `obj_generator.input`, `obj_lamppost.input`, `obj_loop.input`): rings, a
  badnik, the sneakers monitor at 2128,728 (in both periods), ring lives, riding the R11A/B vertical platform through three swaps, the generator and the Good
  Future, the lamp post respawn, a layout edit, determinism and the reload path. The same input with `RSDK_OBJ_CONT=off` is the baseline that shows the old farming.
  Contact sheets: `tests/obj_sheets.sh` writes `shots/issue9/`.
- Tests for #37 #38 #40 #41: `tests/check_continuity.sh` (inputs `tests/ct_*.input`: R12A loop, R12A swing platform, R71A rotating platform, R32A glass
  bumpers, R11A red spring), media: `tests/issue37_media.sh <dir>` on the new and the old code, then `tools/issue37_sheet.py <before> <after> <out>`
  (before/after contact sheets and GIFs).
Known gaps: badniks are not linked across periods; objects of a period you are not in do not move (a badnik mid-patrol is where you left it, as in a paused
game; linked platforms are the exception); special rings, springs and other non-collectibles at the same position are not linked; loops whose position
differs between periods (R11B at y 556, R11C/D at y 336) are not linked (the terrain differs there anyway); Tails / 2P follower not special-cased; the act state is lost on
death (vanilla rule).

### Quick start into a level (issue #19)
`[TimeFlash] StartStage=R11A` (a stage folder from the stage lists: R11A Palmtree Panic 1, R12A PP2, R13C PP3 Good Future, R31A Collision Chaos 1, R41A, R51A, R61A,
R71A, R81A, ...; `Title` = normal start) boots straight into that stage as Sonic with no title, menu or character select. It only applies while
`[Dev] StartingCategory` / `StartingScene` are 0. It sets what the save-slot menu would: 3 lives, score 0, score bonus 50000, no lamp post, no time stones, Good/Bad
future flags clear, character 0 (Sonic), and `Options.GameMode=0` / `SaveSlot=0`, which is the no-save mode of the dev stage select (act clears and deaths do not
write a save slot). The dev ini (`tools/settings.dev.ini`) uses `R11A`; the shipped native, web and Android ini files use `Title` (the front end below, #36).
On the web page the "Start at" dropdown writes this key (and is remembered); `?list=1&pos=N` still works and wins over it.

## Front end: title, new game, load game, save slots (issue #36, phase 1)
The game boots into its own title instead of the Sega logo, the opening video and the 2011 title / menus: **Continue** (the last slot),
**New game** (pick one of 8 slots, a used slot asks before it is overwritten, then pick Rings / Free / Modern / Classic, then Palmtree Panic 1),
**Load game** (8 slot cards: zone and act, the 7 time stones, Good Future zones, lives, score, play time and mode; a used slot opens
Continue / Change mode / Delete, C deletes too), **Settings** (phase 1: points to the page's / the app's settings, or settings.ini on desktop),
**Extras** (Original intro: the Sega logo, the opening video and the 2011 title and menus, once; Classic menus: boot into those from now on)
and **Quit** (desktop only). Keys: arrows, A / Enter / Start = select, B / Esc / Backspace = back (on the title Esc keeps opening the dev
menu); gamepad: d-pad, A, B; touch and mouse: tap / click (hover moves the focus); Android pad: B is back.

- **One implementation for every platform**: `engine/RSDKv3/TFFront.cpp` (screens, save slots) on the small UI toolkit `TFUI.cpp`.
  Code is C++ in the engine, so desktop, web and Android show the same menus.
- **Sharp text at any size**: the game picture is 424x240 (or the configured width) and gets scaled up, so the UI is *not* drawn into the
  game's frame buffer. It is drawn by a small software rasterizer (analytic anti-aliased rounded rectangles, circles, gradients; text with
  stb_truetype) into its own 32-bit canvas at the size the game picture has on screen (capped at 6x), and put on top of the scaled game
  picture at present time: one streaming texture with `SDL_RenderCopy` on the SDL_Renderer path (web, Android, the release Linux / Windows
  builds) and one textured quad on the OpenGL path (the dev desktop build). Layout is in game pixels, so it lines up with the picture and with
  touch / mouse coordinates. On the web the canvas backing store follows the CSS size x devicePixelRatio while the menus are up (and goes
  back to the normal size when a game starts), so the menus are as sharp as the screen. Font: **Inter** 4.1 (SIL Open Font License 1.1,
  `engine/dependencies/all/inter/OFL.txt`), Medium / SemiBold / ExtraBold Italic, subset to Latin-1 + a few symbols (about 30 KB each),
  embedded by `tools/gen-fonts.sh` into `TFFontData.h`; `stb_truetype.h` (public domain / MIT) in `engine/dependencies/all/stb/`.
- **When it opens**: every load of the original title or main menu (presentation stage 0 or 1: boot, game over, the end of the credits,
  exit from the pause menu) is replaced by the front end, unless `[TimeFlash] ClassicMenus=true` (env `RSDK_TF_CLASSICMENUS=1`; web
  Settings > Classic menus, Android settings > Classic menus, or Extras > Classic menus in the game). While it is open no stage runs.
- **StartStage**: `Title` (default) = the front end; a stage folder (`R11A`, ...) = quick play straight into that stage with no save slot, in
  the settings.ini `GameMode`, exactly as before; `[Dev] StartingCategory / StartingScene` (the test harness) win over both. The web page's
  and the Android front screen's "Start at" default to `Title (save slots)`; their Mode is the mode of a quick play and the one offered
  first for a new game. The web Restart button with Start at = Title goes back to the title.
- **Save slots** are the game's own (`SData.bin`), so the scripts' time stone, Good Future and ending logic is unchanged: slots 1-4 are
  the original SaveRAM slots 0-3 (slot 1 is the 2011 title's New Game / Continue slot, so an existing save shows up there), slots 5-8 live at
  `SaveRAM[4096..4127]` (the mod scripts map `Options.SaveSlot` 4-7 there: Global/ActFinish, Global/DeathEvent, Special/StageFinish). The
  game saves at its own save points (act end, special stage end, game over). TimeFlash-only fields go to `TimeFlashSaves.ini` next to
  `SData.bin` (mode, play time, last period, last saved, last slot). Both are written to a temp file and renamed over the old one. Locations:
  the game folder on desktop (as before), the app's files on Android, `/game` synced to IndexedDB on the web (the page keeps both files).
- **Mode lock**: a slot keeps the mode it was started in; loading it sets that mode. Load game > Change mode asks and re-marks the slot.
  While a slot is played the live mode switches (F5 / 5, the web Mode button, the Android settings page) are refused with a notice. A save
  made by the original menus has no mode yet ("Not set") and takes the mode it is first played in.
- Tests: `tests/check_front.sh` (boot, new game, act end save, reload, mode lock, slots 5-8, change mode, delete, overwrite warning, original
  intro, classic menus, StartStage quick play; the harness screenshot is the UI composited at `RSDK_UI_SHOT_SCALE` x, default 3),
  `tests/fe_present.sh` (X screenshots of both presentation paths + a mouse click), web: `node tools/fe-web-test.js <bundled-url> <outdir>`.

## Level map (issue #26)
A map of the act you are playing, in all four time periods, drawn at runtime from your own Data.rsdk (nothing is committed or shipped
except object group names). Modelled on the sister project sonicmania-mobile's map viewer; the engine side is written for RSDKv3.

- **Web, in game**: the **Map** button under the canvas or **M**. The game pauses (the main loop parks, music pauses) and the map
  covers the page. Drag / pinch / wheel to pan and zoom (fling keeps gliding), double click zooms in, arrows pan, **+** / **-** zoom,
  **[** / **]** previous / next period, **M** / **Esc** / the X button go back to the game exactly where it was (keys pressed on the
  map never reach the game; key-ups do, so nothing stays held). Only inside a zone stage.
- **Web, standalone**: `map.html` ("All level maps" link on the game page) boots the engine hidden and muted with the Data.rsdk the game
  page stored, and lets you browse every zone / act / period without playing. `#<stage list pos>/<x>/<y>/<zoom>` keeps the view.
- **Android**: the map button next to the gear in the touch panel (`controls_layout.json` `map`). Pan, pinch, fling, double tap, the
  burger menu, X or Back (or gamepad Select / B) returns to the game. Code: `MapOverlayView.java`, `MapNative.java`, `MapButton.java`.
- **What it shows**: the foreground (128x128 chunks of 16x16 tiles, read straight from the layouts, chunk table, tileset and palette),
  a still dimmed backdrop drawn by the engine's own parallax / BG layer code, objects drawn by **their own ObjectDraw scripts** (rings,
  item boxes with their contents, enemies, springs, time posts, breakables with a dashed outline, gimmicks; invisible "logic" objects
  are off), and the player as the game draws him with a pulsing ring. Object groups are toggled in the burger menu, plus Backdrop,
  Labels and Find me.
- **Periods**: Present / Past / Good Future / Bad Future of the act at the top; the one you are in is marked (dot) and the shown one
  highlighted in its colour. The current period is the live state; the others come from the per-period snapshots (#8), so switching
  needs no stage load, and from the object-continuity tables (#9): a period you visited shows its objects as you left them, and rings /
  monitors collected elsewhere are gone (ObjectContinuity=world). In another period a faint copy of Sonic marks where a swap would put
  him (X/Y clamped into that layout). In the Past the **machine** (Transporter) and the **Metal Sonic projector** are circled and
  labelled, time posts are circled (Past = gold, Future = blue) and stay findable as dots when zoomed out; the status line says whether
  the machine and the projector are destroyed (`Transporter_Destroyed`, `MetalSonic_Destroyed`; the machine decides the Good Future).
- **Engine** (`engine/RSDKv3/TFMap.cpp`, C API `tf_map_*`, exported to JS and through JNI): `pause`, `open` (JSON: stage, periods,
  player, flags), `period` (layers + objects), `capture` (objects in batches; each is drawn alone into an offscreen 512x240 screen
  twice, on black and on white, to recover alpha, cropped and deduplicated by FNV hash), `stamp`, `render` (a 256x256 texel region at
  mip shift 0-6: exact, 2x2 box, 4x4-px block averages, per-tile averages), `backdrop`, `close`. To draw another period's objects its
  script code, jump table, functions, object scripts, type names, sprite frames, animation tables, sprite sheets and palettes are put
  in place for the batch and the live ones copied back. Snapshots now also keep the post-startup script tables, object table and
  palettes (`TFSnap::m*`, about 130 KB per period; R11 4 periods 7.9 MB instead of 7.4 MB).
- **The map never changes the game**: every engine variable a draw script or the BG code can touch is saved before and restored
  after (entities, globals, script engine, players, palettes, line buffer, draw lists, camera, screen size, parallax and layer
  scroll, `tfDraw`), sounds are not played (`PlaySfx`), the scripts get private random numbers (`FUNC_RAND`) and additive /
  subtractive ink is skipped while it draws. Harness line `<frame> map` runs a full self test inside that frame (open, every period,
  capture every object, chunks at every mip level, backdrop, close) and prints timings and an engine state hash before / after.
  `tests/check_map.sh`: R11A object-continuity run without and with five map self tests (Present, just after a swap to the Past, ...):
  identical trace (921 lines) and screenshots, state hash unchanged in all five.
- **Performance** (2 vCPU droplet, native): period select 1-4 ms, drawing all objects of a period 18-31 ms (314-398 objects, 0.05-0.09
  ms each, 40-48 unique stamps, 0.2-0.3 MB), 256x256 chunk 0.3 ms (full res), 1.5-2.7 ms (shift 1), 0.6-1.2 (2), 1.2-3.3 (3), 0.3-2.9
  (4-6), backdrop 0.5 ms; the whole self test (4 periods) 214 ms. Web (headless Chrome, SwiftShader, same droplet): open 80-130 ms,
  all objects of a period 85-270 ms (up to 616 objects, batches of 48 between frames), chunks about 0.8 / 3.4 / 1.2 / 1.9 ms at
  shift 0-3, standalone act load 0.5 s. The view renders at most 6 chunks per frame (a coarser level fills the hole meanwhile), keeps
  an LRU of at least 160 chunk bitmaps (Android 120) and twice what one frame uses, never evicting a chunk drawn in the current
  frame (no zoomed-out flicker); the stamps and the selected period's tile copies are freed when the map closes.
- **Object groups**: `web/object-groups.json` (names only), made by `tools/gen-object-groups.py` from a names dump of your own data
  (`RSDK_MAP_TYPES=file` appends "type name / script" for every compiled script) and the mod's text scripts (Player_BadnikBreak =
  enemy). `tools/build-android.sh` copies it into the APK assets.
- Tests: `tests/check_map.sh` (native, determinism + hash), `tools/map-test.sh [overlay|standalone]` (headless Chrome via
  `tools/map-test.js` against `dist/web-bundled`: M / button / Esc, frame counter stops and resumes, zoom levels, toggles, all periods,
  every act of `ACTS` in all periods, console errors).
- Known gaps: the backdrop is one still view (at the player / act start), not parallax-correct across the map; water (Tidal Tempest)
  is not tinted on the map; objects whose look depends on state that only their ObjectMain sets show their first frame (Monitor is
  special-cased to show its item); the map is SW-renderer only (all shipped builds); no HW renderer path.

## Releases

Pushing a version tag builds everything on GitHub Actions (`.github/workflows/release.yml`) and creates a GitHub Release:
signed Android APK, Linux tarball, Windows zip and the bring-your-own-data web tarball, with notes from the commits since the previous tag.
`workflow_dispatch` runs the same builds without a release (artifacts only). **No game data is ever built or uploaded by CI**: every job runs
`tools/ci/guard-artifacts.sh` (fails on `.rsdk`/`.ogg`/`.ani`/video members or oversized files), and `Data.rsdk` stays local.

```
git tag v0.4.1 && git push --tags      # CI builds + publishes the release (about 15 min)
tools/deploy-pro.sh v0.4.1             # on pro: deploy it (add --dry-run to preview, --new-in "text" to set the APK page line)
```

`tools/deploy-pro.sh` downloads the release (`gh release download`), puts the APK in `~/soniccd/site/apk/` and regenerates `apk/index.html`
(version, link and the "New in" line, taken from the release notes unless `--new-in` is given), copies the Linux/Windows packages to
`sessions/sonid-cd-flash/builds/`, and builds the LAN web build locally with no compile: the release's no-data web tarball + the local
`Data.rsdk` + a bundled `config.js`, then `rsync -a --delete --exclude transitions --exclude apk` into `~/soniccd/site/`.
Bump `versionName` in `android/app/build.gradle` before tagging (the APK file name comes from it). Secrets (repo): `TF_KEYSTORE_B64`, `TF_KEYSTORE_PASS`
(from OpenBao `kv/sonic-cd-timeflash-android`); the job also checks the signer is the TimeFlash release certificate.

## Web build (WebAssembly, issue #10)
`tools/build-wasm.sh` builds the engine with Emscripten (emsdk 3.1.74, installed on demand; run it on the build droplet:
`tools/remote.sh 'tools/build-wasm.sh --bundle game/Data.rsdk'`). SDL2, ogg and vorbis come from Emscripten ports, the
software renderer is used (SDL_Renderer on WebGL), the loop is `emscripten_set_main_loop`, theora is replaced by a stub (videos are
skipped), and the Plus code is off. Output (plain static files):
- `dist/web/`: `index.html`, `config.js`, `RSDKv3.{js,wasm,data}`. **No game data.** The page asks for your own `Data.rsdk` once and keeps it
  in IndexedDB (never uploaded). This is the build for GitHub Pages (#11).
  Live at https://awkto.github.io/sonic-cd-timeflash/ (`.github/workflows/pages.yml`: builds on push to main and `v*` tags and on PRs, guards that no `.rsdk`/game asset is in
  the site; only `main` deploys, as the `github-pages` environment allows only the default branch). **Bring your own Data.rsdk** (Sonic CD 2011, Steam/mobile/console); it stays in your browser and nothing game-related is hosted.
  License note: non-commercial use only, Plus DLC code off, original authors credited (`engine/LICENSE.md`, copied to the site).
- `dist/web-bundled/`: the same plus `Data.rsdk` next to it (`config.js` says `bundled`). **Never publish this one** (#12, LAN only).
- `RSDKv3.data` holds `settings.ini` (`web/settings.web.ini`: DevMenu off, GameMode=rings, DebugKeys on), `mods/TimeFlash` and `modconfig.ini`.
- Controls: arrows, Z/X/C jump, Enter start. A / S / D (or gamepad X / Y / B) = Past / Present / Future in the Rings, Free and Modern modes (#27), 5 (or the Mode button) next play mode, M (or the Map button) level map (#26), R (or the Record button) record video (#35), hold Tab (or the Hold: fast-forward button) fast-forward (#33; speed and Skip act end next to Play, #32), F1-F4 or 1-4 debug time travel with the current transition (Debug keys checkbox, default on), 9 (or the Transition button) next transition, 0 live/frozen (F-keys are `preventDefault`ed by the page). Page layout (#49): a front screen (first run: "Choose your Data.rsdk" with drag-and-drop and a file check; then the mode cards, Transition, Start at and Play), then the game canvas with a toolbar (Mode, Transition, Restart, hold fast-forward, Map, Record, full screen, Settings) and a folding controls card. Settings is a slide-over grouped like the Android app: Game (mode, start at, skip act end, debug keys), Time travel (transition styles, speed), Controls & camera (spindash, camera, fast-forward speed), Audio (soundtrack), Display (aspect, scale), Game data (replace / forget). All choices are remembered in localStorage, written into settings.ini at Play, and switched live while playing (`Module.tfReq` 100+ mode, 200-202 / 210-211 / 220-221 / 230-231, 20000+ pool, 30000+ width).
- Saves (`SData.bin`, `SGame.bin`) are copied to IndexedDB when the game rewrites them. `?list=1&pos=4` boots straight into a stage
  (StartingCategory/StartingScene), `?fps=1` shows an engine fps counter.
- Audio: `SDL_Init(SDL_INIT_EVERYTHING)` fails in the Emscripten build ("SDL not built with haptic support") before the audio subsystem is initialised, which left the
  web build silent (no music, no SFX). `InitRenderDevice` now initialises the audio subsystem on its own when that happens (`Drawing.cpp`); the browser runs the music sync
  of #7 (SDL audio via a ScriptProcessorNode on the main thread, so no threads and the lock is a no-op there). Headless Chrome log: `TF: music swap: ... seek=2.000 ms ... total=3.000 ms`
  (the page clock has ms resolution; wasm is slower than native, 3-5 ms for the whole music swap).
- Aspect ratio (#34): the **Aspect** dropdown under the game sets the engine's screen width (always 240 lines): 4:3 (320), 16:10 (384), 16:9 (424),
  Wide 2.2:1 (530, the default and the `ScreenWidth` in `settings.web.ini`), 21:9 (560) or **Fit window** (the width that matches the browser window,
  320-640, and the page drops its 1100 px column). It is written into `settings.ini` at Play and changes **live** while playing
  (`Module.tfReq = 30000 + width` -> `TF_ResizeScreen` in `Drawing.cpp`: the canvas, the screen textures and the frame buffers are made again at the
  new width between two frames; objects that placed themselves when the scene started, such as a title card, keep their place until the next scene).
  **Scale**: Sharp fit (as big as fits, square pixels), Integer (whole device pixels per game pixel) or Smooth fit (bilinear). The page gives the canvas
  an exact CSS size with the game's aspect and centres it on black, so the picture is never stretched, whatever the window shape. Both are remembered;
  `?aspect=4:3|16:10|16:9|wide|21:9|fit|<width>` and `?scale=sharp|integer|smooth` set them from the URL.
- Special stage "stretched" (#39): not stretched, in the page or in the engine. The canvas CSS size has exactly the engine's aspect (measured: CSS scale
  x = y at every width), and the special stage is width-aware: the 3D floor steps by the same amount per pixel at any width and is centred on
  `SCREEN_CENTERX`, the UFOs / rings / Sonic are drawn with one uniform scale around `Screen.CenterX`, so the native build at 320 / 424 / 530 shows the
  same picture with more floor at the sides (round planets everywhere). What looks wide is the field of view: 530 shows 66% more width than the
  original 320 (2011's widescreen is 424), with the same focal length. Pick 4:3 or 16:9 in Aspect for the classic look.
- Recording (#35): **Record** (or `R`) records the gameplay to a 60 fps WebM (`timeflash-YYYYMMDD-HHMMSS.webm`, downloaded at Stop) with the game
  sound, `web/tfrec.js`. The engine calls `Module.tfOnFrame()` right after every presented frame (`RetroEngine.cpp`); the page wraps the canvas in a
  WebCodecs `VideoFrame` stamped with the recorded frame count / 60, so every game frame is in the file once, at exact 1/60 s steps, even if the
  browser's frame rate jitters. The sound is copied from SDL's ScriptProcessorNode output (stamped by sample count) and encoded to Opus; VP9 (VP8 if
  not available) + Opus are muxed by webm-muxer 5.1.4 (MIT, loaded from jsDelivr with SRI only when recording starts). Without WebCodecs (or with
  `?rec=mediarecorder`) it falls back to `canvas.captureStream(60)` + MediaRecorder (real-time capture). Encoding is asynchronous and never drops
  frames. If the game itself runs below 60 fps (a slow machine) the video, which has the game's frames, is shorter than the sound, which is real
  time; the toast says so.
- `tools/wasm-test.js` is the headless-Chrome check (puppeteer, SwiftShader) used for verification (modes `aspect` and `record` for #34 / #35).
- Credit: the idea follows the upstream web-build PR RSDKModding/RSDKv3-Decompilation#197 (some100); the code here is our own.

## Native test builds (Linux / Windows)

`tools/remote.sh 'tools/package-native.sh [linux|windows|all]'` builds `dist/timeflash-linux-x86_64.tar.gz`
(ubuntu:22.04 container, SDL2/ogg/vorbis/theora bundled in `lib/`, rpath `$ORIGIN/lib`, `run.sh`) and
`dist/timeflash-windows-x64.zip` (mingw-w64 cross build, static single .exe; toolchain `engine/platforms/mingw-w64.cmake`,
platform file `engine/platforms/MinGW.cmake`). Both have DLC off, the software renderer, `settings.ini` with `GameMode=rings` and `DebugKeys=false`,
the mod, and no game data (users add their own `Data.rsdk`). `tools/native/verify.sh linux|container|wine` runs a package
under Xvfb with scripted swaps and screenshots (needs `game/Data.rsdk`, test only).

## Android app (issue #24)
`android/` is the app (package `dev.awkto.timeflash`, "Sonic CD TimeFlash", 0.4.0, minSdk 26 / target 34, arm64-v8a + x86_64). It is SDL2 2.28.5
(`SDLActivity`) + this engine with the software renderer, like the web build; the Java shell is modelled on the sister app sonicmania-mobile
(launcher + data import, gear settings, portrait panel). **No game data in the APK**: the first start asks for your own `Data.rsdk` (system file
picker) and copies it into `Android/data/dev.awkto.timeflash/files/game/` once. That folder also holds `settings.ini`, the saves and `mods/TimeFlash`
(copied from the APK whenever the APK changes).

Build (on a droplet, not on pro): `tools/build-android.sh --setup` once (JDK 17, cmdline-tools, SDK 34, build-tools 34, NDK 26.3, cmake 3.22), then
`TF_KEYSTORE=... TF_KEYSTORE_PASS=... tools/build-android.sh` -> `dist/timeflash-android-0.4.0.apk`. The script fetches SDL2 / ogg / vorbis / theora
sources into `engine/dependencies/android/` and SDL's Java glue into `android/app/src/main/java/org/libsdl/app/` (both gitignored, unmodified),
stages `settings.ini` + the mod into `android/app/src/main/assets/game/`, and refuses to build if any game data ended up there.
**Signing**: release key `pro:~/sessions/sonid-cd-flash/keys/timeflash-release.jks` (PKCS12, alias `timeflash`); the keystore (base64) and its
password are in OpenBao `kv/sonic-cd-timeflash-android` (`store_password`, `keystore_b64`). On a host where `bao` is logged in the script fetches
both by itself. Never commit the keystore (`android/.gitignore`). Without `TF_KEYSTORE` the APK is signed with the debug key.

- **Look** (#30): dark night-blue theme with a Sonic CD gold accent, a text-only logo (no game art), built in code from one small kit
  (`Ui.java`: title block, section cards, segmented controls, picker rows, switch / slider rows, buttons; palette also in
  `res/values/colors.xml`) so in-app menus can reuse it (#25).
- **Front screen** (`FrontActivity`, one portrait screen, no scrolling): version chip and settings gear on top, the logo, Mode as four cards
  (Rings / Free / Modern / Classic, a one-line description of the selected one), Transition and Start at as picker rows (tap = list), a big Play.
  Values: Transition (a multi-choice dialog, #44: tick one style, or several = `Random (N)`, a random one on every time travel; tiles default,
  anchored, sweep, wind, rip, warpstrip, radial, dither, blinds, instant), Start at (Title screen or a zone/act, the same list as the web page) and Play; remembered. Each Play writes `GameMode`,
  `TransitionStyle`, `StartStage`, `ScreenWidth` and the settings page values (`TransitionSpeed`, `Soundtrack`, `OriginalControls`, `FullScreen`) into `settings.ini` (`GameFiles.java`; in-game volumes / language carry over).
  It is plain Android so it can shrink to data import + device settings if in-engine menus replace it (#25).
- **Screen**: portrait by default and fixed: the game is **320x240 (4:3)** on top, the controls below. 4:3 rather than 424x240 because in portrait
  the width is the limit: 320 px across a 1080 px phone is a 3.4x scale, against 2.5x at 424, so sprites are a third bigger and the controls
  still get more than half the screen (the same choice as the sister app). Landscape (setting) uses 424x240, pillarboxed, controls overlaid.
  Scaling is the engine's sharp bilinear (`ScalingMode=2`). VSync is off and the engine keeps a 60 Hz schedule itself with a 1 ms sleep, so 90/120 Hz
  phones do not run the game fast (`RetroEngine.cpp`, Android branch).
- **Buttons** (#27; one table, `android/app/src/main/assets/controls_layout.json` `actions`: jump | past | present | future | start | none).
  The gamepad uses the same face buttons as the screen; **A is the only jump** (see Play modes: in Modern / Free / Rings B, X and Y never jump):

  | On screen | Label | Action | Gamepad | Keyboard |
  |---|---|---|---|---|
  | d-pad | | move | d-pad / left stick | arrows |
  | A | JUMP | jump | A | Z, X, C |
  | X | PAST | Past (Free) / one back (Rings) / arm back (Modern) | X (`PadPast=2`) | A |
  | Y | PRESENT | Present (Free), unused in Rings / Modern | Y (`PadPresent=3`) | S |
  | B | FUTURE | Future, again = other Future (Free) / one forward (Rings) / arm forward (Modern); in the menus also back (button B) | B (`PadFuture=1`) | D |
  | Start | START | pause | Start | Enter |
  | gear | | settings | Select (also the Back key) | Back |
  | map | | level map (#26): pauses the game, all four periods; X / Back returns | | M (web) |
  | >> (top right) | | fast-forward while held (#33), `FastForwardSpeed` (Settings > Game, default 4x) | RT / R2 | Tab |

  Multitouch, slide between face buttons, 8-way d-pad, haptics (setting). The held actions go to the engine as a bitmask
  (`GameActivity.nativeSetTouchPad` -> `engine/RSDKv3/TFAndroid.cpp`, `TF_TOUCH_*`), merged into `ProcessInput` with the keyboard / gamepad state
  (so pressing anything on the pad also counts as "press any button"). Only the presentation stage list (title, menus) treats the on-screen B
  as button B. The front screen and the settings page show the same button help.
- **Gamepads**: SDL2's Android controller support (`SDLControllerManager` -> `SDL_CONTROLLERDEVICEADDED` -> `ControllerInit` in `Input.cpp`, SDL
  generates a mapping for any Android gamepad), so the `[Controller 1]` and `PadPast/PadFuture/PadTravel` settings apply as on PC. On-screen
  controls: **Auto** (default) hides them while a gamepad is connected (`InputManager` device listener), **Always on**, **Off**; the gear stays.
- **Settings** (gear, Back key, gamepad Select; #30: grouped cards **Game** (mode, transition (#44: a grid of style chips, tick one or several for a random pool, with a line that says what the choice does), transition speed, spindash, soundtrack, camera, fast-forward speed, skip act end),
  **Screen** (orientation, full screen), **Controls** (on-screen controls, landscape opacity, haptics, folded button guide), **Data** (Data.rsdk,
  re-import, game folder, quit to front screen); segmented controls and switches instead of radio lists; **Back to game** fixed at the bottom,
  in the top bar on short (landscape) screens; works with the system bars shown): mode, transition, **transition speed**, **spindash** (Modern / Classic) and **soundtrack**
  (JP / US) (#28; applied live when you return to the game: `nativeSetGameMode` / `nativeSetTransitionPool` / `nativeSetTransitionSpeed` /
  `nativeSetSpindash` / `nativeSetSoundtrack`, queued in atomics and applied on the engine thread at the next frame, with an on-screen notice;
  also written into settings.ini at every start), orientation (on the next start; "Restart game now"), **Full screen** (#28, default on:
  immersive, system bars hidden, SDL's own fullscreen style; off: the status and navigation bars stay and the game and the controls are laid
  out between them; written as `[Window] FullScreen` at start and switched live with `SDLActivity.setWindowStyle`), on-screen controls auto/on/off, haptics, landscape overlay opacity, re-import Data.rsdk, the game
  folder path. Opening it pauses the game (the engine's focus pause). "Quit to front screen" ends the game.
- **Emulator note** (#30): with `-gpu swiftshader_indirect` the emulator's host process sometimes exits silently on the first render of the
  new screens (a blurred text shadow on the logo did it every time and was removed; after that it was intermittent and no single view
  caused it in a bisect). `-gpu guest` never did, through import, front screen, settings, landscape and the game; use it for UI tests.
- The scripts see a **standard (PC) device** (`TF_ANDROID_STANDARD`, `RetroEngine.hpp`: `Engine.DeviceType` standard, platform id Windows,
  `Platform=0`), so the menus are the PC ones and the game draws no touch pad of its own; this is the setup the native and web builds are tested with.
  The game runs in its own process (`:game`) that ends when the game quits, so each Play starts a fresh engine.
- Quick start as on PC: `DebugKeys=false`, `DevMenu=false`, `StartStage` from the front screen. Videos: theora is built in; if the data has no
  video files the engine skips them.
