# TimeFlash: realtime time travel for Sonic CD (2011, RSDKv3)

## Goal
1. **Debug mode**: press a key and swap between Present / Past / Good Future / Bad Future
   instantly, in place, keeping Sonic's position, speed, state, rings and the timer.
2. **Gameplay mode**: keep the original rules (hit a Past/Future post, keep top speed for a while)
   but replace the warp cutscene and load with an **instant** swap: no white flash, no
   warp animation, no title card or fade.

## How vanilla time travel works (findings)
- Each time period is its own stage, so the list positions of zone N act 1/2 are consecutive:
  `RxyA` Present, `RxyB` Past, `RxyC` Good Future, `RxyD` Bad Future. Act 3 has only C and D.
  Run `RSDK_DUMP=1` to print the stage lists and global variables.
- `Players/PlayerObject.txt`: after a time post, `Warp.Destination` is set. Running at speed
  starts `Warp.Timer`, and at 204 frames the player script spawns a `Time Warp` object.
- `Global/TimeWarp.txt`: copies the player into the `Warp.*` globals
  (XPos, YPos, velocity, speed, state, animation, angle, rings, ...).
  It calls `StageSetup_SaveStageState`, stores the timer in `Rec_*`, plays the sparkle
  cutscene, works out the target `Stage.ListPos` (+1 past, +2/+3 future, back to present),
  then calls `LoadStage()`.
- `Global/StageSetup.txt` and `TitleCards/R?_TitleCard.txt`: when `Warp.XPos > 0` they put the
  player back from `Warp.*`, restore the time and run `StageSetup_LoadStageState`.
  The title card then does a white fade-in and gives control back.
- Engine: `LoadStage()` only sets `stageMode = STAGEMODE_LOAD`. The next frame runs
  `LoadStageFiles()`, which loads scripts, tiles, collision, background, chunks, layout and
  startup objects, and doesn't draw anything that frame.

**So the bulk of the work is in the scripts**: skip the cutscene, skip the fade, and give control
back on the very next frame. The engine work is: (a) no blank frame or hitch while loading,
(b) a debug hotkey hook, and (c) optionally preloading all four periods for a zero-ms swap.

## Prior art (reviewed 2026-11-09, zips kept outside the repo in ../ref/)
- **Insta-travel** by CompositeGenesis (gamebanana 576343): needs all 7 Time Stones. Up+Jump opens
  a spinning time-stone menu, you pick Past or Future, then a white fade of about 76 frames and the
  vanilla `LoadStage()`. Arrival is the vanilla title-card fade. **Reuse:** the `Data/Game/game.xml`
  pattern for adding objects (`forceLoad="true"`) and global variables without replacing
  GameConfig.bin. Its `InstTravel_FinishWarp` ListPos maths is the same as vanilla TimeWarp.
- **Time Travel Overhaul** by TheStoneBanana (gamebanana 50080): keeps the post and run rule, but
  replaces the cutscene with a short white flash (about 14 frames) and `LoadStage()`. On arrival
  the title card skips its fade-in (`FadeA=0`) and **carries invincibility, speed shoes and the
  shield** across through the new globals `Warp.Invincible`, `Warp.SpeedShoes` and `Warp.Shield`.
  Music keeps playing if a power-up is active. It also adds a "fire trail" WarpStar effect while
  charging. It ships a full replacement GameConfig.bin to add those globals, and it is written in
  the older unpacker script style.
  **Reuse:** its arrival logic is close to #4 and its power-up carry-over goes into #4 too.
  Add the globals through game.xml instead of a replacement GameConfig.bin.
- **Sonic CD Restored** (gamebanana 534792; warp by TheStoneBanana): only a Peel Out, Spindash or Drop Dash starts the warp timer, which fires at 83 frames, then a short white fade and a normal reload. See #5.
- **None of these mods** is actually instant: both still fade to white and reload on a blank frame.
  Neither has a debug hotkey. Our own work is #2 (same-frame swap), #3 (debug realtime swap),
  #7 (music) and #8 (zero-hitch preload). Credit both mods for any idea we port. Don't vendor
  their files.

## Layout
- `engine/` holds the vendored RSDKv3 decomp (upstream @2a7fd8b) and our engine changes.
- `mod/TimeFlash/` holds the vendored script decomp (upstream @dad641a), loaded as `.txt`
  scripts through the mod loader (`TxtScripts=true`). Scripts go in `Data/Scripts/`, not `Scripts/`.
- `tools/setup.sh <Data.rsdk>` builds the engine and creates `game/`.
  `tools/run.sh` runs the game headless under Xvfb, with input scripts and screenshots.
- `game/` is gitignored. Data.rsdk is never committed.

