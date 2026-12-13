#!/bin/bash
# #73 the play rules (No boss, Sidekick flight assist off): the plumbing. [TimeFlash] NoBoss / NoFlightAssist in settings.ini (and the env
# RSDK_TF_NOBOSS / RSDK_TF_NOFLIGHTASSIST), per save slot in TimeFlashSaves.ini ([SlotN] NoBoss=1 / NoFlightAssist=1), shown by RSDK_SLOT_DUMP,
# written by the app's SaveSlots.java as by the engine, pushed as the script globals TimeFlash.NoBoss / NoFlightAssist, live (`tfset`),
# kept by a locked slot. Unset rules change nothing: with BASE=<dir with a build of v0.9.12 / main> the traces of an act end in the
# classic, rings and future-less modes are byte for byte the same as main's.
# usage: tools/remote.sh 'tests/check_rules.sh'      (BASE=~/tf-base tests/check_rules.sh to also compare with main; needs a JDK 11+)
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
gp() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
jdump() { java android/menus/src/main/java/dev/awkto/timeflash/SaveSlots.java game "$@"; }
edump() { grep '^TF: slots last=\|^TF: slot [1-8] ' "$1/run.log" | sed 's/^TF: //'; }
I=shots/ru_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_SLOT_DUMP=1
printf '100 gprint TimeFlash.NoBoss\n100 gprint TimeFlash.NoFlightAssist\n' > $I/gp.input

echo "== the settings"
for f in tools/native/settings.native.ini web/settings.web.ini tools/settings.dev.ini; do
  grep -q "^NoBoss=false" $f && grep -q "^NoFlightAssist=false" $f && ok "$f: NoBoss=false, NoFlightAssist=false" || bad "$f: no NoBoss / NoFlightAssist keys"
done
T=shots/ru_def; RSDK_TF_NATIVESTART="new 1 classic" play $T 120 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)" = 0/0 ] && ok "unset: both globals 0" || bad "default globals $(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)"
! grep -q "^NoBoss\|^NoFlightAssist" game/TimeFlashSaves.ini && ok "unset: no rule key in the sidecar" || bad "sidecar has a rule key: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"
rm -f game/TimeFlashSaves.ini game/SData.bin
sed -i 's/^NoBoss=.*/NoBoss=true/' game/settings.ini
T=shots/ru_ini; RSDK_TF_NATIVESTART="new 1 classic" play $T 120 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)" = 1/0 ] && ok "settings.ini NoBoss=true: new game, globals 1/0" || bad "ini globals $(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)"
grep -q '^NoBoss=true' game/settings.ini && ok "settings.ini keeps the value after the run" || bad "settings.ini lost NoBoss: $(grep NoBoss game/settings.ini)"
sed -i 's/^NoBoss=.*/NoBoss=false/' game/settings.ini
T=shots/ru_cont; RSDK_TF_NATIVESTART="continue 1" play $T 120 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)" = 1/0 ] && ok "continue: the slot's NoBoss=1 wins over settings.ini (false)" || bad "continue globals $(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)"
rm -f game/TimeFlashSaves.ini game/SData.bin
T=shots/ru_env; RSDK_TF_NOBOSS=1 RSDK_TF_NOFLIGHTASSIST=1 RSDK_TF_NATIVESTART="new 2 free" play $T 120 $I/gp.input
[ "$(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)" = 1/1 ] && ok "env RSDK_TF_NOBOSS / RSDK_TF_NOFLIGHTASSIST: new game, globals 1/1" || bad "env globals $(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)"

echo "== RSDK_SLOT_DUMP and the app's reader (SaveSlots.java)"
T=shots/ru_dump; RSDK_TF_NATIVESTART="continue 2" play $T 60
edump $T > $I/engine.txt; jdump > $I/java.txt
diff -q $I/engine.txt $I/java.txt >/dev/null && ok "the same lines from the engine and Java" || { bad "dump differs:"; diff $I/engine.txt $I/java.txt; }
grep -q "^slot 2 .* mode=free done=0 noboss=1 noflightassist=1$" $I/java.txt && ok "slot 2: noboss=1 noflightassist=1 in the dump" || bad "dump: $(grep '^slot 2' $I/java.txt)"
jdump rules 2 0 1 >/dev/null
grep -A8 '^\[Slot2\]' game/TimeFlashSaves.ini | grep -q '^NoBoss' && bad "NoBoss still in the sidecar after the app turned it off" || ok "the app turned No boss off: key gone"
jdump | grep -q "^slot 2 .*noboss=0 noflightassist=1$" && ok "the app reads noboss=0 noflightassist=1" || bad "after rules: $(jdump | grep '^slot 2')"
T=shots/ru_dump2; RSDK_TF_NATIVESTART="continue 2" play $T 120 $I/gp.input
[ "$(edump $T | grep '^slot 2' | sed 's/ secs=[0-9]*//')" = "$(jdump | grep '^slot 2' | sed 's/ secs=[0-9]*//')" ] && ok "the engine reads what the app wrote" || bad "engine: $(edump $T | grep '^slot 2')"
[ "$(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)" = 0/1 ] && ok "continue 2: the app's rules reach the script globals (0/1)" || bad "globals $(gp $T TimeFlash.NoBoss)/$(gp $T TimeFlash.NoFlightAssist)"
jdump mode 2 rings >/dev/null
jdump | grep -q "^slot 2 .*mode=rings .*noflightassist=1$" && ok "Change mode keeps the rules" || bad "mode change: $(jdump | grep '^slot 2')"
jdump delete 2 >/dev/null
grep -A8 '^\[Slot2\]' game/TimeFlashSaves.ini >/dev/null 2>&1 && bad "slot 2 section still in the sidecar" || ok "Delete drops the slot's section with its rules"

