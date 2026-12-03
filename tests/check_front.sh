#!/bin/bash
# Front end phase 1 (#36): title, new game, load game with 8 save slots, mode lock, delete, extras (classic menus, original
# intro), boot skip and StartStage. Screenshots (the UI composited at 3x) are left in shots/fe_*/frameNNNNN.png.
# usage: tools/remote.sh 'tests/check_front.sh'      (needs the built game; about 2 minutes)
# Title entries: Continue (only with a last slot) / New game / Load game / Settings / Extras / Quit. Slot grid: 2 columns, slot N
# is item N-1 (left / right inside a row, up / down by rows).
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
loadat() { awk -v s="$2" 'NR>1 && $4==s {print $1; exit}' "$1/trace.txt"; }
gp() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
press() { echo "$1 $2 down"; echo "$(($1 + 2)) $2 up"; }
# the 8 ints of save slot N from SData.bin (slots 1-4 at SaveRAM[0..31], 5-8 at SaveRAM[4096..4127])
slot() { local b=$(( $1 <= 4 ? ($1 - 1) * 8 : 4096 + ($1 - 5) * 8 )); od -An -w32 -t d4 -j $((b * 4)) -N 32 game/SData.bin | tr -s ' ' | sed 's/^ //'; }
side() { awk -v s="[Slot$1]" '$0==s{f=1;next} /^\[/{f=0} f' game/TimeFlashSaves.ini | tr '\n' ' '; }
I=shots/fe_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini   # remote.sh rsync --delete drops it
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini

echo "== boot: straight to the TimeFlash title (no Sega logo / video / original title)"
T=shots/fe_boot; play $T 90 "" 40,89
grep -q "^TF: front end open" $T/run.log && ok "front end opened at boot" || bad "no front end at boot"
[ "$(awk 'NR>1 && $4 !~ /^[0-9]+$/' $T/trace.txt | wc -l)" = 0 ] && ok "no stage was loaded (no Title / Menu scene)" || bad "a stage loaded: $(awk 'NR>1 && $4 !~ /^[0-9]+$/{print $4}' $T/trace.txt | sort -u | tr '\n' ' ')"
[ -f $T/frame00089.png ] && [ "$(stat -c %s $T/frame00089.png)" -gt 1000000 ] && ok "screenshot is the 3x UI composite" || bad "no UI screenshot"

echo "== new game: slot 1, Free, Palmtree Panic 1; act 1 end saves (2 time stones, act 1 machine, score) and goes on to act 2"
{ press 60 a; press 100 a; press 130 down; press 150 a
  echo "400 global SpecialStage.TimeStones 5"; echo "400 global Good_Future_List 1"; echo "400 global Player.Score 12340"
  echo "400 teleport 10250 470 0"; echo "400 right down"; press 540 start
  echo "980 gprint TimeFlash.GameMode"; echo "980 gprint Options.GameMode"; echo "980 gprint Options.SaveSlot"; } > $I/new.input
T=shots/fe_new; play $T 1000 $I/new.input 80,115,145,300,980
grep -q "new game in slot 1, mode free -> stage list 1 position 0 (R11A)" $T/run.log && ok "new game in slot 1 (Free) -> R11A" || bad "new game: $(grep 'front end:' $T/run.log)"
[ "$(gp $T TimeFlash.GameMode)/$(gp $T Options.GameMode)/$(gp $T Options.SaveSlot)" = "3/1/0" ] && ok "playing: mode Free, MODE_SAVEGAME, script slot 0" || bad "globals $(gp $T TimeFlash.GameMode)/$(gp $T Options.GameMode)/$(gp $T Options.SaveSlot)"
[ -n "$(loadat $T R12A)" ] && ok "act 1 cleared, R12A loaded at frame $(loadat $T R12A)" || bad "R12A never loaded"
S1=$(slot 1); echo "     slot 1 = $S1 | $(side 1)"
[ "$(echo $S1 | awk '{print $1, $4, $5, $8, ($2 >= 3)}')" = "0 5 5 1 1" ] && ok "SData.bin slot 1: Sonic, next = R12A (4 + 1), stones 0b101, Good Future list 1, lives $(echo $S1 | awk '{print $2}')" || bad "slot 1: $S1"
[ "$(echo $S1 | awk '{print ($3 >= 12340)}')" = 1 ] && ok "score saved ($(echo $S1 | awk '{print $3}'))" || bad "score $(echo $S1 | awk '{print $3}')"
side 1 | grep -q "Mode=free" && ok "sidecar: slot 1 locked to free ($(side 1))" || bad "sidecar: $(side 1)"
grep -q "^LastSlot=1" game/TimeFlashSaves.ini && ok "sidecar: last slot 1" || bad "last slot: $(grep LastSlot game/TimeFlashSaves.ini)"

