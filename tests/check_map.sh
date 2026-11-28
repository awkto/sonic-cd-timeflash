#!/bin/bash
# Level map (#26): opening the map must not change the game. Runs tests/obj_continuity.input (R11A: rings, a badnik, a monitor,
# Present <-> Past swaps) without and with `<frame> map` lines (the harness self test: open, every period of the act, draw every
# object with its period's scripts, render chunks at every mip level and the backdrop, close) at several moments, and compares
# the traces and screenshots. Each self test also compares a hash of the engine state before / after.
# usage: tools/remote.sh 'tests/check_map.sh'
set -u
cd "$(dirname "$0")/.."
SHOTS=300,560,600,700,800,900
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
mkdir -p shots/issue26
IN=shots/issue26/map_open.input
{ cat tests/obj_continuity.input; printf '# map self tests: Present before anything, Past just after a swap, Present after the swaps\n250 map\n590 map\n700 map\n800 map\n870 map\n'; } > $IN
export RSDK_TF_GAMEMODE=${RSDK_TF_GAMEMODE:-rings}
play shots/issue26/nomap 920 tests/obj_continuity.input $SHOTS
play shots/issue26/map 920 $IN $SHOTS
fail=0
diff shots/issue26/nomap/trace.txt shots/issue26/map/trace.txt >/dev/null && echo "trace: IDENTICAL ($(wc -l < shots/issue26/map/trace.txt) lines)" || { echo "trace: DIFFERENT"; fail=1; }
for f in shots/issue26/nomap/frame*.png; do
  cmp -s "$f" shots/issue26/map/$(basename "$f") && echo "$(basename "$f"): identical" || { echo "$(basename "$f"): DIFFERENT"; fail=1; }
done
n=$(grep -c "map selftest total" shots/issue26/map/run.log)
same=$(grep "map selftest total" shots/issue26/map/run.log | grep -c SAME)
echo "self tests: $n run, state hash unchanged in $same"
[ "$n" -ge 5 ] && [ "$n" = "$same" ] || fail=1
grep "TF: map" shots/issue26/map/run.log | grep -v "map open" | head -60
echo "RESULT: $([ $fail = 0 ] && echo PASS || echo FAIL)"
exit $fail
