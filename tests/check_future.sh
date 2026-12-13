#!/bin/bash
# #74 the Future play mode (Good Future zones only): a new game starts in R11C, an act end goes R11C -> R12C -> R13C -> R31C (the zone
# after the last act 3), a level select opens the Good Future of the act asked for, there is no travel by post, button or debug key,
# the save keeps the vanilla Present position (a slot switched to another mode continues in a Present), the act's Good Future is
# credited in the slot, and a slot continues correctly after a mode change (both ways).
# usage: tools/remote.sh 'tests/check_future.sh'      (needs the built game; a few minutes)
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
press() { echo "$1 $2 down"; echo "$(($1 + 2)) $2 up"; }
stages() { awk 'NR>2 && $4!=p {printf "%s ", $4; p=$4}' "$1/trace.txt" | sed 's/ $//'; }
slot() { local b=$(( $1 <= 4 ? ($1 - 1) * 8 : 4096 + ($1 - 5) * 8 )); od -An -w32 -t d4 -j $((b * 4)) -N 32 game/SData.bin | tr -s ' ' | sed 's/^ //'; }
gp() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
I=shots/fu_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_SLOT_DUMP=1
# the act's results at frame 300 (the capsule / sign post spawn the same object: Object[30]), the fade to the next act follows
echo "300 spawn ActFinish 30" > $I/end.input

echo "== a new game starts in the Good Future of Palmtree Panic 1, the slot keeps the vanilla position"
T=shots/fu_new; RSDK_TF_NATIVESTART="new 1 future" play $T 200
grep -q "new game in slot 1, mode future -> stage list 1 position 2 (R11C)" $T/run.log && ok "new 1 future -> R11C" || bad "new: $(grep 'front end:' $T/run.log)"
[ "$(slot 1 | awk '{print $4}')" = 1 ] && ok "slot 1 holds position 0 (+1): the Present of act 1" || bad "slot 1 = $(slot 1)"
grep -q '^Mode=future' game/TimeFlashSaves.ini && ok "sidecar Mode=future" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"

echo "== act ends: R11C -> R12C -> R13C -> R31C (Good Future after Good Future)"
for step in "R11A R12C 5" "R12A R13C 9" "R13C R31C 11"; do
  set -- $step; from=$1; to=$2; pos=$3
  rm -f game/SData.bin game/TimeFlashSaves.ini
  T=shots/fu_end_$from; RSDK_TF_NATIVESTART="newlevel 1 future $from" play $T 1800 $I/end.input
  s=$(stages $T)
  [ "$s" = "$(echo "$s" | awk -v t=$to '{print $1, t}')" ] && ok "$from: $s" || bad "$from: $s (wanted -> $to)"
  [ "$(slot 1 | awk '{print $4}')" = $pos ] && ok "$from: saved position $((pos - 1)) (+1) = the next act's Present" || bad "$from: slot 1 = $(slot 1) (wanted position $pos)"
done
# Good Future credits of acts 1 and 2 (bits 0 and 1 of the zone's pair)
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/fu_cred1; RSDK_TF_NATIVESTART="newlevel 1 future R11A" play $T 1800 $I/end.input
c1=$(slot 1 | awk '{print $8 % 4}')
T=shots/fu_cred2; RSDK_TF_NATIVESTART="continue 1" play $T 1800 $I/end.input
c2=$(slot 1 | awk '{print $8 % 4}')
[ "$c1" = 1 ] && [ "$c2" = 3 ] && ok "Good Future list: act 1 earns bit 0 ($c1), act 2 bit 1 ($c2): the zone's Good Future" || bad "Good Future list after act 1 / 2: $c1 / $c2"

echo "== the last zone's way on and the ending is unchanged by the mode: Metallic Madness 2 -> 3"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/fu_mm; RSDK_TF_NATIVESTART="newlevel 1 future R82A" play $T 1800 $I/end.input
s=$(stages $T); [ "$s" = "$(echo "$s" | awk '{print $1, "R83C"}')" ] && ok "R82A (level select, played as R82C) -> R83C: $s" || bad "MM: $s"

echo "== level select plays the Good Future of the act asked for"
for pair in "R31A R31C" "R32D R32C" "R43D R43C" "R72B R72C"; do
  set -- $pair
  rm -f game/SData.bin game/TimeFlashSaves.ini
  T=shots/fu_lvl_$1; RSDK_TF_NATIVESTART="newlevel 2 future $1" play $T 120
  [ "$(stages $T)" = "$2" ] && ok "$1 -> $2" || bad "$1: $(stages $T)"
