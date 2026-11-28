# Issue #29: all audio stops (checkpoint notes)

## Root cause (reproduced)
`SetSfxAttributes` (engine/RSDKv3/Audio.cpp) took the audio lock and then, when all four sound channels held *other* sounds,
did `return; // wasn't found` without unlocking. That is an old upstream bug. It had no effect until #7, because until then
`LockAudioDevice()` was `SDL_LockAudio()`, which does nothing for a device opened with `SDL_OpenAudioDevice()`. #7 made it lock
the real device. The device mutex is recursive, so the main thread runs on while the SDL audio thread blocks forever: no
music and no sound effects, and the game keeps running. Rings call `SetSfxAttributes` (Ring.txt / LoseRing.txt / BrokenMonitor.txt).
In Free mode, a refused press (Tired, 275 ms) plus a jump plus a skid or badnik plus one ring pan sound is enough to fill the
four channels during a ring pickup.

## Evidence
- `tests/audio_lock_leak.input` (4 looping sfx through the new `<frame> sfx <id> 1` harness line, then a run into the R11A rings)
  on the unfixed engine logs `TF: sfx attr frame=330 id=1 ... channel=-1 (channels: 0 25 3 8)`, then
  `TF: audio lock leak: depth 1..4` and `TF: audio stall: no audio callback for 1015 ms (lock depth 3, callback not called ...)`.
- The audio dump holds 5.8 s of audio for a 15 s run. gdb shows the `SDLAudioP2` thread in `pthread_mutex_lock`. The main thread
  reaches frame 899 and then hangs at exit, in SDL_CloseAudioDevice joining the audio thread.
- `tests/check_audio_stall.sh` on the unfixed engine: FAIL (static check, no exit, leak lines, 5.9 s of audio). On the fixed engine: PASS.

## Fix (committed)
- `SetSfxAttributes` and `TF_MusicSwapCommit` use the new scoped `AudioLock` (Audio.hpp).
- The audit of every other Lock/Unlock found them balanced: Audio.cpp/.hpp. TimeFlash.cpp, TFAndroid.cpp and RetroEngine.cpp take
  no audio locks. Video.cpp still uses the legacy `SDL_LockAudio()`, which locks nothing and is balanced. It was left as it is.
- Safety net, log only: `TF_AudioWatch()` runs once per frame. It counts the lock depth (`TF: audio lock leak`) and keeps a callback
  heartbeat (`TF: audio stall` / `TF: audio resumed`). A long frame gap (background) resets the measurement, and nothing is
  reported before the first callback (the web needs a click first).
- Test aids: `<frame> sfx`, `<frame> audiolock|audiounlock`, and an `RSDK_SFX_LOG` line for `SetSfxAttributes`. The README is updated.

## Android (emulator, debug-signed APK built from this branch, not a release)
Lifecycle hypothesis: no stall. Tested Free mode in R11A with 80+ rapid A/S/D/jump presses (about 25 travels), settings opened
and closed (6 times), home and relaunch, the notification shade, and pause/resume. The AudioFlinger track counter advanced after
every step (it stops while the settings page is open, which is SDL pausing on onPause, and resumes afterwards). Logcat had no
`TF: audio` lines.

## Remaining
- The full regression suite on sonic-cd-1 (`~/tf-audio`) was running at the checkpoint. Done so far: check_audio_stall PASS.
  check_determinism, check_gameplay_warp and check_modes printed no FAIL lines (my grep wrapper's rc is not meaningful).
  check_music_sync was in progress. Re-run: `TF_DIR=tf-audio tools/remote.sh 'tests/check_music_sync.sh'` and the others, especially
  check_music_sync.sh and check_modes.sh.
- Build check of the web (wasm) build is not done.
- Open the PR, then add a note on #29.
- Not verified on a real phone: the actual trigger during real play, and AAudio device loss (for example a Bluetooth disconnect).
  That would show up as `TF: audio stall`, but there is no reopen.

## Droplet state
- sonic-cd-1: `~/tf-audio` (repo copy plus build). The suite may still be running there.
- sonic-cd-2: `~/tfa-audio`, `~/tfa-audio-ui.sh`, `~/tfa-audio-scn.sh`, AVD `tfaudio`. My emulator (5554) is stopped. The other agent's 5556 was not touched.
