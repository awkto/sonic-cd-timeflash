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
  F1 F2 F3 F4       swap instantly to Present / Past / Good Future / Bad Future
                    (works any time you are in a stage)
  Edit settings.ini to change window size, fullscreen, key bindings, etc.
  ("[TimeFlash] DebugSwap=true" is what enables the F1-F4 swap keys.)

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
