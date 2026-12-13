# Platforms, builds and releases

Details of the web, Linux / Windows and Android versions, how they are built and how releases are made. The short version of
"how do I build it" is in the [README](../README.md#build-from-source).

Every shared build must keep the Plus DLC code disabled (`-DRETRO_DISABLE_PLUS=ON`) and must not contain any game data
(see [engine/LICENSE.md](../engine/LICENSE.md)). All the build scripts below do both.

- [Releases and CI](#releases-and-ci)
- [Web build (WebAssembly)](#web-build-webassembly)
- [Native builds (Linux / Windows)](#native-builds-linux--windows)
- [Android app](#android-app)

## Releases and CI

Pushing a version tag builds everything on GitHub Actions (`.github/workflows/release.yml`) and creates a GitHub Release:
signed Android APK, Linux tarball, Windows zip and the bring-your-own-data web tarball, with notes from the commits since the previous tag.
`workflow_dispatch` runs the same builds without a release (artifacts only), which is a handy compile check for a branch.
**No game data is ever built or uploaded by CI**: every job runs `tools/ci/guard-artifacts.sh` (fails on `.rsdk`/`.ogg`/`.ani`/video
members or oversized files), and `Data.rsdk` stays on your machine.

```
git tag v1.2.3 && git push --tags      # CI builds and publishes the release (about 15 min)
```

Bump `versionName` / `versionCode` in `android/app/build.gradle` before tagging (the APK file name comes from it).
Repository secrets used by the Android job: `TF_KEYSTORE_B64` (the release keystore, base64) and `TF_KEYSTORE_PASS`; the job also
checks that the APK is signed with the project's release certificate (its SHA-256 is pinned in the workflow, so a fork has to change it
or drop that step). `.github/workflows/pages.yml` builds the web version on every push to `main` and deploys it to GitHub Pages.

## Web build (WebAssembly)
`tools/build-wasm.sh` builds the engine with Emscripten (emsdk 3.1.74, used from PATH or installed on demand into `~/emsdk`). SDL2, ogg and vorbis come from Emscripten ports, the
software renderer is used (SDL_Renderer on WebGL), the loop is `emscripten_set_main_loop`, theora is replaced by a stub (videos are
skipped), and the Plus code is off. Output (plain static files):
- `dist/web/`: `index.html`, `config.js`, `RSDKv3.{js,wasm,data}`. **No game data.** The page asks for your own `Data.rsdk` once and keeps it
  in IndexedDB (never uploaded). This is the build for GitHub Pages.
  Live at https://awkto.github.io/sonic-cd-timeflash/ (`.github/workflows/pages.yml`: builds on push to main and `v*` tags and on PRs, guards that no `.rsdk`/game asset is in
  the site; only `main` deploys, as the `github-pages` environment allows only the default branch). **Bring your own Data.rsdk** (Sonic CD 2011, Steam/mobile/console); it stays in your browser and nothing game-related is hosted.
  License note: non-commercial use only, Plus DLC code off, original authors credited (`engine/LICENSE.md`, copied to the site).
- `dist/web-bundled/`: the same plus `Data.rsdk` next to it (`config.js` says `bundled`). **Never publish this one** (local testing only).
- `RSDKv3.data` holds `settings.ini` (`web/settings.web.ini`: DevMenu off, GameMode=rings, DebugKeys on), `mods/TimeFlash` and `modconfig.ini`.
- Controls: arrows, Z/X/C jump, Enter start. A / S / D (or gamepad X / Y / B) = Past / Present / Future in the Rings, Free and Modern modes, 5 (or the Mode button) next play mode, M (or the Map button) level map, R (or the Record button) record video, hold Tab (or the Hold: fast-forward button) fast-forward (speed and Skip act end in Settings), F1-F4 or 1-4 debug time travel with the current transition (Debug keys checkbox, default on), 9 (or the Transition button) next transition, 0 live/frozen (F-keys are `preventDefault`ed by the page). Page layout: a front screen (first run: "Choose your Data.rsdk" with drag-and-drop and a file check; then the mode cards, Transition, Start at and Play), then the game canvas with a toolbar (Mode, Transition, Restart, hold fast-forward, Map, Record, full screen, Settings) and a folding controls card. Settings is a slide-over grouped like the Android app: Game (mode, start at, skip act end, debug keys), Time travel (transition styles, speed), Controls & camera (spindash, camera, fast-forward speed), Audio (soundtrack), Display (aspect, scale), Game data (replace / forget). All choices are remembered in localStorage, written into settings.ini at Play, and switched live while playing (`Module.tfReq` 100+ mode, 200-202 / 210-211 / 220-221 / 230-231, 20000+ pool, 30000+ width).
- Saves (`SData.bin`, `SGame.bin`) are copied to IndexedDB when the game rewrites them. `?list=1&pos=4` boots straight into a stage
  (StartingCategory/StartingScene), `?fps=1` shows an engine fps counter.
- Audio: `SDL_Init(SDL_INIT_EVERYTHING)` fails in the Emscripten build ("SDL not built with haptic support") before the audio subsystem is initialised, which left the
  web build silent (no music, no SFX). `InitRenderDevice` now initialises the audio subsystem on its own when that happens (`Drawing.cpp`); the browser runs the music sync
  (SDL audio via a ScriptProcessorNode on the main thread, so no threads and the lock is a no-op there). Headless Chrome log: `TF: music swap: ... seek=2.000 ms ... total=3.000 ms`
  (the page clock has ms resolution; wasm is slower than native, 3-5 ms for the whole music swap).
- Aspect ratio: the **Aspect** dropdown under the game sets the engine's screen width (always 240 lines): 4:3 (320), 16:10 (384), 16:9 (424),
  Wide 2.2:1 (530, the default and the `ScreenWidth` in `settings.web.ini`), 21:9 (560) or **Fit window** (the width that matches the browser window,
  320-640, and the page drops its 1100 px column). It is written into `settings.ini` at Play and changes **live** while playing
  (`Module.tfReq = 30000 + width` -> `TF_ResizeScreen` in `Drawing.cpp`: the canvas, the screen textures and the frame buffers are made again at the
  new width between two frames; objects that placed themselves when the scene started, such as a title card, keep their place until the next scene).
  **Scale**: Sharp fit (as big as fits, square pixels), Integer (whole device pixels per game pixel) or Smooth fit (bilinear). The page gives the canvas
  an exact CSS size with the game's aspect and centres it on black, so the picture is never stretched, whatever the window shape. Both are remembered;
  `?aspect=4:3|16:10|16:9|wide|21:9|fit|<width>` and `?scale=sharp|integer|smooth` set them from the URL.
- Special stage "stretched": not stretched, in the page or in the engine. The canvas CSS size has exactly the engine's aspect (measured: CSS scale
  x = y at every width), and the special stage is width-aware: the 3D floor steps by the same amount per pixel at any width and is centred on
  `SCREEN_CENTERX`, the UFOs / rings / Sonic are drawn with one uniform scale around `Screen.CenterX`, so the native build at 320 / 424 / 530 shows the
  same picture with more floor at the sides (round planets everywhere). What looks wide is the field of view: 530 shows 66% more width than the
  original 320 (2011's widescreen is 424), with the same focal length. Pick 4:3 or 16:9 in Aspect for the classic look.
- Recording: **Record** (or `R`) records the gameplay to a 60 fps WebM (`timeflash-YYYYMMDD-HHMMSS.webm`, downloaded at Stop) with the game
  sound, `web/tfrec.js`. The engine calls `Module.tfOnFrame()` right after every presented frame (`RetroEngine.cpp`); the page wraps the canvas in a
  WebCodecs `VideoFrame` stamped with the recorded frame count / 60, so every game frame is in the file once, at exact 1/60 s steps, even if the
  browser's frame rate jitters. The sound is copied from SDL's ScriptProcessorNode output (stamped by sample count) and encoded to Opus; VP9 (VP8 if
  not available) + Opus are muxed by webm-muxer 5.1.4 (MIT, loaded from jsDelivr with SRI only when recording starts). Without WebCodecs (or with
  `?rec=mediarecorder`) it falls back to `canvas.captureStream(60)` + MediaRecorder (real-time capture). Encoding is asynchronous and never drops
  frames. If the game itself runs below 60 fps (a slow machine) the video, which has the game's frames, is shorter than the sound, which is real
  time; the toast says so.
- `tools/wasm-test.js` is the headless-Chrome check (puppeteer, SwiftShader) used for verification (modes `aspect` and `record` among others).
- Credit: the idea follows the upstream web-build PR RSDKModding/RSDKv3-Decompilation#197 (some100); the code here was written for TimeFlash.

## Native builds (Linux / Windows)

`tools/package-native.sh [linux|windows|all]` (locally, or on a remote build host with `tools/remote.sh`) builds `dist/timeflash-linux-x86_64.tar.gz`
(ubuntu:22.04 container, SDL2/ogg/vorbis/theora bundled in `lib/`, rpath `$ORIGIN/lib`, `run.sh`) and
`dist/timeflash-windows-x64.zip` (mingw-w64 cross build, static single .exe; toolchain `engine/platforms/mingw-w64.cmake`,
platform file `engine/platforms/MinGW.cmake`). Linux needs docker; Windows needs mingw-w64, curl, cmake and zip. Both have DLC off, the software renderer, `settings.ini` with `GameMode=rings` and `DebugKeys=false`,
the mod, `README.txt`, the license files (`LICENSE.md`, `LICENSE-TimeFlash.txt`, `THIRD-PARTY-NOTICES.txt`) and no game data (users add their own `Data.rsdk`). `tools/native/verify.sh linux|container|wine` runs a package
under Xvfb with scripted swaps and screenshots (needs `game/Data.rsdk`, test only).

## Android app
`android/` is the app (package `dev.awkto.timeflash`, "Sonic CD TimeFlash", minSdk 26 / target 34, arm64-v8a + x86_64). It is SDL2 2.28.5
(`SDLActivity`) + this engine with the software renderer, like the web build; the Java shell has a
launcher with data import, gear settings and a portrait panel. **No game data in the APK**: the first start asks for your own `Data.rsdk` (system file
picker) and copies it into `Android/data/dev.awkto.timeflash/files/game/` once. That folder also holds `settings.ini`, the saves and `mods/TimeFlash`
(copied from the APK whenever the APK changes).

Build (on a dedicated build host or VM: `--setup` installs system packages): `tools/build-android.sh --setup` once (JDK 17,
cmdline-tools, SDK 34, build-tools 34, NDK 26.3, cmake 3.22), then `TF_KEYSTORE=... TF_KEYSTORE_PASS=... tools/build-android.sh` ->
`dist/timeflash-android-<versionName>.apk`. The script fetches SDL2 / ogg / vorbis / theora sources into `engine/dependencies/android/` and
SDL's Java glue into `android/app/src/main/java/org/libsdl/app/` (both gitignored, unmodified), stages `settings.ini` + the mod into
`android/app/src/main/assets/game/`, and refuses to build if any game data ended up there.
**Signing**: bring your own keystore. `TF_KEYSTORE` (path to a PKCS12 / JKS keystore), `TF_KEYSTORE_PASS`, `TF_KEY_ALIAS` (default
`timeflash`) and `TF_KEY_PASS` (default: the store password) are read by `android/app/build.gradle`, as environment variables or gradle
properties. Never commit a keystore (`*.jks` / `*.keystore` are in `android/.gitignore`). Without `TF_KEYSTORE` the APK is signed with the
debug key. An APK signed with a different key cannot update one signed with the release key (Android refuses it; uninstall first).

- **Look**: the menus are Sonic CD (2011)'s own: every sprite, font and picture is cut at runtime out of the player's `Data.rsdk`
  (`CdArt.java`: the RSDKv3 pack reader, a GIF decoder that keeps the palette indices, and the crop rectangles of the game's own scripts:
  `Menu/*.txt`, `Title/*.txt`, `Global/PauseMenu.txt`, `Secrets/StageSelect.txt`, `TitleCards/*.txt`, frames from `Data/Animations/*.ani`).
  The result is cached as PNG files in the app's files folder (`cdart/`), keyed by the data file's size and date and `CdArt.VERSION`, so a
  new `Data.rsdk` gets new art. Crop and transparency only, never recoloured. The game's bitmap fonts are cut into one-row atlases: the 2011
  menu font (white), the stage select font (blue, orange, cyan), the zone title card letters and the gradient heading letters. `Px.java`
  draws them at a whole number of screen pixels per art pixel with no filtering (sprites, bitmap text, picture windows, the 2011 menu
  backdrop: three half transparent panels turning, the Sonic picture twice at 50 %, `Menu/BGAnimation.txt`); `Menu.java` builds the screens
  (the heading bar, the slate menu buttons with a gear, cards, segmented rows, ON / OFF, pills). Before `Data.rsdk` is imported there is no
  art yet, so the import screen uses the plain kit (`Ui.java`).
- **Zone pictures** (`ZonePics.java`): the save slot and level select cards show the zone in a time period with frames of the player's own game.
  While a zone runs, `GameActivity` asks the engine for a frame every 2 s (`nativeCaptureRequest` / `nativeCaptureTake`: the finished frame
  buffer at the start of an engine step, only in a zone, not paused, no transition) and keeps the first one taken more than 9 s into each visit
  of a stage (past the title card) as `zonepics/<stage folder>.png`. A card frames it on Sonic (right of the HUD). A zone not played yet shows
  its time attack picture from the data.
- **Front screen** (`FrontActivity`, the launcher, native Android): without `Data.rsdk` the import screen first; then the menus' art is cut
  (a second or two, "Preparing the menus"), then:
  - **Title** (`TitleView`): the 2011 title from its scripts, drawn at the game's resolution and scaled up: the sky (0, 0, 96), the Little
    Planet bobbing, the cloud plane of `Title/Clouds.txt` (a plane at world y +720, above the camera: a ceiling closing in on the horizon,
    drawn row by row like mode 7, its texture coming towards you), the mountains from the horizon to the sea, the sea in 4 px strips that
    scroll faster further down, the wings, Sonic wagging his finger, the logo, "TOUCH TO START!". In portrait the horizon is half way down.
  - **Main menu**: Continue (the last slot played: its zone picture, zone, act, mode and No boss), then the game's own buttons Start game
    (save select), Stage select (the last slot's level select, for Free slots and finished games), Settings, Extras, Exit game.
  - **Save select**: 8 cards (picture of the zone in the slot's last period with the period's HUD sign and the act's title card gear, the
    slot gear, the zone name, the character and lives, the 7 time stones of the 2011 save select, the mode pill, No boss). Tap = pick, tap the
    picked one again = play (an empty one: new game). The bar: Play / New, Level (Free slots always, other modes once the game in the slot
    was finished), Mode (the new game screen for the slot's mode and rules), Delete (the game's "DELETE SAVED GAME?" with its YES / NO).
  - **New game**: Player select (Sonic; Tails once the game was finished, the 2011 save's own unlock `SaveRAM[36]`; the save keeps the
    character), the play mode (the time travel modes in one segmented row, the one-period modes as four chips with their period's picture,
    one fixed line describing the pick), Rules: Boss acts (on = act 3 played; off stores No boss). Start game: `new N <mode> [tails]`; Free picks its first act in the level select
    (`newlevel N free <folder> [tails]`).
  - **Level select**: the seven zones (time attack pictures), act 1-3 (title card gears; No boss locks act 3), the period (Past, Present,
    Good Future, Bad Future; act 3 only the futures), each with its picture; GO starts `level N <folder>` (or `newlevel` for a new Free game).
  - **Extras**: Opening (the original intro), Good / Bad ending (`video Good_Ending` / `video Bad_Ending`, enabled when the Steam release's
    `videos/*.ogv` are in the game folder), Level map (continues the last slot and opens the map once the zone runs), Staff credits, the
    original menus (Classic menus on, then they start from here).
  Back goes one screen back; on the title it leaves the app. "Restart game now" starts the same game again (a new game continues instead of
  starting over).
  **The engine never shows a menu of its own on Android**: `GameFiles.java` writes `[TimeFlash] NativeFront=true` and `NativeStart` (what this
  start is: `continue N`, `new N <mode> [tails]`, `level N <folder>`, `newlevel N <mode> <folder> [tails]`, `intro`, `video <name>`, or empty =
  the classic menus) into `settings.ini`, the engine starts exactly that (`TFFront.cpp`, see how-it-works.md) and quits where it would go back
  to its title (the pause menu's Exit, game over, the end of the credits, the intro going on, the end of a video). The game activity then
  closes and the front screen shows again with fresh slot cards. Slots are read and changed in Java by `SaveSlots.java` (the same files and
  rules as the engine; `tests/check_native.sh` checks that both read the same). Every start also writes `GameMode`, `TransitionStyle`,
  `StartStage` (always `Title`), `ScreenWidth` and the settings page values (`TransitionSpeed`, `Soundtrack`, `OriginalControls`,
  `FullScreen`, ...) (in-game volumes / language carry over).
- **Pause screen** (`PauseOverlay.java`): while the game's own pause menu is open in a zone, the app shows its own pause screen in place of
  the controls (portrait) or on the left half (landscape), polled 10 times a second (`nativePauseInfo`, `TF_PauseState`): the PAUSE heading,
  zone, act (title card gear) and period, the 7 time stones, the Past's machine (`Transporter_Destroyed`) and the Metal Sonic hologram
  (`MetalSonic_Destroyed`) with their sprites, then Resume / Restart / Exit (picked in the game's own menu, `nativePauseSelect` ->
  `TF_PauseSelect`: the button is set and confirmed as A would), Level map, Options and Spin dash (switched live), with the game's tiny Sonic
  as the cursor. The engine's own status card (`TFPause.cpp`) is switched off on Android (`nativeSetPausePanel(0)`); desktop and web keep it.
- **Screen**: portrait by default and fixed: the game is **320x240 (4:3)** on top, the controls below. 4:3 rather than 424x240 because in portrait
  the width is the limit: 320 px across a 1080 px phone is a 3.4x scale, against 2.5x at 424, so sprites are a third bigger and the controls
  still get more than half the screen. Landscape (setting) uses 424x240, pillarboxed, controls overlaid.
  Scaling is the engine's sharp bilinear (`ScalingMode=2`). VSync is off and the engine keeps a 60 Hz schedule itself with a 1 ms sleep, so 90/120 Hz
  phones do not run the game fast (`RetroEngine.cpp`, Android branch).
- **Buttons** (one table, `android/menus/src/main/assets/tf_controls_layout.json` `actions`: jump | past | present | future | start | none).
  The gamepad uses the same face buttons as the screen; **A is the only jump** (see Play modes: in Modern / Free / Rings B, X and Y never jump):

  | On screen | Label | Action | Gamepad | Keyboard |
  |---|---|---|---|---|
  | d-pad | | move | d-pad / left stick | arrows |
  | A | JUMP | jump | A | Z, X, C |
  | X | PAST | Past (Free) / one back (Rings) / arm back (Modern) | X (`PadPast=2`) | A |
  | Y | PRESENT | Present (Free), unused in Rings / Modern | Y (`PadPresent=3`) | S |
  | B | FUTURE | Future: the Bad one first, again = the other Future (Free) / one forward (Rings) / arm forward (Modern); in the menus also back (button B) | B (`PadFuture=1`) | D |
  | Start | START | pause | Start | Enter |
  | gear | | settings | Select | Back |
  | map | | level map: pauses the game, all four periods; X / Back returns | | M (web) |
  | >> (top right) | | fast-forward while held, `FastForwardSpeed` (Settings > Game, default 4x) | RT / R2 | Tab |

  Multitouch, slide between face buttons, 8-way d-pad, haptics (setting). The held actions go to the engine as a bitmask
  (`GameActivity.nativeSetTouchPad` -> `engine/RSDKv3/TFAndroid.cpp`, `TF_TOUCH_*`), merged into `ProcessInput` with the keyboard / gamepad state
  (so pressing anything on the pad also counts as "press any button"). Only the presentation stage list (title, menus) treats the on-screen B
  as button B. The settings page has the button help.
  The face buttons follow the play mode (#58; `TouchControlsView.applyControlMode`, which polls `GameActivity.nativeControlMode` = `tfGameMode`,
  + 16 in the presentation stage list, 4 times a second): Free shows the table above; Rings and Modern show X = BACK and B = AHEAD and no Y;
  Classic and debug show only A (the time posts travel); the menus show A = OK and B = BACK.
  A layout pass (`TouchControlsView.layoutFaces`) re-centres whatever face buttons are left: they keep their diamond places relative to each
  other and the middle of the group is the middle of the diamond; a single button left (JUMP in Classic, Original and the one-period
  modes) sits right in the middle and is 1.3x as big. Portrait and landscape alike.
- **Gamepads**: SDL2's Android controller support (`SDLControllerManager` -> `SDL_CONTROLLERDEVICEADDED` -> `ControllerInit` in `Input.cpp`, SDL
  generates a mapping for any Android gamepad), so the `[Controller 1]` and `PadPast/PadFuture/PadTravel` settings apply as on PC. On-screen
  controls: **Auto** (default) hides them while a gamepad is connected (`InputManager` device listener), **Always on**, **Off**; the gear stays.
- **Settings** (`SettingsActivity`: the main menu's Settings, the gear in game, gamepad Select, the Back key in game, the pause screen's
  Options), in the same look under the game's OPTIONS heading: **Sound** (soundtrack with the game's JP / US buttons and DJ Eggman, jump
  sound, jump volume 100 / 50 / 20 on the game's volume bar with its - / + buttons), **Game** (spin dash: the game's own Sega CD / Sonic 2
  icons, "ORIGINAL" / "GENESIS" and Sonic's real Jumping / Spin Dash animations; camera Sonic CD / Mania and zoom; fast-forward 2x-6x; skip
  act end), **Time travel** (the ten transitions as live previews, `TransitionPreview.java`: the engine's own masks from `TFTransition.cpp`
  ported line by line (hash, value noise, Bayer matrix, 16 px tiles, thresholds, easing, frame counts, the wind tiles' flight, the warp strip's
  Time Warp cells) on a 320 x 240 screen, from a Past frame to the Good Future of the same act of the player's own captures (before any:
  the Little Planet of a bad future to a good one); tick one or several for a random pool; speed normal / slow / slower), **Classic menus**
  (not in game: the switch and their play mode), **Screen** (orientation, full screen), **Controls** (on-screen controls, landscape opacity,
  haptics, button guide), **Data** (Data.rsdk, re-import, the game folder, quit game). Live mode of the transitions is not in the menu (it
  stays a settings.ini / web switch). In game the Time travel section is left out when the slot's mode never uses a transition (the one-period
  modes, and Original, which plays the warp cutscene); Classic keeps it, its time post warps use the transition.
  Every control changes in place when it is tapped (frames, sprites, hint lines; the page is built once and never rebuilt for a pick,
  so nothing flickers), the same on the front screen and the pause screen. Every value is stored at once and applied live when you return to the game (`nativeSetGameMode` /
  `nativeSetTransitionPool` / `nativeSetTransitionSpeed` / `nativeSetSpindash` / `nativeSetSoundtrack` / ..., queued in atomics and
  applied on the engine thread at the next frame; also written into settings.ini at every start), orientation on the next start ("Restart
  game now"), **Full screen** (default on: immersive; off: the system bars stay; `[Window] FullScreen` at start, switched live with
  `SDLActivity.setWindowStyle`). Opening it pauses the game (the engine's focus pause). "Quit game" ends the game and goes back to the front screen.
- **Emulator note**: with `-gpu swiftshader_indirect` the emulator's host process sometimes exits silently on the first render of the
  new screens (a blurred text shadow on the logo did it every time and was removed; after that it was intermittent and no single view
  caused it in a bisect). `-gpu guest` never did, through import, the title, settings, landscape and the game; use it for UI tests.
- The scripts see a **standard (PC) device** (`TF_ANDROID_STANDARD`, `RetroEngine.hpp`: `Engine.DeviceType` standard, platform id Windows,
  `Platform=0`), so the menus are the PC ones and the game draws no touch pad of its own; this is the setup the native and web builds are tested with.
  The game runs in its own process (`:game`) that ends when the game quits, so each start is a fresh engine.
- `DebugKeys=false`, `DevMenu=false`, `StartStage=Title`, `NativeFront=true`. Videos: theora is built in; if the data has no
  video files the engine skips them.
