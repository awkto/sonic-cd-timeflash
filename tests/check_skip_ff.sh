#!/bin/bash
# Regression tests for #32 (skip the act end: sign post spin / run-out, boss capsule, results tally, special stage results) and
# #33 (fast-forward while held: N engine frames per shown frame, same game state as normal speed).
# usage: tools/remote.sh 'tests/check_skip_ff.sh'      (needs the built game; a few minutes)
# The score / lives come from `gprint` lines every 10 frames (the last one is after the next act has loaded).
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
cp tools/settings.dev.ini game/settings.ini
mkdir -p shots/skff
I=shots/skff
# first frame in the trace whose stage folder is $2
loadat() { awk -v s="$2" 'NR>1 && $4==s {print $1; exit}' "$1/trace.txt"; }
last() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
# the value printed at the first gprint at or after frame $3 (just after the next act loaded: the run goes on with right held,
# so Sonic may die in the new act later)
at() { grep "TH: gprint .* $2=" "$1/run.log" | awk -v f=$3 '{split($3, a, "="); if (a[2] >= f) {sub(/.*=/, ""); print; exit}}'; }
# score/lives right after stage $2 loaded
sl() { local l=$(loadat $1 $2); [ -n "$l" ] && echo "$(at $1 Player.Score $l)/$(at $1 Player.Lives $l)"; }
watch() { for f in $(seq $1 10 $2); do echo "$f gprint Player.Score"; echo "$f gprint Player.Lives"; done; }

echo "== #32 R11A sign post: skip at the spin / the jingle wait / the tally = the same score and lives, the next act sooner"
r11() { echo "200 teleport 10250 470 0"; echo "200 right down"; watch 200 1800; }
r11 > $I/a.input
T=shots/skff_off; { r11; echo "340 a down"; echo "342 a up"; echo "900 start down"; echo "902 start up"; } > $I/off.input
RSDK_TF_SKIPACTEND=0 play $T 1800 $I/off.input
L0=$(loadat $T R12A); S0=$(at $T Player.Score $L0); V0=$(at $T Player.Lives $L0)
[ -n "$L0" ] && ok "SkipActEnd=0: presses ignored, R12A at $L0, score $S0, lives $V0" || bad "SkipActEnd=0: R12A never loaded"
T=shots/skff_nopress; play $T 1800 $I/a.input
[ "$(loadat $T R12A)/$(last $T Player.Score)/$(last $T Player.Lives)" = "$L0/$S0/$V0" ] && ok "SkipActEnd=1 without a press: the same as vanilla" || bad "no press: $(loadat $T R12A)/$(last $T Player.Score)/$(last $T Player.Lives)"
RSDK_TF_SKIPACTEND=0 play shots/skff_off2 1800 $I/a.input
cmp -s shots/skff_nopress/trace.txt shots/skff_off2/trace.txt && ok "SkipActEnd=1 without a press: identical trace to SkipActEnd=0 ($(wc -l < $T/trace.txt) lines)" || bad "no press: trace differs from vanilla"
for p in 330 340 600 900 1200 1450; do
  T=shots/skff_p$p; { r11; echo "$p start down"; echo "$((p + 2)) start up"; } > $I/p$p.input
  play $T 1800 $I/p$p.input
  L=$(loadat $T R12A); S=$(at $T Player.Score $L); V=$(at $T Player.Lives $L)
  [ "$S/$V" = "$S0/$V0" ] && [ -n "$L" ] && [ "$L" -lt "$L0" ] && ok "Start at $p: R12A at $L ($((L0 - L)) frames = $(awk -v n=$((L0 - L)) 'BEGIN{printf "%.1f", n/60}') s sooner), score $S, lives $V" \
    || bad "Start at $p: R12A at $L, score $S, lives $V (want < $L0, $S0, $V0)"
done
T=shots/skff_grace; { r11; echo "305 start down"; echo "307 start up"; } > $I/grace.input; play $T 1800 $I/grace.input
[ "$(loadat $T R12A)" = "$L0" ] && ok "Start in the first frames of the spin does not skip (and does not pause)" || bad "grace: R12A at $(loadat $T R12A)"
# #48: jump never skips (A at the spin while Sonic still has control, A in the tally)
for p in 340 900; do
  T=shots/skff_a$p; { r11; echo "$p a down"; echo "$((p + 2)) a up"; } > $I/a$p.input; play $T 1800 $I/a$p.input
  [ "$(loadat $T R12A)" = "$L0" ] && ok "#48: A at $p does not skip (R12A at $L0 as vanilla)" || bad "#48: A at $p: R12A at $(loadat $T R12A) (want $L0)"
