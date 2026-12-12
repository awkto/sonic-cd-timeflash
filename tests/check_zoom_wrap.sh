#!/bin/bash
# Zoom out in the vertical wrap sections (Tidal Tempest 2 and 3): their Vertical Wrap objects move Sonic and the camera up 2048
# lines once the top of the view is past 2047. A zoomed view used to stop 2304 - H from the top, never wrap, and Sonic fell
# through the bottom and died. Sonic is dropped into the shaft and falls for a while at every zoom level; checks:
#   - he never dies, and wraps as often as at the default level;
#   - every wrap moves him up 2048 lines (a taller view reaches the threshold a few frames later: Sonic sits lower in it);
#   - the camera wraps with him: the view's top never goes below the default level's lowest top (2304 - 240 + one fall step).
# usage: tools/remote.sh 'tests/check_zoom_wrap.sh'
set -u
cd "$(dirname "$0")/.."
OUT=shots/zoomwrap; mkdir -p $OUT
fail=0
ok()  { echo "ok:   $*"; }
bad() { echo "FAIL: $*"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
# trace columns: 4 stage 7 px 8 py 15 yscroll 18 player state
wraps() { awk 'NR>1 && p-$8>1000{n++} {p=$8} END{print n+0}' "$1"; }
for c in "R42B:25:384:1500:1200" "R43C:28:1400:1700:600"; do
  IFS=: read -r ST POS X Y F <<< "$c"
  printf '60 teleport %s %s\n' "$X" "$Y" > $OUT/$ST.input
  for z in 0 1 2; do STAGE_LIST=1 STAGE_POS=$POS RSDK_TF_ZOOM=$z play $OUT/$ST-$z "$F" $OUT/$ST.input; done
  w0=$(wraps $OUT/$ST-0/trace.txt)
  [ "$w0" -ge 1 ] && ok "$ST default: $w0 wraps" || bad "$ST default: no wrap (the shaft moved?)"
  for z in 1 2; do
    T=$OUT/$ST-$z/trace.txt
    d=$(grep -c Player_State_Death $T); w=$(wraps $T); ys=$(awk 'NR>1{if($15>m)m=$15} END{print m+0}' $T)
    [ "$d" = 0 ] && ok "$ST zoom $z: Sonic does not die" || bad "$ST zoom $z: Sonic dies ($d frames)"
    [ "$w" = "$w0" ] && ok "$ST zoom $z: $w wraps" || bad "$ST zoom $z: $w wraps, default $w0"
    j=$(awk 'NR>1 && p-$8>1000 && (p-$8<2000 || p-$8>2100){n++} {p=$8} END{print n+0}' $T)
    [ "$j" = 0 ] && ok "$ST zoom $z: every wrap is 2048 lines (plus the fall step)" || bad "$ST zoom $z: $j jumps that are not a wrap"
    [ "$ys" -le 2080 ] && ok "$ST zoom $z: lowest camera top $ys" || bad "$ST zoom $z: camera top went to $ys"
    grep -q "vertical wrap section entered" $OUT/$ST-$z/run.log && ok "$ST zoom $z: wrap section seen" || bad "$ST zoom $z: no wrap section in the log"
  done
done
echo "RESULT: $([ $fail = 0 ] && echo PASS || echo FAIL)"
exit $fail