## Work items (one GitLab issue each, done in order, one agent at a time)
1. **Test harness**: deterministic headless runs. Under Xvfb the game runs about 13x too fast
   (no vsync). Add a frame cap and an env var for a fixed frame count, scripted input
   (xdotool or an engine-side input file), screenshot on frame N, and a per-frame log hook
   (player X/Y, stage, period). Every later item depends on this for verification.
2. **Engine: no-blank-frame load path**: when a TimeFlash swap is requested, run the
   `STAGEMODE_LOAD` work and then the `NORMAL` update and draw in the same frame. Measure and
   log the load time in ms per swap. Off by default; vanilla behaviour stays the same.
3. **Debug mode: hotkeys F1 to F4** for Present / Past / Good Future / Bad Future.
   The engine writes a request into a new global (`TimeFlash.Request`, added via mod
   `Data/Game/Game.xml`). A script function (`TimeFlash_Swap`, polled from StageSetup or HUD)
   saves `Warp.*`, the `Rec_*` time and the stage state, works out the target ListPos from
   the current period, and calls `LoadStage()`. Act 3 only has C and D.
4. **Instant arrival**: in StageSetup and every `R?_TitleCard`, when arriving from a
   TimeFlash swap, skip the white fade and the title card and give control back immediately.
   Also no 8000-frame invincibility, keep the camera with no snap or lag, and keep shields
   and invincibility.
5. **Gameplay mode**: the TimeWarp object's SETUP state calls the same `TimeFlash_Swap` instead
   of the cutscene. Keep the post and run requirement, with a configurable run time. The
   mode toggle lives in settings.ini `[TimeFlash] Mode=debug|gameplay` and in the dev menu.
6. **Edge cases**: spawning inside solid ground in the other period (add a push-out or
   safe-spot search), water levels (Tidal Tempest), bosses and act 3, death or hurt state
   during a swap, Tails/2P, special states (tubes, spinning tops, conveyors). Also decide
   whether the time post should be "consumed" after a swap.
7. **Music continuity**: on a swap, seek the new period's track to the same position, or
   crossfade, instead of restarting it.
8. **Zero-hitch swap (perf)**: preload or snapshot all four periods of the current act
   (tiles, collision, chunks, layout, palettes, scripts, sprite sheets) and swap pointers or
   memcpy instead of reading Data.rsdk. Target under 1 frame (16 ms) on a low-end CPU.
9. **Object continuity (stretch)**: carry over destroyed badniks and collected rings or
   monitors by position between periods, beyond what `StageSetup_SaveStageState` already does.
   Done: each period keeps its live object table while you are away, and rings/monitors are linked across periods by
   position (README "Object continuity between periods").

## Release phase: user-test builds (start once the debug swap and instant arrival are solid)
10. **WASM build.** Emscripten port of the engine: SDL2 and GLES via emscripten ports
    (`-sUSE_SDL=2 -sUSE_OGG=1 -sUSE_VORBIS=1`, theora built from source or videos disabled), and
    the main loop through `emscripten_set_main_loop`. The mod scripts and settings.ini go into
    the preload FS. Keyboard plus the F1-F4 debug keys, and gamepad if it's easy.
    Look at existing community web ports of the RSDK decomps first.
11. **GitHub Action and GitHub Pages.** On a push to main or a tag, build the WASM and publish
    to Pages. **Pages is public, so no game data is bundled.** The page asks the user for their
    own `Data.rsdk` once and stores it in IndexedDB. The engine license applies: Plus DLC
    disabled and non-commercial.
12. **soniccd.pro.dnsif.ca.** The same WASM build with Data.rsdk **bundled**. It's only
    reachable inside the LAN/VPN: wildcard DNS resolves to 10.33.11.61, a private address.
    Use the standard pro pattern: a static-file container (nginx or caddy) on `127.0.0.1:50xx`,
    and an nginx vhost `/etc/nginx/sites-enabled/soniccd.pro.dnsif.ca` with the wildcard cert
    `/etc/nginx/ssl/pro.dnsif.ca.{crt,key}` (copy duke.pro.dnsif.ca). Never put the bundled
    image or data on Docker Hub or GitHub. Build it locally on pro or the droplet. If the
    subdomain is ever made public, add auth first.

## Rules for agents
- The lead works in a separate worktree (../tf-lead), so the main checkout belongs to the agent.
- Work on one issue, on a branch named `issue-<n>-slug`, then open a PR to `main` on GitHub.
- Verify in the real game using `tools/run.sh` with screenshots or logs, and attach the evidence
  to the GitLab issue.
- Never commit Data.rsdk, game/ or any game assets.
- Keep the upstream license (engine/LICENSE.md) and credits. Build with Plus DLC disabled for
  anything shared. Non-commercial.
- Heavy runs go on the DigitalOcean droplet, not on pro.dnsif.ca.
