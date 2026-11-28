#!/bin/bash
# Black-old-side check (#16): R12A rip + tiles, live, screenshots every 2 frames around where the old side went black; prints the
# number of pure-black pixels in the old-side half of each shot. usage: tools/remote.sh 'tests/issue16_sheet.sh <outdir>'
set -u
cd "$(dirname "$0")/.."
O=${1:-shots/issue16/after}; mkdir -p "$O"
for st in rip tiles; do
  STAGE_POS=4 RSDK_TRANS_STYLE=$st tools/play.sh $O/run_$st 600 tests/r12a_trans.input $(seq -s, 548 4 584) >/dev/null
  python3 tools/trans_sheet.py $O/run_$st $O/r12a_${st}_live "R12A $st live" 4 >/dev/null
done
