#!/bin/bash
# Contact sheets of the object continuity cases (issue #9) in shots/issue9/ (needs python3-pil on the build host).
# usage: tools/remote.sh 'tests/obj_sheets.sh'
set -u
cd "$(dirname "$0")/.."
mkdir -p shots/issue9
S=559,580,581,584,622,645,750,780,840,862
for m in world off; do
  RSDK_OBJ_CONT=$m tools/play.sh shots/issue9/sheet_cont_$m 900 tests/obj_continuity.input $S >/dev/null
  python3 tools/trans_sheet.py shots/issue9/sheet_cont_$m shots/issue9/continuity_$m \
    "R11A ObjectContinuity=$m: 559 Present (row taken, monitor broken) | 582 swap to Past | 620 back | 640-683 and 745-783 try again" 5 >/dev/null
done
tools/play.sh shots/issue9/sheet_plat 480 tests/obj_platform.input $(seq -s, 332 4 352),$(seq -s, 392 4 412),$(seq -s, 452 4 472) >/dev/null
python3 tools/trans_sheet.py shots/issue9/sheet_plat shots/issue9/platform "R11A/B vertical platform: swaps at 340 (Past), 400 (Present), 460 (Past) while riding it" 6 >/dev/null
RSDK_TF_RUNFRAMES=100 TF_MODE=both tools/play.sh shots/issue9/sheet_gen 740 tests/obj_generator.input 300,322,330,360,400,421,560,657,658,700,722,730 >/dev/null
python3 tools/trans_sheet.py shots/issue9/sheet_gen shots/issue9/generator "Generator destroyed in the Past (322), F1 to the Present (420), Future post warp -> Good Future (658), F2 to the Past (720)" 4 >/dev/null
ls shots/issue9/*.png
