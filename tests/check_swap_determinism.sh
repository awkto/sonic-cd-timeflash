#!/bin/bash
# Runs the R11A debug-swap test twice and checks that trace and screenshots are identical.
# usage: tools/remote.sh 'tests/check_swap_determinism.sh'
set -u
cd "$(dirname "$0")/.."
SHOTS=759,760,761,799,800,844,845,879,880
for r in a b; do tools/play.sh shots/sdet_$r 960 tests/r11a_debug_swap.input $SHOTS || exit 1; done
fail=0
diff shots/sdet_a/trace.txt shots/sdet_b/trace.txt >/dev/null && echo "trace: IDENTICAL ($(wc -l < shots/sdet_a/trace.txt) lines)" || { echo "trace: DIFFERENT"; fail=1; }
for f in shots/sdet_a/frame*.png; do
  cmp -s "$f" shots/sdet_b/$(basename "$f") && echo "$(basename "$f"): identical" || { echo "$(basename "$f"): DIFFERENT"; fail=1; }
done
exit $fail
