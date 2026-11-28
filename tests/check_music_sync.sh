#!/bin/bash
# Regression test for issue #7 (music continuity across swaps).
# usage: tools/remote.sh 'tests/check_music_sync.sh'     (needs the built game, numpy + matplotlib + ffmpeg; about 4 minutes, real-time audio)
# Every run is paced at 60 fps (PACE=60) with SDL's dummy audio driver, RSDK_AUDIO_DUMP taps the mixed output into a WAV and
# RSDK_SFX_MUTE=1 leaves only music in it. tests/music_verify.py decodes the same oggs with ffmpeg (RSDK_MUSIC_EXPORT) and checks the
# output against them: sample exact start position, no restart, no gap, jingle untouched. Waveform PNGs go to shots/ms_*_wave.png.
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
mkdir -p shots/mus
# run <name> <frames> <input> [env...]  (STAGE_POS etc. from the environment)
run() {
  local n=$1 frames=$2 input=$3; shift 3
  env "$@" RSDK_SFX_MUTE=1 PACE=60 RSDK_MUSIC_EXPORT=$PWD/shots/mus RSDK_AUDIO_DUMP=$PWD/shots/ms_$n.wav tools/play.sh shots/ms_$n $frames tests/$input >/dev/null
}
verify() { # name [--fade-ms N]
  local n=$1; shift
  python3 tests/music_verify.py shots/ms_$n/run.log shots/ms_$n.wav shots/mus shots/ms_${n}_wave "$@" | sed 's/^/        /'
  [ "${PIPESTATUS[0]}" = 0 ] && ok "$n: audio verified against independent decodes" || bad "$n: audio verification failed"
}
seeks() { grep "TF: music swap: old=" shots/ms_$1/run.log | sed 's/.*seek=\([0-9.]*\) ms load=\([0-9.]*\) ms total=\([0-9.]*\) ms.*/\1 \2 \3/'; }
limits() { # name : every seek < 50 ms, every music total < 5 ms (the swap frame budget)
  local n=$1 c; c=$(seeks $n | wc -l)
  [ "$c" -ge 1 ] && ok "$n: $c synced swaps logged" || bad "$n: no synced music swap"
  seeks $n | awk -v n=$n '{ if ($1>50||$3>5) {print "        too slow: "$0; bad=1} s+=$1; t+=$3; if($1>m)m=$1; if($3>mt)mt=$3 } END { printf "        seek avg %.3f max %.3f ms, music total avg %.3f max %.3f ms\n", s/NR, m, t/NR, mt; exit bad }' && ok "$n: seek < 50 ms and whole music swap < 5 ms" || bad "$n: seek/music swap too slow"
}

echo "== debug swaps R11A -> B -> C -> D -> A (default mode: crossfade 300 ms)"
run debug 1000 r11a_debug_swap.input
verify debug; limits debug
grep -q "music sync: crossfade (fade 300 ms)" shots/ms_debug/run.log && ok "default is crossfade, 300 ms" || bad "default mode"
awk '{print $0}' shots/ms_debug/run.log | grep "TF: music swap: old=" | sed 's/^TF: //;s/ audio_frame.*//' | sed 's/^/        /'

echo "== seek mode (no fade)"
run seek 1000 r11a_debug_swap.input RSDK_MUSIC_SYNC=seek
verify seek --fade-ms 0; limits seek

echo "== crossfade length 800 ms (one swap: fades of swaps closer together than the fade length overlap by design)"
run fade800 1000 r11a_trans.input RSDK_MUSIC_FADE_MS=800 RSDK_TRANS_STYLE=tiles
verify fade800 --fade-ms 800

echo "== restart mode is vanilla (new track from 0, no music swap line)"
run restart 1000 r11a_debug_swap.input RSDK_MUSIC_SYNC=restart
[ "$(grep -c 'TF: music swap:' shots/ms_restart/run.log)" = 0 ] && ok "restart: no synced swap" || bad "restart: synced swap happened"
[ "$(grep 'TF: music load:' shots/ms_restart/run.log | awk '{print $9}' | sort -u | tr '\n' ' ')" = "0 " ] && ok "restart: every load starts at sample 0" || bad "restart: a load did not start at 0"
[ "$(grep -c 'TF: music load: .*R1' shots/ms_restart/run.log)" -ge 5 ] && ok "restart: the new period's track was loaded on each swap" || bad "restart: loads missing"

echo "== settings.ini keys MusicSync / MusicFadeMs"
cp game/settings.ini shots/settings.ini.bak
sed -i '/^MusicSync=/d;/^MusicFadeMs=/d' game/settings.ini; printf '\n' >> game/settings.ini
sed -i 's/^\[TimeFlash\]/[TimeFlash]\nMusicSync=seek\nMusicFadeMs=123/' game/settings.ini
tools/play.sh shots/ms_ini 300 >/dev/null
grep -q "music sync: seek (fade 123 ms)" shots/ms_ini/run.log && ok "ini: MusicSync=seek, MusicFadeMs=123 read" || bad "ini keys not read"
cp shots/settings.ini.bak game/settings.ini
for f in tools/settings.dev.ini web/settings.web.ini tools/native/settings.native.ini; do
  grep -q "^MusicSync=crossfade" $f && grep -q "^MusicFadeMs=300" $f && ok "shipped $f has the keys" || bad "$f is missing the keys"
done

echo "== transition swap (F2 at frame 860 with a transition, music syncs on the swap frame, not at the end of the wipe)"
run trans 1000 r11a_trans.input RSDK_TRANS_STYLE=tiles
verify trans; limits trans

echo "== gameplay warp (time post, RunFrames=25)"
run warp 480 gw_flat.input RSDK_TF_RUNFRAMES=25 TF_MODE=gameplay
verify warp; limits warp

echo "== act 3 (R13C <-> R13D, Good/Bad Future only)"
run act3 500 r13c_debug_swap.input STAGE_POS=8
verify act3; limits act3

echo "== swap during the invincibility jingle (twice), then the stage track resumes in the new period"
run jingle 1400 music_jingle.input
verify jingle
[ "$(grep -c 'keeps playing' shots/ms_jingle/run.log)" = 2 ] && ok "jingle: both swaps left it alone" || bad "jingle: swaps touched it"
grep -q "jingle (track 2) over after a swap, stage track resumes" shots/ms_jingle/run.log && ok "jingle: stage track resumed after it" || bad "jingle: no resume"
last=$(grep "TF: music load:" shots/ms_jingle/run.log | tail -1)
case "$last" in *R1C.ogg*) ok "jingle: resumed track is the Good Future version (R1C)";; *) bad "jingle: resumed with: $last";; esac

echo "== US soundtrack (RSDK_SOUNDTRACK=us)"
run us 1000 r11a_debug_swap.input RSDK_SOUNDTRACK=us
grep -q "Data/Music/US/R1A.ogg" shots/ms_us/run.log && ok "US soundtrack selected" || bad "US soundtrack not selected"
verify us; limits us

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
