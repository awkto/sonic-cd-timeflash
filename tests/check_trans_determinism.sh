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
RSDK_TRANS_STYLE=instant tools/play.sh shots/tdet_instant 920 tests/r11a_trans.input >/dev/null
grep -q "transition start" shots/tdet_instant/run.log && { echo "instant: a transition started"; fail=1; } || echo "instant: hard cut (no transition)"
for st in tiles dither radial blinds rip wind sweep; do
  for r in a b; do RSDK_TRANS_STYLE=$st tools/play.sh shots/tdet_${st}_$r 920 tests/r11a_trans.input $SHOTS >/dev/null || exit 1; done
  grep -q "transition start" shots/tdet_${st}_a/run.log || { echo "$st: no transition started"; fail=1; }
  diff -q shots/tdet_${st}_a/trace.txt shots/tdet_${st}_b/trace.txt >/dev/null && echo "$st trace: IDENTICAL" || { echo "$st trace: DIFFERENT"; fail=1; }
  diff -q shots/tdet_${st}_a/trace.txt shots/tdet_instant/trace.txt >/dev/null && echo "$st trace == instant swap trace" || { echo "$st trace differs from the instant swap"; fail=1; }
  for f in shots/tdet_${st}_a/frame*.png; do
    cmp -s "$f" shots/tdet_${st}_b/$(basename "$f") || { echo "$st $(basename "$f"): DIFFERENT"; fail=1; }
  done
done
# rip (#15), wind (#17) and sweep (#18): running right (R12A) and running left, twice each; default direction is AGAINST Sonic's travel
# (right -> sweeps rtl, left -> sweeps ltr); and the TransitionRipDir overrides
SR=$(seq -s, 536 6 590); SL=$(seq -s, 616 6 670)
for st in rip wind sweep; do
  for v in "right tests/r12a_trans.input 600 $SR rtl" "left tests/r12a_trans_left.input 680 $SL ltr"; do
    set -- $v; d=$1; inp=$2; ex=$3; shots=$4; want=$5
    for r in a b; do STAGE_POS=4 RSDK_TRANS_STYLE=$st tools/play.sh shots/tdet_${st}12_${d}_$r $ex $inp $shots >/dev/null || exit 1; done
    grep -q "transition start.*$st=$want" shots/tdet_${st}12_${d}_a/run.log && echo "$st running $d: direction $want" || { echo "$st running $d: wrong direction"; fail=1; }
    diff -q shots/tdet_${st}12_${d}_a/trace.txt shots/tdet_${st}12_${d}_b/trace.txt >/dev/null && echo "$st $d trace: IDENTICAL" || { echo "$st $d trace: DIFFERENT"; fail=1; }
    for f in shots/tdet_${st}12_${d}_a/frame*.png; do
      cmp -s "$f" shots/tdet_${st}12_${d}_b/$(basename "$f") || { echo "$st $d $(basename "$f"): DIFFERENT"; fail=1; }
    done
  done
  for m in "reverse ltr right" "rtl rtl right" "ltr ltr left" "reverse rtl left"; do
    set -- $m; inp=tests/r12a_trans.input; ex=600; [ $3 = left ] && { inp=tests/r12a_trans_left.input; ex=680; }
    STAGE_POS=4 RSDK_TRANS_STYLE=$st RSDK_TRANS_RIPDIR=$1 tools/play.sh shots/tdet_${st}12_o >/dev/null $ex $inp
    grep -q "transition start.*$st=$2" shots/tdet_${st}12_o/run.log && echo "$st RipDir=$1 running $3: $2" || { echo "$st RipDir=$1 running $3: wrong direction"; fail=1; }
  done
done
[ $fail = 0 ] && echo "transition determinism: OK"
exit $fail
