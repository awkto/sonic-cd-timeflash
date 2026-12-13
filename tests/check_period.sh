#!/bin/bash
# #79 the single-period modes: GameMode=future (the Good Future, see check_future.sh), past, present, badfuture. One time period only, no time
# travel by post, button or debug key. A new game starts in R11B / R11A / R11D, an act end goes on in the same period (act 3 has only a Good and
# a Bad Future: the Bad Future mode plays the Bad one, Past and Present the one the game chose: the Bad one unless both machines of the zone
# were destroyed), the save keeps the vanilla Present position, level select maps to the period, a slot switches mode both ways, the names
# goodfuture / good / bad are read, and No boss still ends the game after Metallic Madness 2.
# usage: tools/remote.sh 'tests/check_period.sh'      (needs the built game and a JDK 11+; a few minutes)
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
jdump() { java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game "$@"; }
I=shots/pe_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_SLOT_DUMP=1
echo "300 spawn ActFinish 30" > $I/end.input
# mode, period, letter of the first act-1 / act-2 stage, act 3 stage, letter in the next zone
for row in "past 1 B D" "present 0 A D" "badfuture 3 D D"; do
  set -- $row; m=$1; per=$2; L=$3; a3=$4
  echo "== $m: period $per ($L), act 3 R13$a3"
  rm -f game/SData.bin game/TimeFlashSaves.ini
  printf '100 gprint TimeFlash.Period\n100 gprint TimeFlash.Travel\n' > $I/gp.input
  T=shots/pe_new_$m
  RSDK_TF_NATIVESTART="new 1 $m" play $T 150 $I/gp.input
  grep -q "new game in slot 1, mode $m -> stage list 1 position $per (R11$L)" $T/run.log && ok "new 1 $m -> R11$L" || bad "new: $(grep 'front end:' $T/run.log)"
  [ "$(gp $T TimeFlash.Period)/$(gp $T TimeFlash.Travel)" = "$per/0" ] && ok "TimeFlash.Period $per, no travel HUD" || bad "globals $(gp $T TimeFlash.Period)/$(gp $T TimeFlash.Travel)"
  [ "$(slot 1 | awk '{print $4}')" = 1 ] && ok "slot saved at the vanilla position 0 (+1)" || bad "slot 1 = $(slot 1)"
  grep -q "^Mode=$m" game/TimeFlashSaves.ini && ok "sidecar Mode=$m" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"
  for step in "R11A R12$L 5" "R12A R13$a3 10" "R13$a3 R31$L 11"; do
    set -- $step; from=$1; to=$2; pos=$3
    # a level select into the Present of the act: played in the period (act 3: as asked, any period keeps the stage it names)
    rm -f game/SData.bin game/TimeFlashSaves.ini
    T=shots/pe_end_${m}_$from; RSDK_TF_NATIVESTART="newlevel 1 $m $from" play $T 1800 $I/end.input
    s=$(stages $T)
    [ "$(echo $s | awk '{print $2}')" = "$to" ] && ok "$from: $s" || bad "$from: $s (wanted -> $to)"
    [ "$(slot 1 | awk '{print $4}')" = $pos ] && ok "$from: saved position $((pos - 1)) (+1), the next act's Present" || bad "$from: slot 1 = $(slot 1) (wanted $pos)"
  done
  echo "  -- level select, no travel (debug keys 1-4, buttons)"
  for pair in "R31A R31$L" "R32D R32$L" "R72B R72$L"; do
    set -- $pair
    rm -f game/SData.bin game/TimeFlashSaves.ini
    T=shots/pe_lvl_${m}_$1; RSDK_TF_NATIVESTART="newlevel 2 $m $1" play $T 120
    [ "$(stages $T)" = "$2" ] && ok "$1 -> $2" || bad "$1: $(stages $T)"
  done
  rm -f game/SData.bin game/TimeFlashSaves.ini
  { echo "300 teleport 3400 520 0"; press 330 tfpast; press 360 tffuture; press 390 tfpresent; press 420 F1; press 450 F2; press 480 F3; press 510 F4; } > $I/notravel.input
  T=shots/pe_nt_$m; DEBUG_SWAP=1 RSDK_TF_NATIVESTART="new 1 $m" play $T 600 $I/notravel.input
  [ "$(stages $T)" = "R11$L" ] && ok "stayed in R11$L through X / Y / B and F1-F4" || bad "left R11$L: $(stages $T)"
