#!/bin/bash
# Transition swap (#14, #19: F1-F4 use the current transition, TransitionStyle=instant is the hard cut): runs the R11A transition test twice per style and checks trace + screenshots are identical,
# and that the trace (gameplay) is identical to an instant swap at the same frame (the transition is visual only).
# usage: tools/remote.sh 'tests/check_trans_determinism.sh'
set -u
cd "$(dirname "$0")/.."
export STAGE_POS=0   # play.sh keeps the last stage in settings.ini
SHOTS=$(seq -s, 860 6 900)
fail=0
mkdir -p shots
# a run whose Xvfb did not come up ("x11 not available", no frames) is retried once
tp() { tools/play.sh "$@"; if grep -q "x11 not available" "$1/run.log" 2>/dev/null; then tools/play.sh "$@"; fi; }
RSDK_TRANS_STYLE=instant tp shots/tdet_instant 920 tests/r11a_trans.input >/dev/null
grep -q "transition start" shots/tdet_instant/run.log && { echo "instant: a transition started"; fail=1; } || echo "instant: hard cut (no transition)"
for st in tiles anchored dither radial blinds rip wind sweep warpstrip; do
  for r in a b; do RSDK_TRANS_STYLE=$st tp shots/tdet_${st}_$r 920 tests/r11a_trans.input $SHOTS >/dev/null || exit 1; done
  grep -q "transition start" shots/tdet_${st}_a/run.log || { echo "$st: no transition started"; fail=1; }
  diff -q shots/tdet_${st}_a/trace.txt shots/tdet_${st}_b/trace.txt >/dev/null && echo "$st trace: IDENTICAL" || { echo "$st trace: DIFFERENT"; fail=1; }
  diff -q shots/tdet_${st}_a/trace.txt shots/tdet_instant/trace.txt >/dev/null && echo "$st trace == instant swap trace" || { echo "$st trace differs from the instant swap"; fail=1; }
  for f in shots/tdet_${st}_a/frame*.png; do
    cmp -s "$f" shots/tdet_${st}_b/$(basename "$f") || { echo "$st $(basename "$f"): DIFFERENT"; fail=1; }
  done
done
# rip (#15), wind (#17), sweep (#18) and warpstrip (#45): running right (R12A) and running left, twice each; default direction is AGAINST Sonic's travel
# (right -> sweeps rtl, left -> sweeps ltr); and the TransitionRipDir overrides
SR=$(seq -s, 536 6 590); SL=$(seq -s, 616 6 670)
for st in rip wind sweep warpstrip; do
  for v in "right tests/r12a_trans.input 600 $SR rtl" "left tests/r12a_trans_left.input 680 $SL ltr"; do
    set -- $v; d=$1; inp=$2; ex=$3; shots=$4; want=$5
    for r in a b; do STAGE_POS=4 RSDK_TRANS_STYLE=$st tp shots/tdet_${st}12_${d}_$r $ex $inp $shots >/dev/null || exit 1; done
    grep -q "transition start.*$st=$want" shots/tdet_${st}12_${d}_a/run.log && echo "$st running $d: direction $want" || { echo "$st running $d: wrong direction"; fail=1; }
    diff -q shots/tdet_${st}12_${d}_a/trace.txt shots/tdet_${st}12_${d}_b/trace.txt >/dev/null && echo "$st $d trace: IDENTICAL" || { echo "$st $d trace: DIFFERENT"; fail=1; }
    for f in shots/tdet_${st}12_${d}_a/frame*.png; do
      cmp -s "$f" shots/tdet_${st}12_${d}_b/$(basename "$f") || { echo "$st $d $(basename "$f"): DIFFERENT"; fail=1; }
    done
  done
  for m in "reverse ltr right" "rtl rtl right" "ltr ltr left" "reverse rtl left"; do
    set -- $m; inp=tests/r12a_trans.input; ex=600; [ $3 = left ] && { inp=tests/r12a_trans_left.input; ex=680; }
    STAGE_POS=4 RSDK_TRANS_STYLE=$st RSDK_TRANS_RIPDIR=$1 tp shots/tdet_${st}12_o >/dev/null $ex $inp
    grep -q "transition start.*$st=$2" shots/tdet_${st}12_o/run.log && echo "$st RipDir=$1 running $3: $2" || { echo "$st RipDir=$1 running $3: wrong direction"; fail=1; }
  done
done
# #46 anchored: the flip front stays in the world. Running fast (R12A) it is left behind quickly; standing still both periods share
# the screen for seconds (old on the trailing side, new on the leading side) and it ends before the safety cap; turning round works
RSDK_TRANS_STYLE=anchored tp shots/tdet_anch_still 1450 tests/r11a_trans_still.input >/dev/null || exit 1
STAGE_POS=4 RSDK_TRANS_STYLE=anchored tp shots/tdet_anch_run 700 tests/r12a_trans.input >/dev/null || exit 1
RSDK_TRANS_STYLE=anchored tp shots/tdet_anch_turn 1200 tests/r11a_anch_turn.input >/dev/null || exit 1
af() { grep -o "transition end style=anchored live frames=[0-9]* ([a-z ]*, cap [0-9]*)" $1/run.log | grep -o "frames=[0-9]*" | cut -d= -f2; }
fr=$(af shots/tdet_anch_run); fs=$(af shots/tdet_anch_still); ft=$(af shots/tdet_anch_turn)
echo "anchored frames: running R12A ${fr:-?}, standing still ${fs:-?}, turn round ${ft:-?} (cap 300)"
[ -n "$fr" ] && [ "$fr" -lt 100 ] && echo "anchored running fast: left behind in $fr frames" || { echo "anchored running: ${fr:-no end}"; fail=1; }
[ -n "$fs" ] && [ "$fs" -ge 180 ] && [ "$fs" -le 300 ] && echo "anchored standing still: $fs frames (both periods on screen, then cleared before the cap)" || { echo "anchored still: ${fs:-no end}"; fail=1; }
[ -n "$ft" ] && [ "$ft" -le 300 ] && echo "anchored turn round: ended in $ft frames" || { echo "anchored turn: ${ft:-no end}"; fail=1; }
diff -q shots/tdet_anch_run/trace.txt <(STAGE_POS=4 RSDK_TRANS_STYLE=instant tp shots/tdet_anch_inst 700 tests/r12a_trans.input >/dev/null; cat shots/tdet_anch_inst/trace.txt) >/dev/null \
  && echo "anchored trace == instant swap trace (R12A)" || { echo "anchored trace differs from instant"; fail=1; }
