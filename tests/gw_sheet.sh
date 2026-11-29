#!/bin/bash
# Contact sheets + GIFs of gameplay warps (issue #5) in shots/issue5/ (needs python3-pil on the build host).
# usage: tools/remote.sh 'tests/gw_sheet.sh [styles]'
set -u
cd "$(dirname "$0")/.."
STYLES=${1:-"tiles dither radial blinds"}
mkdir -p shots/issue5
F=332   # swap frame of tests/gw_flat.input with RunFrames=25
for st in $STYLES; do
  out=shots/issue5/run_flat_$st
  RSDK_TRANS_STYLE=$st RSDK_TF_RUNFRAMES=25 TF_MODE=gameplay tools/play.sh $out 420 tests/gw_flat.input $(seq -s, $((F-8)) 4 $((F+48))) >/dev/null
  echo "$st: $(grep 'transition end' $out/run.log | sed 's/TF: //')"
  python3 tools/trans_sheet.py $out shots/issue5/flat_$st "R11A gameplay warp to the Past, $st: swap at frame $F while running" 4 >/dev/null
done
# the first Past post of R11A (RunFrames=100): shots every 8 frames from the post to the warp
out=shots/issue5/run_post_past
RSDK_TF_RUNFRAMES=100 TF_MODE=gameplay tools/play.sh $out 520 tests/gw_past_short.input $(seq -s, 300 12 408),409,413,417,421,425,433,441,449,457 >/dev/null
python3 tools/trans_sheet.py $out shots/issue5/post_past "R11A: hit the first Past post, run 100 frames, warp (frame 409)" 4 >/dev/null
