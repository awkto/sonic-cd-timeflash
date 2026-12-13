#!/bin/bash
# The native front engine mode ([TimeFlash] NativeFront=true, the Android app): the app draws the title and the save slots
# itself, so the engine never shows its own front end. NativeStart starts one slot game (new / continue / level select), the
# original intro or the classic menus; wherever the TimeFlash title would open (the pause menu's Exit, game over) the engine
# quits instead. Also: the app's Java slot reader (android/.../SaveSlots.java, run with `java`) reads the saves exactly as the
# engine does (RSDK_SLOT_DUMP=1 lines), and its Delete / Change mode are what the engine then sees.
# usage: tools/remote.sh 'tests/check_native.sh'      (needs the built game and a JDK 11+; about a minute)
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
press() { echo "$1 $2 down"; echo "$(($1 + 2)) $2 up"; }
last() { tail -1 "$1/trace.txt" | awk '{print $1}'; }
loadat() { awk -v s="$2" 'NR>1 && $4==s {print $1; exit}' "$1/trace.txt"; }
gp() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
edump() { grep '^TF: slots last=\|^TF: slot [1-8] ' "$1/run.log" | sed 's/^TF: //'; }
jdump() { java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game "$@"; }
slot() { local b=$(( $1 <= 4 ? ($1 - 1) * 8 : 4096 + ($1 - 5) * 8 )); od -An -w32 -t d4 -j $((b * 4)) -N 32 game/SData.bin | tr -s ' ' | sed 's/^ //'; }
command -v java >/dev/null || { echo "  FAIL: no java (apt install openjdk-17-jdk-headless)"; exit 1; }
I=shots/nf_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_SLOT_DUMP=1

echo "== nothing to start: the engine quits at once, no front end"
T=shots/nf_none; RSDK_TF_NATIVESTART= play $T 300
grep -q "native front: nothing to start, quitting" $T/run.log && [ "$(last $T)" -lt 20 ] && ! grep -q "^TF: front end open" $T/run.log \
  && ok "quit at frame $(last $T), no TimeFlash title" || bad "no quit: last frame $(last $T) $(grep 'native front' $T/run.log)"

echo "== new game in slot 1 (Free) straight from NativeStart, act 1 end saves, then the pause menu's Exit quits"
{ echo "400 global SpecialStage.TimeStones 5"; echo "400 global Good_Future_List 1"; echo "400 global Player.Score 12340"
  echo "400 teleport 10250 470 0"; echo "400 right down"; press 540 start; echo "800 right up"; echo "900 gprint TimeFlash.GameMode"
  press 1000 start; press 1060 down; press 1075 down; press 1090 a; } > $I/new.input
T=shots/nf_new; RSDK_TF_NATIVESTART="new 1 free" play $T 1500 $I/new.input 300,1050,1100
grep -q "new game in slot 1, mode free -> stage list 1 position 0 (R11A)" $T/run.log && ok "NativeStart=new 1 free -> R11A in Free" || bad "new: $(grep 'front end:\|native front' $T/run.log)"
! grep -q "^TF: front end open" $T/run.log && ok "the TimeFlash title never opened" || bad "the front end opened"
[ -n "$(loadat $T R12A)" ] && [ "$(gp $T TimeFlash.GameMode)" = 3 ] && ok "act 1 cleared (R12A at $(loadat $T R12A)), still Free" || bad "no R12A / mode $(gp $T TimeFlash.GameMode)"
grep -q "native front: back to the title, quitting" $T/run.log && [ "$(last $T)" -lt 1300 ] && ok "pause > Exit: quit to the app at frame $(last $T) (no title)" \
  || bad "exit: last frame $(last $T) $(grep 'native front' $T/run.log | tail -1)"
grep -q "^LastSlot=1" game/TimeFlashSaves.ini && grep -q "^PlayTime=[1-9]" game/TimeFlashSaves.ini && ok "sidecar: last slot 1, play time kept on the quit ($(grep '^PlayTime' game/TimeFlashSaves.ini | head -1))" || bad "sidecar: $(cat game/TimeFlashSaves.ini | tr '\n' ' ')"

