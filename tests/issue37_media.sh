#!/bin/bash
# Screenshots for the continuity fixes (#37 #38 #40 #41): every frame around each travel, for tools/issue37_sheet.py.
# usage: tools/remote.sh 'tests/issue37_media.sh shots/issue37/after'   (run the same on a checkout of the old code for "before")
set -u
cd "$(dirname "$0")/.."
O=${1:-shots/issue37/after}; mkdir -p $O
r() { seq -s, $1 $2; }
STAGE_POS=4  tools/play.sh $O/loop  340 tests/ct_loop.input  $(r 284 334) >/dev/null
STAGE_POS=4  tools/play.sh $O/swing 360 tests/ct_swing.input $(r 318 356) >/dev/null
STAGE_POS=14 tools/play.sh $O/glass 345 tests/ct_glass.input 229,259,289,300,319,322,326,331,336,340 >/dev/null
tools/play.sh $O/spring 345 tests/ct_spring.input $(r 246 290) >/dev/null
echo "media in $O"
