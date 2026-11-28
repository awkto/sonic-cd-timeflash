#!/bin/bash
# Regression test for issue #29: all audio (music and sound effects) stopped for good while the game kept running.
# Cause: SetSfxAttributes (the ring sound) returned without releasing the audio device lock when all four sound channels were
# busy with other sounds. The lock is a recursive mutex, so the main thread carried on and the audio callback blocked forever.
# usage: tools/remote.sh 'tests/check_audio_stall.sh'     (needs the built game; about 2.5 minutes, real-time audio)
# Every run is paced at 60 fps with SDL's dummy audio driver (the callback runs in real time) and RSDK_AUDIO_DUMP taps the mixed
# output: a stalled callback shows up as a WAV much shorter than the run. The engine's watchdog (TF_AudioWatch) prints
# "TF: audio lock leak" / "TF: audio stall"; neither may appear, and the engine has to exit (a leaked lock also hangs the exit).
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
mkdir -p shots
cp tools/settings.dev.ini game/settings.ini   # remote.sh rsync --delete drops it
wavsec() { python3 -c "import os,sys; print('%.1f' % ((os.path.getsize(sys.argv[1]) - 44) / 4 / 44100))" "$1" 2>/dev/null || echo 0; }
# run <name> <frames> <input> [env...]: free mode, 60 fps, sound effect log, audio dump
run() {
  local n=$1 frames=$2 input=$3; shift 3
  rm -f shots/as_$n.wav
  env "$@" RSDK_TF_GAMEMODE=free RSDK_SFX_LOG=1 PACE=60 TIMEOUT=$((frames / 60 + 60)) RSDK_AUDIO_DUMP=$PWD/shots/as_$n.wav \
    tools/play.sh shots/as_$n $frames $input > shots/as_$n.play
}
clean() { # name frames: exited by itself, no watchdog line, the audio callback ran for the whole run
  local n=$1 frames=$2 s want
  grep -q "^exit=0 " shots/as_$n.play && ok "$n: engine exited normally" || bad "$n: engine did not exit ($(cat shots/as_$n.play))"
  [ "$(grep -cE 'TF: audio (lock leak|stall)' shots/as_$n/run.log)" = 0 ] && ok "$n: no audio lock leak / stall logged" \
    || bad "$n: $(grep -E 'TF: audio (lock leak|stall)' shots/as_$n/run.log | head -2 | tr '\n' ' ')"
  s=$(wavsec shots/as_$n.wav); want=$(awk -v f=$frames 'BEGIN{print f/60 - 2}')
  awk -v s=$s -v w=$want 'BEGIN{exit !(s >= w)}' && ok "$n: $s s of mixed audio for $((frames / 60)) s of play" || bad "$n: only $s s of mixed audio for $((frames / 60)) s of play"
}

echo "== static check: no return while an audio lock taken with LockAudioDevice() is held (use AudioLock for early returns)"
leaks=$(awk '
  FNR == 1 { d = 0 }
  /^[^ \t#\/].*\)$/ || /^[^ \t#\/].*\) *\{$/ { if (d > 0) print FILENAME ":" FNR ": function starts with the lock held"; d = 0 }
  /[^a-zA-Z_]LockAudioDevice\(\);/ || /^ *LockAudioDevice\(\);/ { if ($0 !~ /inline|define|\/\//) d++ }
  /UnlockAudioDevice\(\);/ { if ($0 !~ /inline|define|\/\//) d-- }
  d > 0 && /(^|[^a-zA-Z_])return([^a-zA-Z_]|$)/ { print FILENAME ":" FNR ": " $0 }
' engine/RSDKv3/*.cpp engine/RSDKv3/*.hpp)
[ -z "$leaks" ] && ok "every LockAudioDevice() reaches its UnlockAudioDevice()" || { bad "return with the audio lock held:"; echo "$leaks" | sed 's/^/        /'; }

echo "== all four channels busy when a ring is picked up (the #29 trigger: SetSfxAttributes finds no channel)"
run busy 900 tests/audio_lock_leak.input
[ "$(grep -c 'sfx attr .*channel=-1' shots/as_busy/run.log)" -ge 1 ] && ok "busy: ring sound found no free channel $(grep -c 'sfx attr .*channel=-1' shots/as_busy/run.log) time(s)" || bad "busy: the scenario was not reached (no channel=-1)"
clean busy 900

echo "== the watchdog itself: a lock held on purpose for 2 s is reported, and the recovery too"
printf '60 right down\n300 audiolock\n420 audiounlock\n' > shots/as_wd.input
run wd 600 shots/as_wd.input
grep -q "TF: audio lock leak: depth 1" shots/as_wd/run.log && ok "watchdog: lock leak reported" || bad "watchdog: no lock leak line"
grep -q "TF: audio stall: no audio callback for .* (lock depth 1, callback not called" shots/as_wd/run.log && ok "watchdog: stall reported ($(grep -o 'no audio callback for [0-9]* ms' shots/as_wd/run.log))" || bad "watchdog: no stall line"
grep -q "TF: audio resumed after" shots/as_wd/run.log && ok "watchdog: recovery reported" || bad "watchdog: no recovery line"
grep -q "^exit=0 " shots/as_wd.play && ok "watchdog: engine exited" || bad "watchdog: engine did not exit"

echo "== random-input soaks, Free mode, R11A: rapid X/Y/B (many refused), jumps, spin dashes, pause, soundtrack switch, jingle"
for seed in 1 2 3; do
  python3 tests/audio_soak.py $seed 2400 > shots/as_soak$seed.input
  run soak$seed 2400 shots/as_soak$seed.input
  echo "        seed $seed: $(grep -c '^TF: swap frame=' shots/as_soak$seed/run.log) travels, $(grep -c 'id=25 ' shots/as_soak$seed/run.log) refused, $(grep -c 'TF: sfx' shots/as_soak$seed/run.log) sound effects, $(grep -c 'channel=-1' shots/as_soak$seed/run.log) with no free channel, $(grep -c 'TF: music swap:' shots/as_soak$seed/run.log) music swaps"
  clean soak$seed 2400
done

[ $fail = 0 ] && echo "PASS" || echo "SOME CHECKS FAILED"
exit $fail