echo "== the app's Java reader agrees with the engine"
# slot 3: a finished game (stage position 70 = past Metallic Madness 3), slot 6: Rings at Tidal Tempest 2, a special stage first;
# slot 2: a save from the original menus (no sidecar mode)
python3 - <<'EOF'
import struct
f = open('game/SData.bin', 'r+b')
def put(slot, vals):
    base = (slot - 1) * 8 if slot <= 4 else 4096 + (slot - 5) * 8
    f.seek(base * 4); f.write(struct.pack('<8i', *vals))
put(3, [0, 7, 987650, 71, 127, 6, 1000000, 0x3FFF])
put(6, [0, 2, 4200, 80 + 25 + 1, 0b0010011, 2, 50000, 0b1010])
put(2, [0, 3, 100, 11, 0, 0, 50000, 0])
f.close()
EOF
printf '[Slot3]\nMode=classic\nPlayTime=7322\nLastPeriod=2\nLastSaved=1\n[Slot6]\nMode=rings\nPlayTime=65\nLastPeriod=0\nLastSaved=2\nCompleted=1\n' >> game/TimeFlashSaves.ini
T=shots/nf_dump; RSDK_TF_NATIVESTART="continue 1" play $T 60
jdump > $I/java.txt; edump $T > $I/engine.txt
if diff -q $I/engine.txt $I/java.txt >/dev/null && [ "$(wc -l < $I/java.txt)" = 9 ]; then ok "same 9 lines from the engine and Java"; else bad "dump differs:"; diff $I/engine.txt $I/java.txt; fi
sed -n 's/^/        /p' $I/java.txt
grep -q "^slot 3 zone=-1 .* mode=classic done=1" $I/java.txt && grep -q "^slot 6 zone=2 act=2 special=1 stones=3 .*mode=rings done=1" $I/java.txt \
  && grep -q "^slot 2 .* mode=none done=0" $I/java.txt && grep -q "^slot 1 zone=0 act=2 .*mode=free done=0" $I/java.txt \
  && ok "finished game / Completed=1 / original-menus save / slot 1 read as expected" || bad "fields: $(cat $I/java.txt | tr '\n' '|')"

echo "== continue and level select from NativeStart"
T=shots/nf_cont; RSDK_TF_NATIVESTART="continue 1" play $T 300 "" 290
grep -q "continue slot 1, mode free -> stage list 1 position 4 (R12A)" $T/run.log && ok "continue 1 -> R12A" || bad "continue: $(grep 'front end:\|native front' $T/run.log)"
{ echo "290 gprint Player.Lives"; echo "290 gprint SpecialStage.TimeStones"; } > $I/lvl.input
T=shots/nf_level; RSDK_TF_NATIVESTART="level 3 R31A" play $T 300 $I/lvl.input 290
grep -q "continue slot 3, mode classic -> stage list 1 position 10 (R31A)" $T/run.log && [ "$(gp $T Player.Lives)/$(gp $T SpecialStage.TimeStones)" = 7/127 ] \
  && ok "level 3 R31A: Collision Chaos 1 in Classic with the slot's 7 lives and 7 stones" || bad "level: $(grep 'front end:\|native front' $T/run.log) $(gp $T Player.Lives)/$(gp $T SpecialStage.TimeStones)"
T=shots/nf_newlevel; RSDK_TF_NATIVESTART="newlevel 4 free R41A" play $T 300 "" 290
grep -q "new game in slot 4, mode free -> stage list 1 position 20 (R41A)" $T/run.log && ok "newlevel 4 free R41A: a new Free game from Tidal Tempest 1" || bad "newlevel: $(grep 'front end:\|native front' $T/run.log)"
[ "$(slot 4 | awk '{print $4}')" = 21 ] && ok "slot 4 continues at Tidal Tempest 1 (stage position 20 + 1 saved)" || bad "slot 4 = $(slot 4)"
T=shots/nf_empty; RSDK_TF_NATIVESTART="continue 7" play $T 300
grep -q "native front: NativeStart slot is empty, quitting" $T/run.log && ok "continue on an empty slot quits" || bad "empty: $(grep 'native front' $T/run.log)"