echo "== reload: Continue on the title, slot card, Load game > slot 1 > Continue = R12A in Free (the settings default is Rings)"
{ press 60 down; press 80 down; press 100 a; press 140 a; press 180 a
  echo "400 gprint TimeFlash.GameMode"; echo "400 gprint SpecialStage.TimeStones"; echo "400 gprint Good_Future_List"; echo "400 gprint Options.SaveSlot"; } > $I/load.input
T=shots/fe_load; play $T 420 $I/load.input 50,130,170,400
grep -q "continue slot 1, mode free -> stage list 1 position 4 (R12A)" $T/run.log && ok "loaded slot 1 -> R12A, Free" || bad "load: $(grep 'front end:' $T/run.log)"
[ "$(gp $T TimeFlash.GameMode)/$(gp $T SpecialStage.TimeStones)/$(gp $T Good_Future_List)/$(gp $T Options.SaveSlot)" = "3/5/1/0" ] && ok "mode, time stones, Good Future list restored" || bad "restored $(gp $T TimeFlash.GameMode)/$(gp $T SpecialStage.TimeStones)/$(gp $T Good_Future_List)"

echo "== mode lock: F5 while a save is played does not change its mode"
{ press 60 a; echo "300 F5 down"; echo "302 F5 up"; echo "330 gprint TimeFlash.GameMode"; } > $I/lock.input
T=shots/fe_lock; play $T 340 $I/lock.input 320
grep -q "continue slot 1" $T/run.log && ok "Continue (first title entry) played slot 1" || bad "continue: $(grep 'front end:' $T/run.log)"
grep -q "kept: this save slot is locked" $T/run.log && [ "$(gp $T TimeFlash.GameMode)" = 3 ] && ok "F5 refused, still Free" || bad "lock: $(grep 'game mode' $T/run.log | tail -2) $(gp $T TimeFlash.GameMode)"

echo "== slots 5-8: new game in slot 5 (Rings), act end saves at SaveRAM[4096]"
{ press 60 down; press 80 a; press 110 down; press 125 down; press 140 left; press 160 a; press 190 a
  echo "400 teleport 10250 470 0"; echo "400 right down"; press 540 start; } > $I/slot5.input
T=shots/fe_slot5; play $T 1000 $I/slot5.input 130,170
grep -q "new game in slot 5, mode rings" $T/run.log && ok "new game in slot 5 (Rings)" || bad "slot 5: $(grep 'front end:' $T/run.log)"
S5=$(slot 5); [ "$(echo $S5 | awk '{print $4}')" = 5 ] && ok "slot 5 at SaveRAM[4096]: next = R12A ($S5)" || bad "slot 5 = $S5"
[ "$(slot 1)" = "$S1" ] && ok "slot 1 untouched" || bad "slot 1 changed: $(slot 1)"
side 5 | grep -q "Mode=rings" && ok "sidecar: slot 5 Rings" || bad "sidecar 5: $(side 5)"

echo "== Load game cards, change mode (asks), delete (asks)"
# Load game: focus = last slot (5, item 4). Slot menu: Continue / Change mode / Delete / Cancel.
{ press 60 down; press 80 down; press 100 a                    # Load game
  press 140 a; press 160 down; press 175 a                       # slot 5 > Change mode
  press 205 down; press 220 down; press 235 a                    # Modern -> dialog
  press 260 right; press 275 a                                   # Switch
  press 310 a; press 330 down; press 345 down; press 360 a       # slot 5 > Delete -> dialog
  press 385 right; press 400 a; } > $I/manage.input              # Delete
T=shots/fe_manage; play $T 440 $I/manage.input 130,150,230,255,370,395,430
grep -q "slot 5 is now modern" $T/run.log && ok "slot 5 re-marked Modern after the confirmation" || bad "change mode: $(grep 'front end:' $T/run.log)"
grep -q "slot 5 deleted" $T/run.log && [ "$(slot 5 | awk '{print $4}')" = 0 ] && ok "slot 5 deleted after the confirmation" || bad "delete: $(slot 5)"
[ -z "$(side 5)" ] && ok "sidecar: slot 5 gone" || bad "sidecar 5 left: $(side 5)"

echo "== overwrite warning: New game on a used slot asks first"
{ press 60 a; press 100 left; press 115 a; press 150 a; } > $I/over.input
T=shots/fe_over; play $T 200 $I/over.input 150,190
grep -q "new game in slot" $T/run.log && bad "a new game started without the overwrite confirmation" || ok "Cancel (default) keeps slot 1"
[ "$(slot 1)" = "$S1" ] && ok "slot 1 unchanged" || bad "slot 1 changed"

