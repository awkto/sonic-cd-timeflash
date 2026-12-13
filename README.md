# Sonic CD TimeFlash

Instant time travel for Sonic CD (2011). Switch between the Past, Present, Good Future and Bad Future of a level at any moment and
keep running: you stay where you are, with your speed, rings and power-ups, and the new time period takes over the screen with a
short transition instead of the Time Warp cutscene. TimeFlash is an unofficial, non-commercial fan mod built on the
[RSDKv3 decompilation](https://github.com/RSDKModding/RSDKv3-Decompilation). It runs in the browser, on Android, Linux and Windows.

<!-- gameplay clip: TODO -->

> **You need your own copy of the game.** TimeFlash requires the `Data.rsdk` file from a legally obtained copy of
> Sonic CD (2011). No game data is included in this repository or in any download, and none will be provided, so please do not
> ask for it. Sonic CD is © SEGA. This project is not affiliated with or endorsed by SEGA; Sonic the Hedgehog and Sonic CD are
> trademarks of SEGA.

`Data.rsdk` is in the install folder of the Steam (PC) release of Sonic CD, or in the Android / iOS release. The RSDK Modding
[datapack guide](https://rsdkmodding.com/Guides/Games/SonicCD/Datapack/) explains where to find it.

The ending videos are separate files: the Steam release has them in `videos/` (`Good_Ending.ogv`, `Bad_Ending.ogv`). Put
that `videos` folder next to `Data.rsdk` (desktop builds) and the ending plays it before the staff credits. Without them
the game goes straight to the credits after Metallic Madness 3.

## Play in the browser

**https://awkto.github.io/sonic-cd-timeflash/**

Choose your `Data.rsdk` (or drop it on the page) once. The file is checked and kept in your browser's storage; it is never
uploaded anywhere. "Forget stored Data.rsdk" in Settings removes it again. Saves are kept in the browser too.

## Downloads

Builds for every version are on the [Releases page](https://github.com/awkto/sonic-cd-timeflash/releases). None of them contain
game data; each one needs your `Data.rsdk`:

| Download | Where `Data.rsdk` goes |
|---|---|
| Android APK (`timeflash-android-<version>.apk`, Android 8 or newer) | Install the APK. On the first start the app asks for your `Data.rsdk` with the system file picker and copies it into its own folder (`Android/data/dev.awkto.timeflash/files/game/`); then, and on every start after that, it opens on its save slot screen. Settings > Data can import it again. |
| Linux (`timeflash-linux-x86_64.tar.gz`, glibc 2.35+: Ubuntu 22.04, Debian 12, Fedora, Arch, ...) | Unpack, copy `Data.rsdk` into the `timeflash-linux-x86_64` folder next to `RSDKv3`, start `./run.sh`. SDL2 and the codec libraries are bundled. |
| Windows (`timeflash-windows-x64.zip`, Windows 10 / 11) | Unpack, copy `Data.rsdk` into the folder next to `RSDKv3.exe`, double-click `RSDKv3.exe`. It is not code-signed, so SmartScreen may warn: More info > Run anyway. |
| Web (`timeflash-web.tar.gz`) | The same page as above, to host yourself as plain static files. The page asks for `Data.rsdk` in the browser. |

## Features

**Play modes** (picked on the title screen or in Settings; F5 cycles them in game):

- **Rings**: each trip costs 10 rings. One button goes one period back (Future to Present, Present to Past), another one period
  forward. Going from the Present to the future keeps the game's rule: you reach the Good Future only if you destroyed the robot
  generator in the Past. With too few rings, or at a moment where travel is not possible, you hear the "tired" sound and nothing
  is paid. Time posts are just scenery. This is the default.
- **Free**: Past, Present and Future buttons, any time, no cost. The Future button gives the Bad Future first; pressed again in a
  future, it switches between the Bad and Good Future.
- **Modern**: every time post you touch is worth one trip, in either direction (the posts show TIME instead of PAST / FUTURE). Arm a
  trip back or forward, then run at top speed for 1.5 seconds and it fires; the same button cancels it.
- **Classic**: the original rules. Hit a Past or Future post and keep running at top speed. The warp then happens in place, without
  the cutscene and the reload.
- **Good Future / Past / Present / Bad Future** (one period only): every act is played in that one period and an act end goes on in the
  same period. No time travel at all, the posts are scenery. See [docs/settings.md](docs/settings.md#single-period-modes-one-time-period-only).
- **Original**: the unmodified game. The same time posts, then the Time Warp cutscene and the new period's stage loaded from the
  start, as in Sonic CD itself.

**Rules** (per save slot, any mode): *No boss* skips act 3 of every zone (act 2 leads on to the next zone, the ending follows Metallic
Madness 2; the Android menus show it as the switch *Boss acts*, off = act 3 skipped, and the pill NO ACT 3) and *Sidekick flight assist off* keeps Tails on the ground. See [docs/settings.md](docs/settings.md#rules-no-boss-sidekick-flight-assist-off).

Act 3 of each zone exists only as a Good and a Bad Future: there, Free mode switches between the two and the other modes do not travel.

**What carries over.** Position, speed, rings, the stage timer, shields, invincibility and speed shoes. Rings and item boxes you have
already collected are also gone at the same place in the other periods, so you cannot farm them. Each period stays as you left it,
the music continues at the same point in the other period's track, and where the new period has a wall where you are standing you
are moved to the nearest safe spot (or, if there is none, the trip is refused).

**Transitions.** Ten styles: `tiles` (16x16 tiles flip, nearest Sonic first), `anchored` (like tiles, but fixed to the map, so the old
period stays behind as you run), `sweep`, `wind`, `rip` (a torn-paper edge), `warpstrip` (a strip of the original Time Warp
background, drawn from your own data, with its sound), `radial`, `dither`, `blinds` and `instant` (a hard cut). Tick several and each
trip picks one of them at random; the default is tiles. Speed: slow (default), normal or slower. During a
transition the old period keeps animating underneath, or can be frozen.

**More.**

- Its own title screen with **8 save slots** (continue, new game, load, change mode, delete). Each slot remembers its play mode. The original
  Sega intro and menus are still in Extras. On Android the menus look like Sonic CD's own (see [Android menus](#android-menus)).
- **Level map** (web and Android): the whole act in all four periods, drawn from your data, with rings, item boxes, enemies, time
  posts and the Past machines marked. The game pauses while it is open.
- **Pause status**: the pause screen shows the zone and act, the time period, whether this act's Past machine and Metal Sonic
  hologram are destroyed, and the time stones collected.
- **Zoom out**: Default, Zoom 1 (1.25x more of the level) or Zoom 2 (1.5x), switchable while playing, in the zones only.
- **Camera style**: Sonic CD's camera, or Sonic Mania's looser vertical follow.
- **Fast-forward** while held (2x, 3x, 4x or 6x); the game plays exactly as at normal speed, the music keeps its tempo.
- **Skip the act end**: press Start during the sign post, the boss capsule or the results to get the same score straight away.
- **Recording** on the web: a 60 fps WebM video with sound, downloaded when you stop.
- Game options: spindash style (Sonic 2 style or the Sega CD original, which also picks the matching Super Peel Out) and the
  JP/EU or US soundtrack, both switchable live.
- **Jump sound**: Sonic CD's own jump, or one of TimeFlash's own synthesized jumps (Sonic 3 style, Hybrid), switchable live, and a
  **jump volume** (full, 70% or 50%) for whichever one you pick.
- Web: aspect ratio from 4:3 to 21:9 or fit-to-window, and sharp, integer or smooth scaling. Android: portrait (game on top,
  controls below) or landscape, gamepad support, haptics.

## Android menus

The Android app's menus are made from Sonic CD's own art, the way the 2011 game's menus look: every sprite, letter and picture is cut
**on your phone, from your own `Data.rsdk`**, when the app first starts (and again if you import another one). Nothing of the game is in
the app or in this repository. The screens:

- **Title**: the 2011 title screen (sky, the Little Planet, the cloud ceiling, the sea, the winged emblem with Sonic). Touch to start.
- **Main menu**: Continue (the last slot, with its zone, act, mode and rules), Start game, Stage select, Settings, Extras, Exit, on the
  2011 menus' turning backdrop.
- **Save select**: 8 slot cards with a picture of the zone in the period you were in, the act, the character and lives, the 7 time stones,
  the play mode and No boss. Tap a slot to pick it, tap again to play; the bar below has Play / New, Level, Mode (mode and rules) and Delete.
- **New game**: Sonic or Tails (Tails once the game was finished), the play mode (Rings, Free, Modern, Classic, Original in one row, or one
  period only: Good Future, Past, Present, Bad Future), with one line on what it does, and No boss.
- **Level select**: the seven zones, the act and the time period, each with its picture (act 3 only in the futures; No boss leaves act 3 out).
- **Options**: soundtrack (JP / US), jump sound and its volume, spin dash (with Sonic's real animations), camera and zoom, fast-forward,
  skip act end, the ten transitions as live previews of the real effect (tick several for a random one each time) and their speed, then
  screen, controls and data.
- **Pause**: in a zone the pause screen shows the zone, act and period, the time stones, whether this act's machine in the Past and the
  Metal Sonic hologram are destroyed, and Resume, Restart, Level map, Options, Spin dash and Exit.
- **Extras**: the opening, the endings (when you copy the Steam release's `videos` folder into the game folder), the level map and the credits,
  and the original Sega title and menus.

The zone pictures are frames of **your own game**: the app keeps one frame of each act and period the first time you play it there. Until
then a card shows the zone's time attack picture from your data.

## Controls

| Action | Keyboard (desktop, web) | Gamepad | Android touch |
|---|---|---|---|
| Move, look up / duck | Arrow keys | D-pad / left stick | D-pad |
| Jump | Z, X or C | A | A (JUMP) |
| Past / one back / arm back | A | X | X (PAST; BACK in Rings, Modern) |
| Present (Free mode) | S | Y | Y (PRESENT; Free only) |
| Future / one forward / arm forward | D | B | B (FUTURE; AHEAD in Rings, Modern) |
| Start, pause, skip the act end | Enter | Start | START |
| Fast-forward (hold) | Tab | Right trigger | `>>` button |
| Zoom out | V (Shift+V back) | | Magnifier button |
| Level map | M (web) | | Map button |
| Next play mode | F5 (web: 5) | | Settings |
| Next transition | F6 (web: 9), Shift = previous | | Settings |
| Live / frozen transition | F7 (web: 0) | | |
| Record video | R (web) | | |
| Debug keys: Present / Past / Good Future / Bad Future | F1-F4 (web: 1-4), when Debug keys is on | | |
| Settings | | Select (Android) | Gear button |

Moves: hold down + jump for the Spin Dash, hold up + jump for the Super Peel Out. In the Rings, Free and Modern modes only A
jumps on a gamepad (X, Y and B are the time travel buttons); in the Classic and Original modes and the menus the original mapping applies. All keys
can be changed in `settings.ini` (see [docs/settings.md](docs/settings.md)). On the desktop builds Esc opens the dev menu.

## Build from source

You need your own `Data.rsdk` only to run what you build, not to build it.

- **Linux (development build):** `tools/setup.sh /path/to/Data.rsdk` installs the build packages (Debian / Ubuntu, with apt),
  builds the engine into `engine/build/` and prepares a runnable `game/` folder (gitignored). `tools/run.sh` starts it headless
  for a smoke test; see [docs/testing.md](docs/testing.md).
- **Linux and Windows packages:** `tools/package-native.sh [linux|windows|all]` builds the release packages into `dist/` (Linux in an
  Ubuntu 22.04 container with docker; Windows cross-compiled with mingw-w64).
- **Web:** `tools/build-wasm.sh` builds the WebAssembly version into `dist/web/` (Emscripten 3.1.74, installed on demand if it is
  not on the PATH). Serve that folder with any static web server, e.g. `python3 -m http.server -d dist/web`.
- **Android:** `tools/build-android.sh --setup` once (JDK 17, Android SDK 34, NDK 26.3; best on a dedicated build machine or VM),
  then `TF_KEYSTORE=/path/to/your.jks TF_KEYSTORE_PASS=... TF_KEY_ALIAS=... tools/build-android.sh`. Use your own keystore; without
  one the APK is signed with the debug key. The APK lands in `dist/`.

**Any build you share must be non-commercial and built with the Plus DLC code disabled (`-DRETRO_DISABLE_PLUS=ON`)**, as the
decompilation license requires, and must not contain game data. `package-native.sh`, `build-wasm.sh`, `build-android.sh` and the
GitHub Actions workflows all do this. Details for every platform and the release process are in [docs/platforms.md](docs/platforms.md).

## Documentation

- [docs/how-it-works.md](docs/how-it-works.md): the swap, per-period snapshots, spawn safety, music and object continuity, the play
  modes, transitions, camera, zoom, fast-forward, front end and level map, in detail.
- [docs/settings.md](docs/settings.md): every `settings.ini` key, environment variable and web URL option.
- [docs/testing.md](docs/testing.md): the deterministic test harness and the regression tests.
- [docs/platforms.md](docs/platforms.md): the web, Linux / Windows and Android builds, CI and releases.
- RetroScript, the script language of the mod: the RetroScript Handbook in
  [RSDKv3-Script-Decompilation](https://github.com/RSDKModding/RSDKv3-Script-Decompilation) and the
  [RSDK Modding Wiki](https://github.com/RSDKModding/RSDK-Modding-Wiki/tree/master/docs/RSDKv3/RetroScript).

## Credits and license

TimeFlash stands on the work of others: SEGA and Christian "Taxman" Whitehead (Sonic CD 2011 and the Retro Engine),
Rubberduckycooly and st×tic (the RSDKv3 decompilation), RSDKModding (the script decompilation and the RetroScript documentation),
and TheStoneBanana, whose Sonic CD Restored and Time Travel Overhaul inspired the Classic mode warp rules. The full list, including
the libraries and the font, is in [NOTICE.md](NOTICE.md).

The repository has several licenses:

- TimeFlash's own code and documentation: MIT, see [LICENSE](LICENSE) (the scope is listed at the top of that file).
- `engine/`: the RSDKv3/v4 decompilation license, see [engine/LICENSE.md](engine/LICENSE.md) (non-commercial use only).
- `mod/TimeFlash/Data/Scripts/`: Sonic CD game scripts, © SEGA, **not** under the MIT license; see
  [the notice in that folder](mod/TimeFlash/Data/Scripts/README.md).
- Third-party libraries and the Inter font: their own licenses, collected in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

## Issues

Bug reports and ideas are welcome in [GitHub Issues](https://github.com/awkto/sonic-cd-timeflash/issues). Please do not attach or
link game data.