echo "== the app's Delete / Change mode, as the engine then sees them"
jdump mode 3 free >/dev/null; jdump delete 4 >/dev/null
T=shots/nf_after; RSDK_TF_NATIVESTART="continue 3" play $T 300
grep -q "continue slot 3, mode free" $T/run.log && ok "slot 3 changed to Free by the app is played in Free" || bad "mode change: $(grep 'front end:' $T/run.log)"
grep -q "^TF: slot 4 empty" $T/run.log && [ "$(slot 4 | awk '{print $2, $4}')" = "3 0" ] && ok "slot 4 deleted by the app: empty for the engine" || bad "delete: $(grep '^TF: slot 4' $T/run.log) $(slot 4)"
grep -q "^TF: slot 6 .*done=1" $T/run.log && grep -A6 '^\[Slot6\]' game/TimeFlashSaves.ini | grep -q '^Completed=1' && ok "Completed=1 survives the app's and the engine's sidecar writes" || bad "Completed lost: $(cat game/TimeFlashSaves.ini | tr '\n' ' ')"

echo "== #71: the slot menu's Change mode to Original (#70), and back: the app shows it and the engine plays it"
jdump mode 3 original >/dev/null
jdump | grep -q "^slot 3 .*mode=original" && ok "the app reads slot 3 back as original" || bad "app read: $(jdump | grep '^slot 3')"
T=shots/nf_orig; RSDK_TF_NATIVESTART="continue 3" play $T 300
grep -q "continue slot 3, mode original" $T/run.log && grep -q "^TF: game mode original" $T/run.log && ok "slot 3 switched to Original plays in Original" \
  || bad "original: $(grep 'front end:\|game mode' $T/run.log | tr '\n' ' ')"
jdump mode 3 debug >/dev/null
jdump | grep -q "^slot 3 .*mode=original" && ok "the old name debug is stored and shown as original" || bad "debug alias: $(jdump | grep '^slot 3')"
jdump mode 3 classic >/dev/null
T=shots/nf_orig2; RSDK_TF_NATIVESTART="continue 3" play $T 300
grep -q "continue slot 3, mode classic" $T/run.log && ok "switched back to Classic" || bad "back: $(grep 'front end:' $T/run.log)"

echo "== game over: back to the app, not to the title"
{ echo "250 global Player.Lives 1"; echo "250 teleport 3000 1600 0"; } > $I/over.input
T=shots/nf_over; RSDK_TF_NATIVESTART="continue 1" play $T 1500 $I/over.input
grep -q "native front: back to the title, quitting" $T/run.log && ! grep -q "^TF: front end open" $T/run.log && ok "game over: quit at frame $(last $T)" \
  || bad "game over: last frame $(last $T) $(grep 'native front' $T/run.log | tail -1)"

echo "== intro: the original Sega logo and title, quit when it would go on"
{ for f in $(seq 300 60 1500); do press $f start; done; } > $I/intro.input
T=shots/nf_intro; RSDK_TF_NATIVESTART=intro play $T 1600 $I/intro.input 200
grep -q "native front: original intro" $T/run.log && grep -q "native front: end of the intro, quitting" $T/run.log && ok "intro ran, quit at frame $(last $T)" \
  || bad "intro: last frame $(last $T) $(grep 'native front' $T/run.log | tr '\n' ' ')"

echo "== classic menus: NativeStart empty + ClassicMenus = the original menus, no quit"
T=shots/nf_classic; RSDK_TF_CLASSICMENUS=1 RSDK_TF_NATIVESTART= play $T 400
[ "$(last $T)" = 399 ] && ! grep -q "native front: .*quitting" $T/run.log && ok "still running at frame 399 (the original title)" || bad "classic: last $(last $T) $(grep 'native front' $T/run.log)"

echo "== a slot game with ClassicMenus on still ends back in the app (not in the original menus)"
{ press 300 start; press 360 down; press 375 down; press 390 a; } > $I/exit.input
T=shots/nf_classic_slot; RSDK_TF_CLASSICMENUS=1 RSDK_TF_NATIVESTART="continue 1" play $T 800 $I/exit.input
grep -q "continue slot 1" $T/run.log && grep -q "native front: back to the title, quitting" $T/run.log && ok "pause > Exit quit at frame $(last $T)" \
  || bad "classic slot: last $(last $T) $(grep 'native front\|front end:' $T/run.log | tr '\n' ' ')"

echo "== without NativeFront nothing changes: the TimeFlash title"
T=shots/nf_off; RSDK_TF_NATIVEFRONT=0 play $T 60
grep -q "^TF: front end open" $T/run.log && ok "front end opened as before" || bad "front end missing"

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
