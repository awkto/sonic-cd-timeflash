# Issue #30 / #31 / #43-default: work in progress (paused, second time)

## Update after resume (latest state)
- User: peel-out stays as is (no 1993 option); nothing to do.
- **#43 default style = tiles**, done in code:
  - engine (`TFTransition.cpp`, `Userdata.cpp`), the three ini files, the Android staging sed in `tools/build-android.sh`, the web page (fallback and button label) and the Android `Prefs`. Tiles is now first in the picker.
  - One-time migration of a stored `sweep` to tiles: Android `styleDefault43`, web localStorage `tfStyleDef43`. The engine reports its style to the web page at every start, so a stored sweep was never a real choice.
  - README updated.
  - Picker stays a flat id/title list (`Prefs.TRANSITIONS` / `TRANSITION_TITLES`), so it is ready for a multi-select pool (#44).
- `tests/check_modes.sh`: the default style is now expected to be tiles; added "shipped ini = tiles" and "no key = tiles". Both of these pass.
- **check_modes run on sonic-cd-1:** 94 ok, but FAILs in the transition-speed block:
  - The baseline run `md_ts_base` (`RSDK_TRANS_STYLE=sweep RSDK_TRANS_SPEED=normal`) logged no "transition end", so "normal: 40 frames" fails.
  - Every slow/slower run then fails `same=n` against that baseline.
  - Next: look at `~/tf-ui/shots/md_ts_base/run.log` on sonic-cd-1.
  - Suspicion: md_tspeed.input with the 440-frame exit, or a play retry; compare with main's behaviour, since this test passed on main with no speed env.
- check_trans_determinism: partly through (tiles..wind identical) when paused; log `~/tf-ui-tdet.log` on sonic-cd-1. It may still be running there.
- **Swiftshader crash: intermittent, not a fixed component.**
  - Removed the text shadow and the primary button elevation; the import screen still crashed once on its first launch after install.
  - A bisect APK (a temporary `dbg` intent extra, NOT committed) showed every single component alive. The full import screen was also alive in a later run.
  - So it looks like an emulator gfxstream/swiftshader host flake on a cold first render.
  - `-gpu guest` never crashed (full flow, game, settings, landscape).
  - To finish: document it as an emulator quirk; screenshots can use `-gpu guest`.
  - Boot helper: `~/ui30/boot.sh [gpu]`; bisect: `~/ui30/bisect.sh` with `~/ui30/dbg.apk`.
- Still to do: the after screenshots and `results/issue30/compare.png`, the check_modes fix and rerun, finishing tdet, the PR, and notes on #30, #31 and #43.
- Emulator `tfui` (5556) is stopped.

# Issue #30 / #31: earlier notes

Branch `issue-30-ui`, based on main 020bc9b. Version bumped to 0.3.0 (versionCode 300). No PR yet.

## Done
- **#30 Android UI** (code complete, builds, checked on the emulator):
  - `Ui.java` has been rewritten as a small reusable kit for #25: title block, section cards, segmented control, picker row (single-choice dialog), switch, slider and button rows, and an icon button. The palette is also in `res/values/colors.xml`, with a `TfDialog` style. Icons are `ic_gear` and `ic_back` (Material, Apache 2.0).
  - **Front screen:** version chip and gear, a text-only TIMEFLASH logo, four mode cards with a one-line description of the selected mode, Transition and Start at pickers, and a big PLAY. It fits one portrait screen.
  - **Settings:** grouped cards for Game, Screen, Controls (with a folded button guide) and Data. Choices use segmented controls and switches. Back to game / Done sits in a fixed footer; on short (landscape) screens it moves into the top bar instead.
  - Same prefs keys. Values are stored only on a real change.
  - Verified on the emulator:
    - values persist across an app restart;
    - settings.ini is written on Play (GameMode, TransitionStyle, TransitionSpeed, Soundtrack, OriginalControls, FullScreen);
    - a live mode change shows the in-game notice;
    - full screen off keeps the system bars;
    - settings work in landscape.
- **#31 slow default:**
  - Changed: engine (`TFTransition.cpp`, `Userdata.cpp`), the dev, native and web ini files, the web page fallback, the Android `Prefs.DEFAULT_SPEED`, and the README.
  - Android migration: a stored `normal` from 0.2 is moved to slow once (`speedDefault31`), because the old settings page wrote it as soon as it was opened. Verified on the emulator with an upgrade from a 0.2.0 build.
  - `tests/check_modes.sh`: the baseline is pinned to normal; new checks cover "no key = slow, 80 frames" and "shipped ini files = slow". The ini test now sets normal and expects 40 frames.
- README: Android section (front screen, settings, look), game settings table and peel-out notes.

## Peel-out findings (#31)
The 2011 scripts (vendored baseline 374ee67, `PlayerObject.txt`) have two peel-outs, `Player_Action/State_Peelout_S2` and `_CD`. `Options.OriginalControls` (the 2011 "Control Type" option, SaveRAM[35]; there is no separate peel-out option) chooses between them in `Player_Setup_Startup`. Our live switch already re-binds them through `TimeFlash.Controls`, so nothing was lost.

The two differ **only in the camera**:
- **CD:** look-ahead `CAMERASTYLE_EXTENDED_OFFSET_L/R` while charging, `EXTENDED` on release.
- **S2:** camera kept, `HLOCKED` with `ScrollDelay=15` on release.

Everything else is identical in both:
- **Charge:** +0x6000 per frame, capped at 0xC0000 = 12 px/frame (32 frames); under water 0x60000.
- **Minimum to go:** 0x5F5C2, about 16 frames. Releasing earlier stops Sonic.
- **Release speed:** equal to the charge (6 to 12 px/frame).
- **Cancel:** leaving the ground cancels it.

Proposal to ask the user (not implemented): a "Sega CD peel-out" in the style of the 1993 original:
- all or nothing: about 30 frames of charge required, a fixed 12 px/frame release, and an early release does nothing;
- no partial-speed release.

The 1993 numbers are from memory of the Sonic Physics Guide and still need checking.

## Left to do
1. **Emulator crash (open):**
   - With `-gpu swiftshader_indirect`, the emulator host process dies silently when the new UI is shown.
   - The blurred text shadow on the logo (`setShadowLayer` plus a gradient shader) was one cause and has been removed. After that the front screen is fine.
   - It still died once on the import screen, around the Locate tap. Suspect: the elevation or ripple on the primary gradient button.
   - Next: bisect (try removing `setElevation` in `Ui.button`).
   - `-gpu guest` works fine.
2. Retake the "after" screenshots into `results/issue30/after/`: import, front, picker, settings 1-4, in-game settings, live notice, landscape, full screen off. Then build `results/issue30/compare.png`. The "before" set (0.2.0) is complete in `results/issue30/before/`.
3. Run `tests/check_modes.sh` and `tests/check_trans_determinism.sh` on sonic-cd-1. The engine is already built in `~/tf-ui` there (`tools/setup.sh` OK, game/Data.rsdk copied). Run them directly, e.g. `cd ~/tf-ui && nice tests/check_modes.sh`. Note: `tools/remote.sh` would rsync `--delete` from a local game/ dir that does not exist here.
4. Open the PR (no merge) and add notes on #30 and #31.

## Droplet / emulator state
- **sonic-cd-2 (168.144.162.98):**
  - `~/tfa-ui`: this branch. The APK is `dist/timeflash-android-0.3.0.apk` (x86_64, debug key, shadow removed).
  - `~/tfa-ui-base`: main at 0.2.0, debug-signed.
  - AVD `tfui`, port 5556. Its data persists between boots. The emulator is **stopped**.
  - Helpers are in `~/ui30/ui30.sh`.
  - The AVD is still there (tiny); delete it with `avdmanager delete avd -n tfui` when finished.
- **sonic-cd-1 (170.64.236.168):** `~/tf-ui`, engine built, nothing running.
