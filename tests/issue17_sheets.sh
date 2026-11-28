#!/bin/bash
# rip / wind contact sheets + GIFs (#17), R12A running right (swap at 540) and left (swap at 620), live and frozen.
# usage: TF_DIR=tf17 tools/remote.sh 'tests/issue17_sheets.sh "wind rip" "1 0" [step]'
set -u
cd "$(dirname "$0")/.."
STYLES=${1:-"wind rip"}; LIVES=${2:-"1 0"}; STEP=${3:-2}
tools/setup.sh >/dev/null 2>&1  # remote.sh rsync --delete drops game/settings.ini
O=shots/issue17; mkdir -p $O
for st in $STYLES; do for lv in $LIVES; do
  mode=$([ "$lv" = 1 ] && echo live || echo frozen)
  for d in right left; do
    if [ $d = right ]; then S=540; inp=tests/r12a_trans.input; else S=620; inp=tests/r12a_trans_left.input; fi
    out=$O/run_${st}_${d}_$mode
    STAGE_POS=4 RSDK_TRANS_STYLE=$st RSDK_TRANS_LIVE=$lv tools/play.sh $out $((S + 60)) $inp $(seq -s, $((S - 2)) $STEP $((S + 44))) >/dev/null
    echo "$st $d $mode: $(grep -E 'transition (start|end)' $out/run.log | sed 's/TF: //' | tr '\n' ' ')"
    python3 tools/trans_sheet.py $out $O/${st}_running_${d}_$mode "R12A running $d, $st ($mode), swap at frame $S" 6 >/dev/null
    rm -rf $out
  done
done; done
