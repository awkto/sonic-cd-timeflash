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
| `GameMode` | `rings`, `free`, `modern`, `classic`, `future`, `past`, `present`, `badfuture`, `original` (`debug`) | `RSDK_TF_GAMEMODE` | F5 / Shift+F5 in game (web: 5) cycles the modes. `future` / `past` / `present` / `badfuture`: one period only, see below |
| `DebugKeys` | native / Android `false`, web `true`, dev `true` | `RSDK_TF_DEBUGKEYS` | F1-F4 (web 1-4) jump to Present / Past / Good Future / Bad Future in any mode |
| `RingCost` | `10` | `RSDK_TF_RINGCOST` | rings per travel in Rings mode |
| `ModernRunFrames` | `90` | `RSDK_TF_MODERNRUN` | frames of top-speed running after arming a warp in Modern mode (vanilla posts: 204) |
| `RingsFutureChoice` | `vanilla`, `good`, `toggle` | `RSDK_TF_RINGSFUTURE` | Rings mode, Present -> Future: the vanilla Good / Bad rule, always Good, or Good with B switching (ini only) |
| `KeyPast` / `KeyPresent` / `KeyFuture` | `4` (A) / `22` (S) / `7` (D) | | keyboard, SDL scancodes, `-1` = none |
| `PadPast` / `PadPresent` / `PadFuture` | `2` (X) / `3` (Y) / `1` (B) | | gamepad, SDL controller buttons, `-1` = none |

In Modern, Free and Rings a key or pad button used as a TimeFlash button does not also press its game button, so on a gamepad only
A jumps. Settings files from 0.1 (`KeyTravel` / `PadTravel`) are migrated on start.

## Single-period modes (one time period only)

`GameMode=future|past|present|badfuture` (#74, #79): four separate modes, one per period, so that a save slot carries the choice in its own `Mode=`
key. Every act is played in that one period and there is no time travel at all: the time posts are scenery, there are no travel buttons and
the debug keys do nothing.

| `GameMode` (engine id) | Plays | Acts 1 and 2 | Act 3 |
|---|---|---|---|
| `future` (5), also `goodfuture`, `good` | Good Future only | R*1C, R*2C | the Good Future (R*3C) |
| `past` (6) | Past only | R*1B, R*2B | the one the game chose (see below) |
| `present` (7) | Present only | R*1A, R*2A | the one the game chose |
| `badfuture` (8), also `bad` | Bad Future only | R*1D, R*2D | the Bad Future (R*3D) |

`future` is the name the beta used for the Good Future, so beta saves (`Mode=future`) load unchanged. Act 3 of a zone exists only as a Good and a
Bad Future. The Good and the Bad Future modes play theirs; Past and Present have none of their own, so they keep the game's own choice: the Good
one only when both machines of the zone were destroyed, otherwise the Bad one (a Present game never destroys a machine, so it always gets the
Bad one).

Credits ("Good Future" per zone, shown on the slot cards, and the good ending):
- Good Future mode: finishing act 1 or 2 earns the zone's credit (the Past machine is never there to destroy); act 3 is the Good one.
- Past mode: the usual way, by destroying the Past machine; nothing else changes (Transporter script, results, Good_Future_List).
- Present and Bad Future modes earn none (no machine, no Good Future). The good ending still comes from the seven time stones.

The save keeps the normal position (the Present stage of the act that is next), so a slot switched to another mode later continues in
that act's Present, and a slot switched to one of these modes continues in that act's period. A level select (`level N R12A`, from any period's
name) opens the act in the period played. Script globals: `TimeFlash.GameMode` (5-8) and `TimeFlash.Period` (-1, or 0 Present, 1 Past, 2 Good
Future, 3 Bad Future). In the app: mode ids `future`, `past`, `present`, `badfuture` (titles Good Future, Past, Present, Bad Future); F5 does not cycle them.

## Rules (No boss, Sidekick flight assist off)

Two play rules that combine with every play mode. They belong to the save slot: a new game takes the values below, writes them to the slot
(`[SlotN] NoBoss=1` / `NoFlightAssist=1` in `TimeFlashSaves.ini`, `RSDK_SLOT_DUMP=1` prints them as `noboss=` / `noflightassist=`) and the slot keeps them
until the app (Rules on the slot menu) or the file changes them. Quick play (no slot) and a new game use `settings.ini`. The engine pushes them as the
script globals `TimeFlash.NoBoss` and `TimeFlash.NoFlightAssist` on every stage load.

| Key | Values | Env | Notes |
|---|---|---|---|
| `NoBoss` | `false`, `true` | `RSDK_TF_NOBOSS` | act 3 and its boss are skipped in every zone: the end of act 2 goes to the next zone's act 1 (in any period, in the period played in the single-period modes) and the slot is saved as after a finished act 3. After Metallic Madness 2 the ending starts (the staff credits, the slot is finished, `Completed=1`), the way it does after the final boss. The level select does not list act 3 (app) |
| `NoFlightAssist` | `false`, `true` | `RSDK_TF_NOFLIGHTASSIST` | the AI sidekick Tails does not fly or carry the lead. Sonic CD has no AI sidekick, so in CD the rule is stored and pushed but changes nothing: a Tails the player controls keeps his flight |

Live: the web page's switches and the harness (`tfset rules <bits>`, `tfset noboss <0|1>`, `tfset noflightassist <0|1>`) change them for quick play;
a running save slot keeps its own. The Android app picks them with New game, changes them with Rules on the slot menu and sets the defaults for
new games in its settings.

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
| `NativeStart` | empty | `RSDK_TF_NATIVESTART` | with `NativeFront`: `continue N`, `new N <mode>`, `level N <stage>`, `newlevel N <mode> <stage>`, `intro`, or empty (the classic menus with `ClassicMenus=true`); written by the app at every start |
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
| `JumpVolume` | `100`, `50`, `20` (the pick lists; any `1`-`100` is valid) | `RSDK_TF_JUMPVOLUME` | percent of the sound effect volume for the jump, any jump sound; live on the web and Android. An older `70` still loads as 70 |
| `[Window] ScreenWidth` | `530` (native, web), Android `320` portrait / `424` landscape | | 240 lines high; the web page's Aspect setting writes it |

The rest of `settings.ini` (`[Dev]`, `[Game]`, `[Window]`, `[Audio]`, `[Keyboard 1]`, `[Controller 1]`) is the RSDKv3
decompilation's own and documented in the file.

## Web page URL options

The web page remembers every choice in the browser. These URL parameters set them too: `?mode=rings|free|modern|classic|future|past|present|badfuture|original`, `?noboss=0|1`, `?noflightassist=0|1`, `?jumpvol=<1-100>`,
`?debugkeys=0|1`, `?camera=classic|mania`, `?jump=cd|classic|hybrid`, `?zoom=0|1|2`, `?ff=<speed>`, `?skipend=0|1`, `?warpsound=0|1`, `?classicmenus=0|1`,
`?aspect=4:3|16:10|16:9|wide|21:9|fit|<width>`, `?scale=sharp|integer|smooth`, `?fps=1` (frame counter), `?list=1&pos=N`
(boot straight into a stage by stage list position).

## Developer and test variables

The test harness variables (`RSDK_TURBO`, `RSDK_INPUT`, `RSDK_TRACE`, `RSDK_SHOT_FRAMES`, ...) and the debug switches
(`RSDK_SWAP_RELOAD`, `RSDK_SFX_LOG`, `RSDK_AUDIO_DUMP`, ...) are listed in [testing.md](testing.md). `RSDK_UI_SCALE` overrides the
scale of the front end UI layer.
