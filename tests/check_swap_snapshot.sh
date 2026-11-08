#!/bin/bash
# Correctness gate for the per-period snapshots (issue #8): the snapshot swap must give the same result as the old reload swap.
# Runs each swap test twice (snapshots / RSDK_SWAP_RELOAD=1), with state hashing on, then compares
#   - the per-frame trace, - the screenshots, - the state hashes taken just before and after ProcessStartupObjects of every swap.
# usage: tools/remote.sh 'tests/check_swap_snapshot.sh'
set -u
cd "$(dirname "$0")/.."
fail=0
run() { # name input exit shots [stage pos]
  export STAGE_POS=${5:-0}
  RSDK_SWAP_HASH=1 tools/play.sh shots/gate_$1_snap $3 tests/$2.input $4 >/dev/null
  RSDK_SWAP_HASH=1 RSDK_SWAP_RELOAD=1 tools/play.sh shots/gate_$1_reload $3 tests/$2.input $4 >/dev/null
  a=shots/gate_$1_snap; b=shots/gate_$1_reload
  echo "== $1"
  grep -q "TF: snapshots ready" $a/run.log && echo "snapshot mode active" || { echo "snapshot mode NOT active"; fail=1; }
  grep -q "TF: snapshots ready" $b/run.log && { echo "reload run still used snapshots"; fail=1; }
  diff $a/trace.txt $b/trace.txt >/dev/null && echo "trace: IDENTICAL ($(wc -l < $a/trace.txt) lines)" || { echo "trace: DIFFERENT"; diff $a/trace.txt $b/trace.txt | head -5; fail=1; }
  for f in $a/frame*.png; do
    cmp -s "$f" $b/$(basename "$f") && echo "$(basename "$f"): identical" || { echo "$(basename "$f"): DIFFERENT"; fail=1; }
  done
  grep "TF: hash" $a/run.log > $a/hash.txt; grep "TF: hash" $b/run.log > $b/hash.txt
  echo "state hashes compared: $(wc -l < $a/hash.txt) lines"
  if diff $a/hash.txt $b/hash.txt > $a/hash.diff; then echo "state hashes: IDENTICAL"; else echo "state hashes: DIFFERENT ($(grep -c '^<' $a/hash.diff) lines), fields:"; grep '^<' $a/hash.diff | awk '{print $4,$5}' | sed 's/=.*//' | sort | uniq -c; fail=1; fi
}
run r11a r11a_debug_swap 960 759,760,761,799,800,844,845,879,880
run r31a r31a_debug_swap 500 259,260,261,329,330,331 10
run r13c r13c_debug_swap 500 259,260,261,329,330,331 8   # act 3: only Good/Bad Future
run stress swap_stress 1100 400,401,402,403,500,700,1000 10 # ~110 swaps in a row on R31
exit $fail