done
# #48: Start before the sign post is still the pause button (the game stops: no R12A by 1800)
T=shots/skff_pause; { r11; echo "250 start down"; echo "252 start up"; } > $I/pause.input; play $T 1800 $I/pause.input
L=$(loadat $T R12A); [ -z "$L" ] || [ "$L" -gt "$L0" ] && ok "#48: Start before the post still pauses (R12A ${L:-not loaded})" || bad "#48: Start at 250 did not pause (R12A at $L)"
grep -q "Data/Scripts.*error\|SCRIPT ERROR" shots/skff_p340/run.log && bad "script error in the log" || ok "no script errors"

echo "== #32 big bonus: score 10000 + 999 rings (+50000 time) crosses three 50000 steps: the same 1-ups"
big() { r11; echo "210 global Player.Score 10000"; echo "210 pvalue 0 999"; }
T=shots/skff_bigoff; { big; watch 1800 2700; } > $I/bigoff.input; RSDK_TF_SKIPACTEND=0 play $T 2700 $I/bigoff.input
B0=$(sl $T R12A)
T=shots/skff_bigon; { big; echo "340 start down"; echo "342 start up"; } > $I/bigon.input; play $T 1800 $I/bigon.input
[ "$B0" = "159900/6" ] && [ "$(sl $T R12A)" = "$B0" ] && ok "score/lives $B0 with and without the skip (R12A at $(loadat $T R12A) vs $(loadat shots/skff_bigoff R12A))" \
  || bad "big bonus: $(sl $T R12A) vs $B0 (want 159900/6)"

echo "== #32 act 3 (R13C): the capsule, skipped during the explosions, the run-out and the results"
r13() { echo "200 teleport 3420 900 0"; echo "200 right down"; echo "230 a down"; echo "250 a up"; watch 200 2400; }
T=shots/skff_r13off; r13 > $I/r13.input; RSDK_TF_SKIPACTEND=0 STAGE_POS=8 play $T 2400 $I/r13.input
C0=$(loadat $T R31A); CS0=$(sl $T R31A)
[ -n "$C0" ] && ok "vanilla: capsule hit at 244, R31A at $C0, score/lives $CS0" || bad "R13C vanilla: R31A never loaded"
for p in 270 400 900; do
  T=shots/skff_r13p$p; { r13; echo "$p start down"; echo "$((p + 2)) start up"; } > $I/r13p$p.input; STAGE_POS=8 play $T 2400 $I/r13p$p.input
  L=$(loadat $T R31A)
  [ "$(sl $T R31A)" = "$CS0" ] && [ -n "$L" ] && [ "$L" -lt "$C0" ] && ok "Start at $p: R31A at $L ($((C0 - L)) frames sooner), score/lives $CS0" \
    || bad "R13C Start at $p: R31A at $L, $(sl $T R31A)"
done

echo "== #32 special stage results (SS1, time over with 50 rings = 10000 ring bonus)"
ss() { echo "300 ovalue 4 1 0"; echo "300 ovalue 4 3 50"; watch 200 1600; }
T=shots/skff_ssoff; ss > $I/ss.input; RSDK_TF_SKIPACTEND=0 STAGE_LIST=3 STAGE_POS=0 play $T 1600 $I/ss.input
Q0=$(loadat $T R11A); QS0=$(sl $T R11A)
[ "$QS0" = "10000/3" ] && ok "vanilla: R11A at $Q0, score/lives $QS0" || bad "SS1 vanilla: R11A at $Q0, $QS0"
# 320-439 is the white-out of the special stage itself (not skippable), the results text comes in from 440
for p in 460 700 1000; do
  T=shots/skff_ssp$p; { ss; echo "$p start down"; echo "$((p + 2)) start up"; } > $I/ssp$p.input; STAGE_LIST=3 STAGE_POS=0 play $T 1600 $I/ssp$p.input
  L=$(loadat $T R11A)
  [ "$(sl $T R11A)" = "$QS0" ] && [ -n "$L" ] && [ "$L" -lt "$Q0" ] && ok "Start at $p: R11A at $L ($((Q0 - L)) frames sooner), score/lives $QS0" \
    || bad "SS1 Start at $p: R11A at $L, $(sl $T R11A)"