done

echo "== Past: the machine's credit is the usual one (Transporter), the other periods earn none"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/pe_cred; RSDK_TF_NATIVESTART="newlevel 1 present R11A" play $T 1800 $I/end.input
[ "$(slot 1 | awk '{print $8}')" = 0 ] && ok "Present: act 1 end earns no Good Future credit" || bad "present credit: $(slot 1)"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/pe_cred2; RSDK_TF_NATIVESTART="newlevel 1 badfuture R11A" play $T 1800 $I/end.input
[ "$(slot 1 | awk '{print $8}')" = 0 ] && ok "Bad Future: act 1 end earns no Good Future credit" || bad "bad future credit: $(slot 1)"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/pe_cred3; RSDK_TF_NATIVESTART="newlevel 1 past R11A" play $T 1800 $I/end.input
[ "$(slot 1 | awk '{print $8}')" = 0 ] && ok "Past: act 1 end without destroying the machine earns none" || bad "past credit: $(slot 1)"
rm -f game/SData.bin game/TimeFlashSaves.ini
{ echo "300 global Transporter_Destroyed 1"; echo "300 spawn ActFinish 30"; } > $I/pend.input
T=shots/pe_cred4; RSDK_TF_NATIVESTART="newlevel 1 past R11A" play $T 1800 $I/pend.input
[ "$(slot 1 | awk '{print $8 % 4}')" = 0 ] && echo "        (the credit bit is set by the machine's own script: not testable by a spawned act end: $(slot 1 | awk '{print $8}'))"
grep -q "Transporter_Destroyed" mod/TimeFlash/Data/Scripts/Global/ActFinish.txt && ok "Past: ActFinish takes the credit of acts 1 and 2 from Transporter_Destroyed as always (#55)" || bad "ActFinish changed"

echo "== names: future = goodfuture = good, bad = badfuture; the sidecar and the app agree"
for pair in "goodfuture future" "good future" "bad badfuture" "past past" "present present"; do
  set -- $pair
  rm -f game/SData.bin game/TimeFlashSaves.ini
  RSDK_TF_NATIVESTART="new 1 classic" tools/play.sh shots/pe_seed 30 >/dev/null
  sed -i "s/^Mode=.*/Mode=$1/" game/TimeFlashSaves.ini
  T=shots/pe_name_$1; RSDK_TF_NATIVESTART="continue 1" play $T 60
  grep -q "continue slot 1, mode $2 " $T/run.log && ok "sidecar Mode=$1 plays as $2" || bad "Mode=$1: $(grep 'front end:' $T/run.log)"
  jdump | grep -q "^slot 1 .*mode=$2 " && ok "SaveSlots reads Mode=$1 as $2" || bad "app: $(jdump | grep '^slot 1')"
done

echo "== a slot switched between the modes continues in the right period"
rm -f game/SData.bin game/TimeFlashSaves.ini
T=shots/pe_sw1; RSDK_TF_NATIVESTART="newlevel 3 past R11A" play $T 1800 $I/end.input      # saved at R12 act 2 Present (4 + 1)
for pair in "badfuture 7 R12D" "present 4 R12A" "future 6 R12C" "past 5 R12B" "classic 4 R12A"; do
  set -- $pair
  jdump mode 3 $1 >/dev/null
  T=shots/pe_sw_$1; RSDK_TF_NATIVESTART="continue 3" play $T 60
  grep -q "continue slot 3, mode $1 -> stage list 1 position $2 ($3)" $T/run.log && ok "slot 3 switched to $1: $3" || bad "$1: $(grep 'front end:' $T/run.log)"
done

echo "== No boss: the ending after Metallic Madness 2 in the other periods"
for row in "present R82A R83C" "badfuture R82A R83D" "past R82A R83C"; do
  set -- $row
  rm -f game/SData.bin game/TimeFlashSaves.ini
  T=shots/pe_end_nb_$1; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="newlevel 3 $1 $2" play $T 30000 $I/end.input
  s=$(stages $T)
  [ "$(echo $s | awk '{print $2}')" = "$3" ] && echo "$s" | grep -q Credits && [ "$(slot 3 | awk '{print $4}')" = 71 ] && ok "$1 + No boss: $s, slot finished" || bad "$1 + No boss: $s / $(slot 3)"
done

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
