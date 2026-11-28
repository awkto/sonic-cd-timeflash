TimeFlash - native test build (@@PLATFORM@@, version @@VERSION@@)
=====================================================

TimeFlash adds instant, realtime time-period swapping to Sonic CD (2011).
This is a play-test build of the RSDKv3 decompilation plus the TimeFlash changes.

1. You need your OWN copy of the game data. It is not included and cannot be.
   Copy "Data.rsdk" from your Sonic CD (2011) install (Steam, or the mobile
   release) into this folder, right next to the program.
@@RUN@@

CONTROLS
  Arrow keys        move
  Z / X / C         A / B / C buttons (jump)
  Enter             Start / pause
  Esc               dev menu (stage select)
  F1 F2 F3 F4       time travel to Present / Past / Good Future / Bad Future with the
                    current transition (works any time you are in a stage)
  F6                next transition: instant, tiles, sweep, wind, rip, radial, dither,
                    blinds (Shift+F6 = previous). The name is shown in the window title.
  F7                old period live / frozen during the transition
  Edit settings.ini to change window size, fullscreen, key bindings, etc.
  ("[TimeFlash] DebugSwap=true" is what enables the F1-F4 swap keys.)

QUICK START
  The game starts straight in Palmtree Panic 1 as Sonic (no title, menu or character
  select): "[TimeFlash] StartStage=R11A" in settings.ini. Use another stage folder
  (R12A = Palmtree Panic 2, R31A = Collision Chaos 1, R41A, R51A, R61A, R71A, R81A, ...)
  or "StartStage=Title" for the normal title screen and menus.
  "[TimeFlash] TransitionStyle=" sets the starting transition (instant, tiles, anchored,
  sweep, wind, rip, warpstrip, radial, dither, blinds; default tiles). Several names
  separated by commas (e.g. tiles,anchored,wind) pick one of them at random on every
  time travel; "random" picks from all of them.

KNOWN ISSUES
  - Swapping very close to the start of Palmtree Panic act 1 can kill Sonic.
    This is being fixed (issue #6).
  - Cutscene videos (.ogv) are not tested in this build.
  - This is an early test build, expect rough edges. Please report what you see.

FILES
  settings.ini            engine settings (no game data in it)
  mods/modconfig.ini      turns the TimeFlash mod on
  mods/TimeFlash/         the mod's script changes

LICENSE / CREDITS
  Built on the RSDKv3 decompilation by Rubberduckycooly and stxtic, of the
  Retro Engine by Christian "Taxman" Whitehead. Sonic CD is (c) SEGA; this
  project is not affiliated with SEGA or the original developers.
  The decompilation license (RSDKv3/v4 DECOMPILATION SOURCE CODE LICENSE v2,
  see LICENSE.md) applies: non-commercial use only, DLC code is disabled in this
  build, and you may not distribute game assets. Do not share Data.rsdk.
