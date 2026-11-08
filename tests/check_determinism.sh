#!/bin/bash
# Runs the R11A run-right test twice and checks that trace and screenshots are identical.
# usage: tools/remote.sh 'tests/check_determinism.sh'   (or run directly where the game is built)
set -u
cd "$(dirname "$0")/.."
SHOTS=200,260,320,335,350,380,450
for r in a b; do tools/play.sh shots/det_$r 480 tests/r11a_run_right.input $SHOTS || exit 1; done
fail=0
diff shots/det_a/trace.txt shots/det_b/trace.txt >/dev/null && echo "trace: IDENTICAL ($(wc -l < shots/det_a/trace.txt) lines)" || { echo "trace: DIFFERENT"; fail=1; }
for f in shots/det_a/frame*.png; do
  cmp -s "$f" shots/det_b/$(basename "$f") && echo "$(basename "$f"): identical" || { echo "$(basename "$f"): DIFFERENT"; fail=1; }
done
md5sum shots/det_a/*.png shots/det_a/trace.txt shots/det_b/*.png shots/det_b/trace.txt
exit $fail