done

echo "== no travel: posts are scenery, the TimeFlash buttons and the debug keys do nothing"
rm -f game/SData.bin game/TimeFlashSaves.ini
{ echo "300 teleport 3400 520 0"; echo "300 global TimeFlash.Credits 5"; press 330 tfpast; press 360 tffuture; press 390 tfpresent; press 420 F1; press 450 F2; press 480 F4
  echo "520 gprint TimeFlash.GameMode"; echo "520 gprint TimeFlash.Request"; echo "520 gprint Warp.Destination"; echo "520 gprint TimeFlash.Travel"; } > $I/notravel.input
T=shots/fu_nt; DEBUG_SWAP=1 RSDK_TF_NATIVESTART="new 1 future" play $T 600 $I/notravel.input
[ "$(stages $T)" = "R11C" ] && ok "stayed in R11C through X / Y / B and F1 / F2 / F4: $(stages $T)" || bad "left R11C: $(stages $T)"
[ "$(gp $T TimeFlash.GameMode)" = 5 ] && [ "$(gp $T TimeFlash.Travel)" = 0 ] && ok "TimeFlash.GameMode 5, no travel HUD (Travel 0)" || bad "globals: $(gp $T TimeFlash.GameMode) $(gp $T TimeFlash.Travel)"
! grep -q "TF: swap\|TF: warp" $T/run.log && ok "no swap or warp logged" || bad "swap: $(grep 'TF: swap\|TF: warp' $T/run.log | head -2)"
# a post touched: walk through the Future / Past posts of R11C (the other modes warp or give credits there)
T=shots/fu_post; RSDK_TF_NATIVESTART="new 1 future" play $T 20
echo "     (post scenery: FuturePost / PastPost scripts only act below mode 3)"
grep -q "TimeFlash.GameMode < 3" mod/TimeFlash/Data/Scripts/Global/FuturePost.txt && grep -q "TimeFlash.GameMode < 3" mod/TimeFlash/Data/Scripts/Global/PastPost.txt && ok "post scripts: mode 5 is scenery" || bad "post scripts changed"

echo "== a slot switched from Future to another mode, and back: continues correctly"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/fu_s1; RSDK_TF_NATIVESTART="newlevel 3 future R12A" play $T 1800 $I/end.input      # saved: R13 act 3 Present position (8) + 1
[ "$(slot 3 | awk '{print $4}')" = 9 ] && ok "slot 3 saved at the R13 position 8 (+1)" || bad "slot 3 = $(slot 3)"
T=shots/fu_s2; RSDK_TF_NATIVESTART="continue 3" play $T 100
grep -q "continue slot 3, mode future -> stage list 1 position 8 (R13C)" $T/run.log && ok "continue in Future: R13C" || bad "continue future: $(grep 'front end:' $T/run.log)"
java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game mode 3 classic >/dev/null
T=shots/fu_s3; RSDK_TF_NATIVESTART="continue 3" play $T 100
grep -q "continue slot 3, mode classic -> stage list 1 position 8 (R13C)" $T/run.log && ok "switched to Classic: R13C (Good, the first act 3 entry), mode classic" || bad "continue classic: $(grep 'front end:' $T/run.log)"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/fu_s4; RSDK_TF_NATIVESTART="newlevel 4 classic R12A" play $T 1800 $I/end.input
s=$(stages $T)
java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game mode 4 future >/dev/null
T=shots/fu_s5; RSDK_TF_NATIVESTART="continue 4" play $T 100
echo "        classic R12A ended as: $s"
grep -q "continue slot 4, mode future -> stage list 1 position \(6\|8\|9\) " $T/run.log && ok "a Classic slot switched to Future continues in a Good Future: $(grep 'front end:' $T/run.log | sed 's/.*-> //')" || bad "continue future: $(grep 'front end:' $T/run.log)"
T=shots/fu_s6; RSDK_TF_NATIVESTART="newlevel 5 free R12A" play $T 2400 $I/end.input
java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game mode 5 future >/dev/null
T=shots/fu_s7; RSDK_TF_NATIVESTART="continue 5" play $T 100
grep -q "continue slot 5, mode future -> stage list 1 position 8 (R13C)" $T/run.log && ok "a Free slot at act 3 switched to Future: R13C" || bad "free -> future: $(grep 'front end:' $T/run.log)"

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