# frozen mode and the instant fallback (#45: no time-warp art -> rip, with a log line)
for st in anchored warpstrip; do
  ex=960; [ $st = anchored ] && ex=1170 # #46: anchored can take up to its 300-frame cap
  RSDK_TRANS_STYLE=$st RSDK_TRANS_LIVE=0 tp shots/tdet_${st}_frozen $ex tests/r11a_trans.input >/dev/null || exit 1
  grep -q "transition end style=$st frozen" shots/tdet_${st}_frozen/run.log && echo "$st frozen: played to the end" || { echo "$st frozen: no transition end"; fail=1; }
  cmp -s <(head -n 921 shots/tdet_${st}_frozen/trace.txt) shots/tdet_instant/trace.txt || { echo "$st frozen: trace differs from instant"; fail=1; }
done
RSDK_TRANS_STYLE=warpstrip RSDK_TRANS_WARPSHEET=Data/Sprites/Global/NoSuchSheet.gif tp shots/tdet_warp_fb 920 tests/r11a_trans.input >/dev/null || exit 1
grep -q "warpstrip: no time-warp art.*using rip" shots/tdet_warp_fb/run.log && grep -q "transition start style=rip" shots/tdet_warp_fb/run.log \
  && echo "warpstrip without the art: falls back to rip (logged)" || { echo "warpstrip fallback: wrong"; fail=1; }
# #44 random pool: the picks come from their own RNG (seeded from RSDK_SEED under the harness): the same picks, trace and pictures
# twice, gameplay identical to instant swaps, never the same style twice in a row, another RSDK_TRANS_SEED gives other picks
POOL=tiles,anchored,wind,warpstrip; SP=$(seq -s, 864 12 1350)
RSDK_TRANS_STYLE=instant tp shots/tdet_pool_instant 1360 tests/pool_swaps.input >/dev/null || exit 1
for r in a b; do RSDK_TRANS_SPEED=normal RSDK_TRANS_STYLE=$POOL tp shots/tdet_pool_$r 1360 tests/pool_swaps.input $SP >/dev/null || exit 1; done
RSDK_TRANS_SPEED=normal RSDK_TRANS_STYLE=$POOL RSDK_TRANS_SEED=7 tp shots/tdet_pool_s7 1360 tests/pool_swaps.input >/dev/null || exit 1
picks() { grep -o "random transition: [a-z]*" $1/run.log | awk '{print $3}' | tr '\n' ' '; }
pa=$(picks shots/tdet_pool_a); pb=$(picks shots/tdet_pool_b); p7=$(picks shots/tdet_pool_s7)
echo "pool $POOL picks: $pa | seed 7: $p7"
[ "$(echo $pa | wc -w)" = 6 ] && echo "pool: 6 travels, 6 picks" || { echo "pool: $(echo $pa | wc -w) picks for 6 travels"; fail=1; }
[ "$pa" = "$pb" ] && echo "pool picks: IDENTICAL" || { echo "pool picks: DIFFERENT"; fail=1; }
echo $pa | tr ' ' '\n' | awk 'NF && $1 == prev { bad = 1 } { prev = $1 } END { exit bad }' && echo "pool: no style twice in a row" || { echo "pool: a style repeated"; fail=1; }
for w in $pa; do case ",$POOL," in *,$w,*) ;; *) echo "pool: picked $w outside the pool"; fail=1;; esac; done
[ "$pa" != "$p7" ] && echo "pool: another RSDK_TRANS_SEED gives other picks" || { echo "pool: the seed does not change the picks"; fail=1; }
diff -q shots/tdet_pool_a/trace.txt shots/tdet_pool_b/trace.txt >/dev/null && echo "pool trace: IDENTICAL" || { echo "pool trace: DIFFERENT"; fail=1; }
diff -q shots/tdet_pool_a/trace.txt shots/tdet_pool_instant/trace.txt >/dev/null && echo "pool trace == instant swap trace" || { echo "pool trace differs from instant"; fail=1; }
diff -q shots/tdet_pool_s7/trace.txt shots/tdet_pool_instant/trace.txt >/dev/null && echo "pool (seed 7) trace == instant swap trace" || { echo "pool seed 7 trace differs from instant"; fail=1; }
for f in shots/tdet_pool_a/frame*.png; do cmp -s "$f" shots/tdet_pool_b/$(basename "$f") || { echo "pool $(basename "$f"): DIFFERENT"; fail=1; }; done
[ $fail = 0 ] && echo "transition determinism: OK"
exit $fail
