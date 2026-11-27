#!/bin/bash
# Transition swap (#14): runs the R11A transition test twice per style and checks trace + screenshots are identical,
# and that the trace (gameplay) is identical to an instant swap at the same frame (the transition is visual only).
# usage: tools/remote.sh 'tests/check_trans_determinism.sh'
set -u
cd "$(dirname "$0")/.."
SHOTS=$(seq -s, 860 6 900)
fail=0
mkdir -p shots; grep -v LShift tests/r11a_trans.input > shots/instant_trans.input
tools/play.sh shots/tdet_instant 920 shots/instant_trans.input >/dev/null
for st in tiles dither radial blinds; do
  for r in a b; do RSDK_TRANS_STYLE=$st tools/play.sh shots/tdet_${st}_$r 920 tests/r11a_trans.input $SHOTS >/dev/null || exit 1; done
  grep -q "transition start" shots/tdet_${st}_a/run.log || { echo "$st: no transition started"; fail=1; }
  diff -q shots/tdet_${st}_a/trace.txt shots/tdet_${st}_b/trace.txt >/dev/null && echo "$st trace: IDENTICAL" || { echo "$st trace: DIFFERENT"; fail=1; }
  diff -q shots/tdet_${st}_a/trace.txt shots/tdet_instant/trace.txt >/dev/null && echo "$st trace == instant swap trace" || { echo "$st trace differs from the instant swap"; fail=1; }
  for f in shots/tdet_${st}_a/frame*.png; do
    cmp -s "$f" shots/tdet_${st}_b/$(basename "$f") || { echo "$st $(basename "$f"): DIFFERENT"; fail=1; }
  done
done
[ $fail = 0 ] && echo "transition determinism: OK"
exit $fail
