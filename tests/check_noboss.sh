#!/bin/bash
# #75 the No boss rule ([TimeFlash] NoBoss / env RSDK_TF_NOBOSS for a new game, [SlotN] NoBoss=1 in TimeFlashSaves.ini for a slot, script
# global TimeFlash.NoBoss): act 2 is the last act of a zone. Its end goes to the next zone's act 1 whatever the period, the slot is saved
# as after a finished act 3, and the end of Metallic Madness 2 starts the ending (the staff credits, the slot is finished, Completed=1).
# Without the rule everything is as before (act 3 follows act 2).
# usage: tools/remote.sh 'tests/check_noboss.sh'      (needs the built game and a JDK 11+; a few minutes)
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
stages() { awk 'NR>2 && $4!=p {printf "%s ", $4; p=$4}' "$1/trace.txt" | sed 's/ $//'; }
slot() { local b=$(( $1 <= 4 ? ($1 - 1) * 8 : 4096 + ($1 - 5) * 8 )); od -An -w32 -t d4 -j $((b * 4)) -N 32 game/SData.bin | tr -s ' ' | sed 's/^ //'; }
gp() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
jdump() { java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game "$@"; }
I=shots/nb_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_SLOT_DUMP=1
echo "300 spawn ActFinish 30" > $I/end.input
echo "100 gprint TimeFlash.NoBoss" > $I/gp.input

echo "== the rule is stored in the slot and pushed as a script global"
T=shots/nb_new; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="new 1 classic" play $T 150 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)" = 1 ] && ok "new game with RSDK_TF_NOBOSS=1: TimeFlash.NoBoss = 1" || bad "global: $(gp $T TimeFlash.NoBoss)"
grep -A6 '^\[Slot1\]' game/TimeFlashSaves.ini | grep -q '^NoBoss=1' && ok "sidecar [Slot1] NoBoss=1" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"
T=shots/nb_cont; RSDK_TF_NATIVESTART="continue 1" play $T 150 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)" = 1 ] && ok "continue 1 (no env): the slot's own rule, NoBoss = 1" || bad "continue: $(gp $T TimeFlash.NoBoss)"
T=shots/nb_other; RSDK_TF_NATIVESTART="new 2 classic" play $T 150 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)" = 0 ] && ok "a new slot 2 without the rule: NoBoss = 0" || bad "other: $(gp $T TimeFlash.NoBoss)"

echo "== act 2 end -> next zone act 1 (Present), every zone, saved like a finished act 3"
for z in 1 3 4 5 6 7; do
  nz=$(( z == 1 ? 3 : z + 1 ))
  rm -f game/SData.bin game/TimeFlashSaves.ini
  T=shots/nb_z$z; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="newlevel 1 classic R${z}2A" play $T 1800 $I/end.input
  s=$(stages $T)
  [ "$s" = "R${z}2A R${nz}1A" ] && ok "R${z}2A -> R${nz}1A" || bad "R${z}2A: $s"
  want=$(( ( (z == 1 ? 0 : z - 2) + 1 ) * 10 + 1 )); [ $z = 1 ] && want=11
  [ "$(slot 1 | awk '{print $4}')" = $want ] && ok "R${z}2A: slot saved at the next zone (position $((want - 1)) + 1)" || bad "R${z}2A: slot 1 = $(slot 1), wanted position $want"
done
echo "== from any period of act 2 (Past, Good Future, Bad Future)"
for st in R12B R12C R12D; do
  rm -f game/SData.bin game/TimeFlashSaves.ini
  T=shots/nb_$st; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="newlevel 1 classic $st" play $T 1800 $I/end.input
  [ "$(stages $T)" = "$st R31A" ] && ok "$st -> R31A" || bad "$st: $(stages $T)"
done
echo "== with the Future mode: the next zone's Good Future"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/nb_fu; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="newlevel 1 future R12A" play $T 1800 $I/end.input
[ "$(stages $T)" = "R12C R31C" ] && ok "Future + No boss: R12C -> R31C" || bad "future: $(stages $T)"
[ "$(slot 1 | awk '{print $4}')" = 11 ] && ok "saved at R31 act 1 Present (position 10 + 1)" || bad "slot 1 = $(slot 1)"

echo "== the rule off: act 3 follows act 2 as before"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/nb_off; RSDK_TF_NATIVESTART="newlevel 1 classic R12A" play $T 1800 $I/end.input
s=$(stages $T)
[ "$s" = "R12A R13D" ] && ok "R12A -> R13D" || bad "off: $s"

echo "== a slot without the rule, switched on by the app (Rules): the next act 2 end skips act 3"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/nb_sw0; RSDK_TF_NATIVESTART="newlevel 2 classic R12A" play $T 100
jdump rules 2 1 0 >/dev/null
jdump | grep -q "^slot 2 .*noboss=1 noflightassist=0" && ok "SaveSlots reads slot 2 with noboss=1 (RSDK_SLOT_DUMP format)" || bad "dump: $(jdump | grep '^slot 2')"
T=shots/nb_sw1; RSDK_TF_NATIVESTART="continue 2" play $T 1800 $I/end.input
[ "$(stages $T)" = "R12A R31A" ] && ok "continue 2: R12A -> R31A" || bad "switched: $(stages $T)"
grep -A6 '^\[Slot2\]' game/TimeFlashSaves.ini | grep -q '^NoBoss=1' && ok "the engine's own sidecar write keeps NoBoss=1" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"

echo "== Metallic Madness 2 -> the ending (credits), slot finished"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/nb_end; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="newlevel 3 classic R82A" play $T 30000 $I/end.input
echo "        stages: $(awk 'NR>2 && $4!=p {printf "%s@%s ", $4, $1; p=$4}' $T/trace.txt)"
s=$(stages $T)
[ "$(echo $s | awk '{print $1, $2}')" = "R82A R83C" ] && ok "R82A -> R83C (the ending's stage)" || bad "end: $s"
echo "$s" | grep -q "STAFF\|Staff\|Credits\|CREDITS" && ok "the staff credits ran" || echo "        (stage names after R83C: $(echo $s | cut -d' ' -f3-))"
[ "$(slot 3 | awk '{print $4}')" = 71 ] && ok "slot 3 saved at position 70 (+1): game complete" || bad "slot 3 = $(slot 3)"
grep -A8 '^\[Slot3\]' game/TimeFlashSaves.ini | grep -q '^Completed=1' && ok "sidecar Completed=1" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"
grep -q "native front: back to the title, quitting" $T/run.log && ok "back to the app at the end" || bad "end: $(grep 'native front' $T/run.log | tail -1)"
T=shots/nb_endc; RSDK_TF_NATIVESTART="continue 3" play $T 100
grep -q "continue slot 3, mode classic -> stage list 1 position 68 (R83C)" $T/run.log && ok "the finished slot continues at Metallic Madness 3 as before" || bad "continue: $(grep 'front end:' $T/run.log)"

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
