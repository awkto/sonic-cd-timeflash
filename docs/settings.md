# Settings

All TimeFlash options live in the `[TimeFlash]` section of `settings.ini` (next to the program on Linux / Windows, inside the web
build's virtual file system, in the app's game folder on Android). Each one can also be overridden by an environment variable,
which wins over the ini file. The web page and the Android app write the values you pick into `settings.ini` before the game starts
and change most of them live while you play.

Shipped defaults are the same in the three ini files (`tools/native/settings.native.ini` for the Linux / Windows packages,
`web/settings.web.ini`, and the Android values staged by `tools/build-android.sh`) unless the table says otherwise.
`tools/settings.dev.ini` is the developer configuration used by `tools/setup.sh` (dev menu on, debug keys on, quick start into R11A).
The ini files carry a comment above every key, so editing them by hand is fine.

How each feature works is in [how-it-works.md](how-it-works.md).

## Play mode and buttons

| Key | Values (shipped default first) | Env | Notes |
|---|---|---|---|
| `GameMode` | `rings`, `free`, `modern`, `classic`, `debug` | `RSDK_TF_GAMEMODE` | F5 / Shift+F5 in game (web: 5) cycles classic, modern, free, rings |
| `DebugKeys` | native / Android `false`, web `true`, dev `true` | `RSDK_TF_DEBUGKEYS` | F1-F4 (web 1-4) jump to Present / Past / Good Future / Bad Future in any mode |
| `RingCost` | `10` | `RSDK_TF_RINGCOST` | rings per travel in Rings mode |
| `ModernRunFrames` | `90` | `RSDK_TF_MODERNRUN` | frames of top-speed running after arming a warp in Modern mode (vanilla posts: 204) |
| `RingsFutureChoice` | `vanilla`, `good`, `toggle` | `RSDK_TF_RINGSFUTURE` | Rings mode, Present -> Future: the vanilla Good / Bad rule, always Good, or Good with B switching (ini only) |
| `KeyPast` / `KeyPresent` / `KeyFuture` | `4` (A) / `22` (S) / `7` (D) | | keyboard, SDL scancodes, `-1` = none |
| `PadPast` / `PadPresent` / `PadFuture` | `2` (X) / `3` (Y) / `1` (B) | | gamepad, SDL controller buttons, `-1` = none |

In Modern, Free and Rings a key or pad button used as a TimeFlash button does not also press its game button, so on a gamepad only
A jumps. Settings files from 0.1 (`KeyTravel` / `PadTravel`) are migrated on start.

## Classic mode (time posts)

| Key | Default | Env | Notes |
|---|---|---|---|
| `RunFrames` | `204` (vanilla) | `RSDK_TF_RUNFRAMES` | frames of running at speed after a time post before the warp fires |
| `DashOnly` | `false` | `RSDK_TF_DASHONLY` | only a peel-out or spindash run starts the charge (idea from Sonic CD Restored) |
| `WarpTransition` | `true` | `RSDK_TF_WARPTRANS` | play the visual transition on time post warps; `false` = instant |

## Transitions

| Key | Values (shipped default first) | Env | Notes |
|---|---|---|---|
| `TransitionStyle` | `tiles` | `RSDK_TRANS_STYLE` | `instant`, `tiles`, `anchored`, `sweep`, `wind`, `rip`, `warpstrip`, `radial`, `dither`, `blinds`; a comma list = a random one of them per travel (never the same twice in a row); `random` = any except `instant`. F6 / Shift+F6 (web 9) cycles |
| `TransitionSpeed` | `slow` (1.33 s), `normal` (0.67 s), `slower` (2 s) | `RSDK_TRANS_SPEED` | |
| `TransitionFrames` | `40` | `RSDK_TRANS_FRAMES` | length of `normal`; `slow` is x2, `slower` x3 |
| `TransitionLive` | `true` | `RSDK_TRANS_LIVE` | the old period keeps rendering during the transition; `false` = a frozen frame. F7 (web 0) toggles |
| `TransitionRipDir` | `motion`, `reverse`, `ltr`, `rtl` | `RSDK_TRANS_RIPDIR` | direction of `sweep`, `wind`, `rip`, `warpstrip`: `motion` = against Sonic's travel, so the new period comes from in front of him |
| `WarpStripSound` | `true` | `RSDK_WARPSTRIP_SOUND` | `warpstrip` plays a short fading slice of the original time warp sound from your data |

## Continuity

| Key | Values (default first) | Env | Notes |
|---|---|---|---|
| `MusicSync` | `crossfade`, `seek`, `restart` | `RSDK_MUSIC_SYNC` | the new period's track continues at the same position (`seek`), with a blend (`crossfade`), or starts over (`restart`, vanilla) |
| `MusicFadeMs` | `300` | `RSDK_MUSIC_FADE_MS` | crossfade length |
| `ObjectContinuity` | `world`, `period`, `off` | `RSDK_OBJ_CONT` | `period`: each period stays as you left it; `world`: also, rings / monitors taken in one period are gone at the same place in the others; `off`: vanilla |

## Camera, zoom, speed