done
T=shots/skff_ssbig; { echo "250 global Player.Score 45000"; ss | sed 's/ovalue 4 3 50/ovalue 4 3 300/'; } > $I/ssbig.input
RSDK_TF_SKIPACTEND=0 STAGE_LIST=3 STAGE_POS=0 play $T 1600 $I/ssbig.input; QB0=$(sl $T R11A)
T=shots/skff_ssbig2; { cat $I/ssbig.input; echo "700 start down"; echo "702 start up"; } > $I/ssbig2.input; STAGE_LIST=3 STAGE_POS=0 play $T 1600 $I/ssbig2.input
[ "$QB0" = "105000/5" ] && [ "$(sl $T R11A)" = "$QB0" ] && ok "45000 + 300 rings (60000): score/lives $QB0 with and without the skip (2 extra lives)" || bad "SS1 big: $(sl $T R11A) vs $QB0 (want 105000/5)"

echo "== #33 fast-forward: the same game state as normal speed with the same input per engine frame"
SHOTS=200,260,320,335,350,380,450
T=shots/skff_ff1; play $T 480 tests/r11a_run_right.input $SHOTS
{ cat tests/r11a_run_right.input; echo "250 Tab down"; echo "410 Tab up"; } > $I/ffrun.input
T=shots/skff_ff4; play $T 480 $I/ffrun.input $SHOTS
cmp -s shots/skff_ff1/trace.txt shots/skff_ff4/trace.txt && ok "4x: identical trace ($(wc -l < shots/skff_ff4/trace.txt) lines)" || bad "4x: trace differs"
d=0; for f in shots/skff_ff1/frame*.png; do cmp -s $f shots/skff_ff4/$(basename $f) || d=1; done
[ $d = 0 ] && ok "4x: identical screenshots ($SHOTS; 260-380 were taken during fast-forward)" || bad "4x: screenshots differ"
grep -q "TF: fast-forward off: 160 engine frames in 40 shown frames" shots/skff_ff4/run.log && ok "4x: $(grep -o 'fast-forward off: .*' shots/skff_ff4/run.log)" || bad "4x: $(grep 'fast-forward' shots/skff_ff4/run.log | tr '\n' ' ')"
for sp in 2 3 6; do
  T=shots/skff_ffs$sp; RSDK_TF_FFSPEED=$sp play $T 480 $I/ffrun.input
  cmp -s shots/skff_ff1/trace.txt $T/trace.txt && grep -q "fast-forward on (${sp}x)" $T/run.log && ok "${sp}x: identical trace, $(grep -o 'fast-forward off: .*' $T/run.log)" || bad "${sp}x: $(grep 'fast-forward' $T/run.log | tr '\n' ' ')"
done
T=shots/skff_fflive; { cat $I/ffrun.input; echo "200 tfset ffspeed 6"; } > $I/fflive.input; play $T 480 $I/fflive.input
grep -q "fast-forward on (6x)" $T/run.log && cmp -s shots/skff_ff1/trace.txt $T/trace.txt && ok "live speed change (tfset ffspeed 6, the Android / web setting): 6x" || bad "live speed: $(grep 'fast-forward' $T/run.log | tr '\n' ' ')"

echo "== #33 fast-forward through a time travel with a transition (Free, X at 300 = Past, tiles): same state, same pictures"
ft() { cat tests/r11a_run_right.input; echo "300 tfpast down"; echo "302 tfpast up"; }
T=shots/skff_tr1; ft > $I/tr1.input; RSDK_TF_GAMEMODE=free RSDK_TRANS_STYLE=tiles play $T 480 $I/tr1.input 300,310,320,340,360,380
T=shots/skff_tr4; { ft; echo "280 Tab down"; echo "420 Tab up"; } > $I/tr4.input; RSDK_TF_GAMEMODE=free RSDK_TRANS_STYLE=tiles play $T 480 $I/tr4.input 300,310,320,340,360,380
grep -q "TF: swap frame=300" shots/skff_tr4/run.log && grep -q "transition start" shots/skff_tr4/run.log && ok "4x: the travel and its transition ran ($(grep -o 'transition end.*frames=[0-9]*' shots/skff_tr4/run.log))" || bad "transition: no swap / transition"
cmp -s shots/skff_tr1/trace.txt shots/skff_tr4/trace.txt && ok "4x: identical trace through the travel" || bad "travel: trace differs"
d=0; for f in shots/skff_tr1/frame*.png; do cmp -s $f shots/skff_tr4/$(basename $f) || d=1; done
[ $d = 0 ] && ok "4x: identical transition frames (the transition plays 4x faster on screen)" || bad "travel: screenshots differ"

