#!/bin/bash
# Transition swap screenshots (#14): every style in R11A and R12A, a screenshot every 4 frames through the transition,
# then a contact sheet + GIF per run (tools/trans_sheet.py, needs python3-pil) in shots/issue14/.
# usage: tools/remote.sh 'tests/trans_sheets.sh [styles] [live]'   (default: all styles, live=1)
set -u
cd "$(dirname "$0")/.."
STYLES=${1:-"tiles dither radial blinds"}; LIVE=${2:-1}
mode=$([ "$LIVE" = 1 ] && echo live || echo frozen)
mkdir -p shots/issue14
for st in $STYLES; do
  for lv in r11a r12a; do
    if [ $lv = r11a ]; then S=860; export STAGE_POS=0; else S=540; export STAGE_POS=4; fi
    out=shots/issue14/run_${lv}_${st}_${mode}
    RSDK_TRANS_STYLE=$st RSDK_TRANS_LIVE=$LIVE tools/play.sh $out $((S + 60)) tests/${lv}_trans.input $(seq -s, $((S - 4)) 4 $((S + 44))) >/dev/null
    echo "$lv $st $mode: $(grep 'transition end' $out/run.log | sed 's/TF: //')"
    python3 tools/trans_sheet.py $out shots/issue14/${lv}_${st}_${mode} "$lv $st ($mode): swap at frame $S" 4 >/dev/null
  done
done