echo "== Extras: Original intro runs the original Sega logo / title once"
# (slot 5 was the last slot and is deleted: no Continue entry now, Extras is the 4th entry)
{ for f in 60 72 84; do press $f down; done; press 110 a; press 140 a; } > $I/intro.input
T=shots/fe_intro; play $T 700 $I/intro.input 130,400,690
grep -q "front end: original title" $T/run.log && ok "original flow started" || bad "no original flow"
awk 'NR>1 && $2==0 && $4 !~ /^[0-9]+$/' $T/trace.txt | head -1 | grep -q . && ok "presentation stage loaded ($(awk 'NR>1 && $2==0 && $4 !~ /^[0-9]+$/{print $4}' $T/trace.txt | sort -u | tr '\n' ' '))" || bad "no presentation stage"

echo "== Extras: Classic menus on (asks) -> original title now and from the next boot; ClassicMenus=true written"
{ for f in 60 72 84; do press $f down; done; press 110 a; press 140 down; press 155 a; press 175 right; press 190 a; } > $I/classic.input
T=shots/fe_classic; play $T 500 $I/classic.input 130,170,185,480
grep -q "front end: original title" $T/run.log && ok "classic menus: original title loads" || bad "classic: no original flow"
grep -q "^ClassicMenus=true" game/settings.ini && ok "settings.ini ClassicMenus=true" || bad "settings.ini: $(grep ClassicMenus game/settings.ini)"
T=shots/fe_classic2; play $T 200 "" 190
grep -q "front end open" $T/run.log && bad "front end opened with ClassicMenus=true" || ok "next boot: no front end (original title)"
sed -i 's/^ClassicMenus=.*/ClassicMenus=false/' game/settings.ini
T=shots/fe_classic3; RSDK_TF_CLASSICMENUS=1 play $T 60 ""
grep -q "front end open" $T/run.log && bad "RSDK_TF_CLASSICMENUS=1 ignored" || ok "RSDK_TF_CLASSICMENUS=1 wins over the ini"

echo "== StartStage: a stage folder is still a quick play (no front end, no save slot)"
sed -i 's/^StartStage=.*/StartStage=R11A/' game/settings.ini
{ echo "100 gprint Options.GameMode"; } > $I/quick.input
T=shots/fe_quick; play $T 120 $I/quick.input
grep -q "quick start: StartStage=R11A" $T/run.log && ! grep -q "front end open" $T/run.log && ok "StartStage=R11A: straight into R11A" || bad "quick start: $(grep -E 'quick start|front end' $T/run.log)"
[ "$(gp $T Options.GameMode)" = 0 ] && ok "no save slot (Options.GameMode 0)" || bad "Options.GameMode $(gp $T Options.GameMode)"
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini

echo "== #70: Original is the fifth mode card (the unmodified time travel); a slot saved as debug (the old name) loads as Original"
{ press 60 a; press 110 a                                        # New game (no Continue: no last slot) -> first empty slot (2) -> mode cards
  for f in 140 155 170 185; do press $f down; done; press 205 a; } > $I/orig.input   # Rings -> Free -> Modern -> Classic -> Original
T=shots/fe_orig; play $T 400 $I/orig.input 120,200,390
grep -q "new game in slot 2, mode original" $T/run.log && ok "new game in slot 2 (Original)" || bad "original: $(grep 'front end:' $T/run.log)"
side 2 | grep -q "Mode=original" && ok "sidecar: slot 2 Original" || bad "sidecar 2: $(side 2)"
grep -q "TF: game mode original" $T/run.log && ok "engine plays it as original" || bad "engine mode: $(grep 'game mode' $T/run.log | tail -1)"
awk -v s="[Slot2]" '$0==s{f=1} /^\[/&&$0!=s{f=0} f&&/^Mode=/{$0="Mode=debug"} {print}' game/TimeFlashSaves.ini > $I/saves.ini && cp $I/saves.ini game/TimeFlashSaves.ini
{ press 60 a; } > $I/orig2.input                                  # Continue (last slot = 2 now)
T=shots/fe_orig2; play $T 200 $I/orig2.input
grep -q "continue slot 2, mode original" $T/run.log && ok "sidecar Mode=debug continues as Original" || bad "old name: $(grep 'front end:' $T/run.log)"

grep -h "SCRIPT ERROR\|Data/Scripts.*error" shots/fe_*/run.log | head -3 | grep -q . && bad "script errors" || ok "no script errors"
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