echo "== #33 + #32: fast-forward through the act end, then skip: still the same score"
T=shots/skff_ffend; { r11; echo "320 Tab down"; echo "800 Tab up"; echo "900 start down"; echo "902 start up"; } > $I/ffend.input; play $T 1800 $I/ffend.input
[ "$(sl $T R12A)" = "$(sl shots/skff_p900 R12A)" ] && [ "$(last $T Player.Score)/$(last $T Player.Lives)" = "$S0/$V0" ] && [ "$(loadat $T R12A)" = "$(loadat shots/skff_p900 R12A)" ] && ok "score/lives $S0/$V0, R12A at $(loadat $T R12A) as without fast-forward" || bad "ff + skip: $(last $T Player.Score)/$(last $T Player.Lives) R12A at $(loadat $T R12A)"

echo "== #33 audio: 60 fps pacing, fast-forward held for 1200 engine frames with music and sound effects: no stall / lock leak"
wavsec() { python3 -c "import os,sys; print('%.1f' % ((os.path.getsize(sys.argv[1]) - 44) / 4 / 44100))" "$1" 2>/dev/null || echo 0; }
T=shots/skff_audio; rm -f shots/skff_audio.wav
{ echo "200 right down"; for f in $(seq 230 37 1500); do echo "$f a down"; echo "$((f + 8)) a up"; done; echo "300 Tab down"; echo "1500 Tab up"; } > $I/audio.input
RSDK_SFX_LOG=1 PACE=60 TIMEOUT=60 RSDK_AUDIO_DUMP=$PWD/shots/skff_audio.wav play $T 1800 $I/audio.input
[ "$(grep -cE 'TF: audio (lock leak|stall)' $T/run.log)" = 0 ] && ok "no audio lock leak / stall logged ($(grep -c 'TF: sfx' $T/run.log) sound effects)" || bad "$(grep -E 'TF: audio' $T/run.log | head -2)"
# 1800 engine frames, 1200 of them at 4x: 600 + 300 shown frames = 15 s at 60 fps
s=$(wavsec shots/skff_audio.wav)
awk -v s=$s 'BEGIN{exit !(s >= 13 && s <= 22)}' && ok "audio ran the whole time: $s s of mixed audio for ~15 s of play (1800 engine frames)" || bad "audio: $s s of mixed audio"
grep -q "fast-forward off: 1200 engine frames in 300 shown frames" $T/run.log && ok "$(grep -o 'fast-forward off: .*' $T/run.log)" || bad "audio run: $(grep 'fast-forward' $T/run.log | tr '\n' ' ')"

echo "== settings: shipped defaults"
for f in tools/settings.dev.ini web/settings.web.ini tools/native/settings.native.ini; do
  grep -q '^FastForwardSpeed=4$' $f && grep -q '^SkipActEnd=true$' $f && grep -q '^KeyFastForward=43$' $f && grep -q '^PadFastForward=-2$' $f && ok "$f: FastForwardSpeed=4 SkipActEnd=true Tab / RT" || bad "$f: defaults"
done
[ "$(grep -c '^FastForwardSpeed=' web/settings.web.ini tools/native/settings.native.ini | grep -c ':1$')" = 2 ] && ok "web / native ini: one FastForwardSpeed key (the page and the app set it by name)" || bad "duplicate FastForwardSpeed keys"
grep -q "fast-forward 4x (key 43, pad -2), skip act end on" shots/skff_nopress/run.log && ok "engine reads them: $(grep -o 'fast-forward 4x.*' shots/skff_nopress/run.log)" || bad "engine settings line"

exit $fail