| Key | Values (shipped default first) | Env | Notes |
|---|---|---|---|
| `CameraStyle` | `classic`, `mania` | `RSDK_TF_CAMERA` | Sonic CD's camera or Sonic Mania's vertical follow |
| `CameraOffsetY` | `0` (-64..64) | `RSDK_TF_CAMERA_OFFSETY` | `mania` only: pixels Sonic sits below the focus row (ini only) |
| `Zoom` | `0`, `1`, `2` | `RSDK_TF_ZOOM` | zone stages only: the game's view, 1.25x, 1.5x more of the level |
| `KeyZoom` | `25` (V) | | cycles the zoom live, Shift goes back; `-1` = none |
| `FastForwardSpeed` | `4`, `2`, `3`, `6` (2-8 accepted) | `RSDK_TF_FFSPEED` | engine frames per shown frame while fast-forward is held |
| `KeyFastForward` | `43` (Tab) | | hold to fast-forward |
| `PadFastForward` | `-2` (right trigger) | | `-3` left trigger, `-1` none, or an SDL controller button |
| `SkipActEnd` | `true`, `false` | `RSDK_TF_SKIPACTEND` | Start skips the sign post, boss capsule and results tally (same score and 1-ups) |

## Start

| Key | Values (shipped default first) | Env | Notes |
|---|---|---|---|
| `StartStage` | `Title` (dev: `R11A`) | | `Title` = the TimeFlash title with 8 save slots; a stage folder (`R11A`, `R12A`, `R31A`, ...) = quick play straight into that stage, no save slot (the web page's Start at). Only used while `[Dev] StartingCategory` / `StartingScene` are 0 |
| `NativeFront` | `false` (Android: `true`) | `RSDK_TF_NATIVEFRONT` | the platform draws the title and the save slots (the Android app): the engine never shows its own front end and quits where it would go back to it |
| `NativeStart` | empty | `RSDK_TF_NATIVESTART` | with `NativeFront`: `continue N`, `new N <mode>`, `level N <stage>`, `newlevel N <mode> <stage>`, `nosave <mode> [stage]` (a game that is never saved), `intro`, or empty (the classic menus with `ClassicMenus=true`); written by the app at every start |
| `NativePlayer` | `0` | | with `NativeFront`: a new game's character, `0` Sonic, `1` Tails (new slots and `nosave`) |
| `AppMenu` | `false` | | an app that embeds the engine handles pausing and the end of a run itself (the `TF_Embed*` hooks, see platforms.md, Embedding the engine); without those hooks it does nothing |
| `ClassicMenus` | `false` | `RSDK_TF_CLASSICMENUS` | boot into the original Sega logo, title and menus instead of the TimeFlash front end |

## Legacy keys

`Mode=debug|gameplay|both` (env `RSDK_TF_MODE`) is read when there is no `GameMode` (gameplay = classic with the debug keys off,
both = classic, debug = debug), and `DebugSwap` (env `RSDK_DEBUG_SWAP`) when there is no `DebugKeys`. Precedence:
`RSDK_TF_GAMEMODE` > `RSDK_TF_MODE` > ini `GameMode` > ini `Mode`; for the keys `RSDK_TF_DEBUGKEYS` > (legacy gameplay forces them
off) > `RSDK_DEBUG_SWAP` > ini `DebugKeys` > ini `DebugSwap`.

## Game options TimeFlash sets

| Key | Values (shipped default first) | Env | Notes |
|---|---|---|---|
| `[Game] OriginalControls` | `0` Modern (Sonic 2 style spindash), `1` Classic (Sega CD style), `-1` the save decides | | also picks the matching Super Peel Out; live on the web and Android |
| `[Game] Soundtrack` | `jp` (JP/EU), `us`, `save` | `RSDK_SOUNDTRACK` | live switch keeps the stage music going in the other version |
| `JumpSound` | `cd`, `classic`, `hybrid` | `RSDK_TF_JUMPSOUND` | Sonic CD's own jump, or TimeFlash's own synthesized "Sonic 3 style" (`classic`) or `hybrid` jump; live on the web and Android |
| `[Window] ScreenWidth` | `530` (native, web), Android `320` portrait / `424` landscape | | 240 lines high; the web page's Aspect setting writes it |

The rest of `settings.ini` (`[Dev]`, `[Game]`, `[Window]`, `[Audio]`, `[Keyboard 1]`, `[Controller 1]`) is the RSDKv3
decompilation's own and documented in the file.

## Web page URL options

The web page remembers every choice in the browser. These URL parameters set them too: `?mode=rings|free|modern|classic|debug`,
`?debugkeys=0|1`, `?camera=classic|mania`, `?jump=cd|classic|hybrid`, `?zoom=0|1|2`, `?ff=<speed>`, `?skipend=0|1`, `?warpsound=0|1`, `?classicmenus=0|1`,
`?aspect=4:3|16:10|16:9|wide|21:9|fit|<width>`, `?scale=sharp|integer|smooth`, `?fps=1` (frame counter), `?list=1&pos=N`
(boot straight into a stage by stage list position).

## Developer and test variables

The test harness variables (`RSDK_TURBO`, `RSDK_INPUT`, `RSDK_TRACE`, `RSDK_SHOT_FRAMES`, ...) and the debug switches
(`RSDK_SWAP_RELOAD`, `RSDK_SFX_LOG`, `RSDK_AUDIO_DUMP`, ...) are listed in [testing.md](testing.md). `RSDK_UI_SCALE` overrides the
scale of the front end UI layer.
