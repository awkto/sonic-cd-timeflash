#!/bin/bash
# #47 warpstrip sound: a short fading slice of the vanilla time-warp SFX during the warpstrip transition, music untouched.
# usage: TF_DIR=tf-anch tools/remote.sh 'tests/issue47_sound.sh'   (real time: PACE=60, SDL dummy audio driver, about 1.5 minutes)
# Runs (R12A running right, warpstrip at frame 540):
#   on   : RSDK_SFX_MUTE=2 (game SFX muted, the slice kept) -> the dump is music + slice
#   off  : the same with RSDK_WARPSTRIP_SOUND=0             -> music only
#   music: RSDK_SFX_MUTE=1 (slice muted too) checked sample-exact against independent decodes by tests/music_verify.py
#   ini  : WarpStripSound=false in settings.ini -> no slice; game SFX on, RSDK_SFX_LOG=1 -> the slice takes no game SFX channel
# tests/warp_sound_check.py compares on/off around the logged start (extra energy for the slice length only, music on both sides).
# Output: shots/issue47/ (plot, log excerpts, summary.txt). The dumps and exported oggs are game audio: deleted at the end unless KEEP=1.
set -u
cd "$(dirname "$0")/.."
tools/setup.sh >/dev/null 2>&1
O=shots/issue47; rm -rf $O shots/ws_*; mkdir -p $O shots/mus
fail=0; ok() { echo "  ok:   $1" | tee -a $O/summary.txt; }; bad() { echo "  FAIL: $1" | tee -a $O/summary.txt; fail=1; }
run() { local n=$1; shift; env STAGE_POS=4 RSDK_TRANS_STYLE=warpstrip PACE=60 "$@" RSDK_AUDIO_DUMP=$PWD/shots/ws_$n.wav tools/play.sh shots/ws_$n 700 tests/r12a_trans.input >/dev/null </dev/null; }
run on  RSDK_SFX_MUTE=2
run off RSDK_SFX_MUTE=2 RSDK_WARPSTRIP_SOUND=0
run music RSDK_SFX_MUTE=1 RSDK_MUSIC_EXPORT=$PWD/shots/mus
cp game/settings.ini shots/settings.ini.bak
sed -i '/^WarpStripSound=/d' game/settings.ini; sed -i 's/^\[TimeFlash\]/[TimeFlash]\nWarpStripSound=false/' game/settings.ini
env STAGE_POS=4 RSDK_TRANS_STYLE=warpstrip RSDK_SFX_LOG=1 tools/play.sh shots/ws_ini 700 tests/r12a_trans.input >/dev/null </dev/null
cp shots/settings.ini.bak game/settings.ini
env STAGE_POS=4 RSDK_TRANS_STYLE=warpstrip RSDK_SFX_LOG=1 tools/play.sh shots/ws_log 700 tests/r12a_trans.input >/dev/null </dev/null
for n in on off music ini log; do grep -E "warpstrip|transition (start|end)|music swap:" shots/ws_$n/run.log | sed "s/^/[$n] /" >> $O/logs.txt; done
L=$(grep "TF: warpstrip sound:" shots/ws_on/run.log)
[ -n "$L" ] && ok "on: slice started: ${L#TF: }" || bad "on: no warpstrip sound line"
grep -q "warpstrip sound finished after .* music playing" shots/ws_on/run.log && ok "on: $(grep -o 'warpstrip sound finished.*' shots/ws_on/run.log)" || bad "on: no finish line / music not playing"
grep -q "TF: warpstrip sound:" shots/ws_off/run.log && bad "off: RSDK_WARPSTRIP_SOUND=0 still played it" || ok "off: RSDK_WARPSTRIP_SOUND=0: no slice"
grep -q "TF: warpstrip sound:" shots/ws_ini/run.log && bad "ini: WarpStripSound=false still played it" || ok "ini: WarpStripSound=false: no slice"
grep -q "TF: warpstrip sound:" shots/ws_log/run.log && ok "default (WarpStripSound=true in the shipped ini): slice plays" || bad "default: no slice"
grep -q "TimeWarp" <(grep "TF: sfx frame" shots/ws_log/run.log) && bad "the slice went through the game's SFX channels" || ok "no game PlaySfx of the time-warp sound (own voice, the 4 SFX channels untouched)"
python3 tests/warp_sound_check.py shots/ws_on/run.log shots/ws_on.wav shots/ws_off.wav $O/warp_sound | tee -a $O/summary.txt
[ "${PIPESTATUS[0]}" = 0 ] && ok "audio: slice present for its length only, music continues" || bad "audio check failed"
python3 tests/music_verify.py shots/ws_music/run.log shots/ws_music.wav shots/mus $O/music_verify | sed 's/^/        /' | tee -a $O/summary.txt
[ "${PIPESTATUS[0]}" = 0 ] && ok "music during a warpstrip transition: sample-exact against independent decodes (music_verify.py)" || bad "music_verify failed"
for n in on off music ini log; do grep -q "audio lock leaked\|audio stall" shots/ws_$n/run.log && bad "$n: audio watchdog fired"; done
[ "${KEEP:-0}" = 1 ] || rm -rf shots/mus shots/ws_*.wav
[ $fail = 0 ] && echo "issue47 sound: OK" | tee -a $O/summary.txt
exit $fail