echo "== live: tfset rules / noboss / noflightassist, a running slot keeps its own"
rm -f game/TimeFlashSaves.ini game/SData.bin
printf '100 tfset rules 3\n110 gprint TimeFlash.NoBoss\n110 gprint TimeFlash.NoFlightAssist\n120 tfset noboss 0\n130 gprint TimeFlash.NoBoss\n' > $I/live.input
T=shots/ru_live; STAGE_LIST=1 STAGE_POS=0 RSDK_TF_NATIVEFRONT=0 TF_MODE=ini play $T 200 $I/live.input
[ "$(grep 'TH: gprint .* TimeFlash.NoBoss=' $T/run.log | sed 's/.*=//' | tr '\n' ' ')" = "1 0 " ] && [ "$(gp $T TimeFlash.NoFlightAssist)" = 1 ] && ok "quick play: tfset rules 3 -> 1/1, tfset noboss 0 -> 0" || bad "live: $(grep 'TH: gprint' $T/run.log | tr '\n' ' ')"
grep -q '^NoFlightAssist=true' game/settings.ini && ok "a live change is written back to settings.ini" || bad "settings.ini: $(grep -n 'NoBoss\|NoFlightAssist' game/settings.ini | tr '\n' ' ')"
cp tools/settings.dev.ini game/settings.ini; sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
printf '100 tfset rules 0\n110 gprint TimeFlash.NoBoss\n' > $I/locked.input
T=shots/ru_locked; RSDK_TF_NOBOSS=1 RSDK_TF_NATIVESTART="new 3 classic" play $T 200 $I/locked.input
[ "$(gp $T TimeFlash.NoBoss)" = 1 ] && grep -q "TF: rules kept: this save slot is locked" $T/run.log && ok "a running save slot keeps its rules (the live change is refused)" || bad "locked: $(gp $T TimeFlash.NoBoss) $(grep 'rules' $T/run.log | tr '\n' ' ')"

echo "== unset rules: nothing changes (traces against main)"
if [ -n "${BASE:-}" ]; then
  { echo "400 global SpecialStage.TimeStones 5"; echo "400 global Good_Future_List 1"; echo "400 teleport 10250 470 0"; echo "400 right down"
    echo "540 start down"; echo "542 start up"; echo "260 A down"; echo "264 A up"; echo "280 A down"; echo "284 A up"; } | sort -n > $I/same.input
  SAME=$PWD/$I/same.input
  for m in classic rings free modern original; do
    for d in . "$BASE"; do
      (cd "$d" && cp tools/settings.dev.ini game/settings.ini && env -u RSDK_TF_NATIVEFRONT -u TF_MODE STAGE_LIST=1 STAGE_POS=0 RSDK_TF_GAMEMODE=$m tools/play.sh shots/ru_same_$m 1500 $SAME >/dev/null)
    done
    cmp -s "$BASE/shots/ru_same_$m/trace.txt" shots/ru_same_$m/trace.txt && ok "$m: act 1 end, jumps: trace identical to main ($(wc -l < shots/ru_same_$m/trace.txt) lines, $(awk 'NR>2 && $4!=p {printf "%s ", $4; p=$4}' shots/ru_same_$m/trace.txt))" || bad "$m: trace differs from main"
  done
  # the same through the native front (a new game, a continue)
  for d in . "$BASE"; do
    (cd "$d" && cp tools/settings.dev.ini game/settings.ini && sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini && rm -f game/SData.bin game/TimeFlashSaves.ini
     STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_TF_NATIVESTART="new 1 free" tools/play.sh shots/ru_same_nat 1500 $SAME >/dev/null)
  done
  cmp -s "$BASE/shots/ru_same_nat/trace.txt" shots/ru_same_nat/trace.txt && ok "native new game (Free): trace identical to main" || bad "native: trace differs from main"
else
  echo "        (set BASE=<dir with a build of main> to compare the traces)"
fi

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
