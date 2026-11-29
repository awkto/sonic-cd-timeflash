TimeFlash (@@PLATFORM@@, version @@VERSION@@)
=====================================================

TimeFlash is an unofficial, non-commercial fan mod for Sonic CD (2011): instant
time travel between Past, Present, Good Future and Bad Future at any moment,
keeping your position and speed. It runs on the RSDKv3 decompilation.

1. You need your OWN copy of the game data. It is not included and cannot be.
   Copy "Data.rsdk" from your legally obtained Sonic CD (2011) install (Steam,
   or the mobile release) into this folder, right next to the program.
@@RUN@@

CONTROLS (keyboard)
  Arrow keys        move
  Z / X / C         jump
  Enter             Start / pause; at the end of an act it skips the sign post,
                    capsule and tally
  A / S / D         time travel Past / Present / Future (Rings, Free and Modern
                    modes; see below)
  F5                next play mode (Shift+F5 = previous)
  F6                next transition style (Shift+F6 = previous)
  F7                old period live / frozen during the transition
  V                 zoom out: Default, Zoom 1, Zoom 2 (Shift+V = back)
  Tab (hold)        fast-forward
  Esc               dev menu (stage select)
  Gamepad: A jump, X / Y / B = Past / Present / Future, right trigger = fast-forward.

PLAY MODES ([TimeFlash] GameMode in settings.ini, or F5)
  rings    one press travels for 10 rings: A one period back, D one forward
  free     A Past, S Present, D Future (again = the other Future), no cost
  modern   every time post you touch is one credit; A / D arm a trip, then
           run at top speed for 1.5 s
  classic  vanilla rules: hit a time post and keep running; the warp happens
           in place, without the cutscene

The game starts on the TimeFlash title with 8 save slots. settings.ini has the
other options (transition style and speed, camera, zoom, fast-forward speed,
soundtrack, spindash style, window size, key bindings, ...); each key is
explained in the file. "StartStage=R11A" boots straight into Palmtree Panic 1.

FILES
  settings.ini              engine settings (no game data in it)
  mods/modconfig.ini        turns the TimeFlash mod on
  mods/TimeFlash/           the mod's scripts
  LICENSE.md                the RSDKv3 decompilation license
  LICENSE-TimeFlash.txt     the license of TimeFlash's own code
  THIRD-PARTY-NOTICES.txt   licenses of the bundled libraries and the font

LICENSE / CREDITS
  Built on the RSDKv3 decompilation by Rubberduckycooly and st×tic, of the
  Retro Engine by Christian "Taxman" Whitehead. Sonic CD is (c) SEGA. Sonic the
  Hedgehog and Sonic CD are trademarks of SEGA. This project is not affiliated
  with or endorsed by SEGA or the original developers.
  The decompilation license (RSDKv3/v4 DECOMPILATION SOURCE CODE LICENSE v2,
  see LICENSE.md) applies: non-commercial use only, DLC code is disabled in this
  build, and you may not distribute game assets. Do not share Data.rsdk.
  Source and issues: https://github.com/awkto/sonic-cd-timeflash
