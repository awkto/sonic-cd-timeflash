#!/bin/bash
# #72 the game's ending in a save slot: Metallic Madness 3's FadeScreen (spawned here, as Amy's script does after the boss)
# marks the slot finished (stage position 70 + 1 saved: "Game complete", Completed=1 in the sidecar), then the staff credits
# play for Sonic too (the mobile data has no ending videos), then the Tails unlock screen the first time (SaveRAM[36]),
# then the app (native front) / the title. A second finish: credits, no unlock screen.
# usage: tools/remote.sh 'tests/check_ending.sh'      (needs the built game; about a minute)
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
last() { tail -1 "$1/trace.txt" | awk '{print $1}'; }
stages() { awk 'NR>1 && $4!=p {printf "%s@%s ", $4, $1; p=$4}' "$1/trace.txt"; }
ram() { od -An -t d4 -j $(($1 * 4)) -N 4 game/SData.bin | tr -d ' '; }
slot() { local b=$(( $1 <= 4 ? ($1 - 1) * 8 : 4096 + ($1 - 5) * 8 )); od -An -w32 -t d4 -j $((b * 4)) -N 32 game/SData.bin | tr -s ' ' | sed 's/^ //'; }
I=shots/end_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
rm -f game/SData.bin game/SGame.bin game/TimeFlashSaves.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1 RSDK_SLOT_DUMP=1
# FadeScreen at frame 200, next to Sonic; the credits run to their end (turbo)
echo "200 spawn FadeScreen 1000" > $I/fade.input

echo "== first finish (slot 6, Classic): slot complete, credits, Tails unlock screen, back to the app"
T=shots/end_first; RSDK_TF_NATIVESTART="newlevel 6 classic R83C" play $T 30000 $I/fade.input 150,1500,6000
echo "        stages: $(stages $T)"
grep -q "TH: spawn .* FadeScreen ent=1000 type=[1-9]" $T/run.log && ok "FadeScreen spawned in $(grep 'TH: spawn' $T/run.log | awk '{print $4}')" || bad "spawn: $(grep 'TH: spawn' $T/run.log)"
[ "$(slot 6 | awk '{print $4}')" = 71 ] && ok "slot 6 saved at stage position 70 (+1): game complete" || bad "slot 6 = $(slot 6)"
grep -A8 '^\[Slot6\]' game/TimeFlashSaves.ini | grep -q '^Completed=1' && ok "sidecar Completed=1" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"
[ "$(ram 36)" = 1 ] && ok "SaveRAM[36] = 1 (Tails unlocked)" || bad "SaveRAM[36] = $(ram 36)"
grep -q "native front: back to the title, quitting" $T/run.log && ok "back to the app at frame $(last $T)" || bad "end: last frame $(last $T) $(grep 'native front' $T/run.log | tail -1)"
stages $T > $I/first.txt

echo "== second finish (slot 2, Rings): credits again, no unlock screen"
T=shots/end_second; RSDK_TF_NATIVESTART="newlevel 2 rings R83D" play $T 30000 $I/fade.input
echo "        stages: $(stages $T)"
[ "$(slot 2 | awk '{print $4}')" = 71 ] && ok "slot 2 complete too" || bad "slot 2 = $(slot 2)"
grep -q "native front: back to the title, quitting" $T/run.log && ok "back to the app at frame $(last $T)" || bad "end: last frame $(last $T)"
stages $T > $I/second.txt
n1=$(wc -w < $I/first.txt); n2=$(wc -w < $I/second.txt)
[ "$n1" = $((n2 + 1)) ] && ok "first run has one more stage (the unlock screen): $n1 vs $n2" || bad "stage counts $n1 vs $n2"

echo "== continue a finished slot: Metallic Madness 3 again"
T=shots/end_cont; RSDK_TF_NATIVESTART="continue 6" play $T 200
grep -q "continue slot 6, mode classic -> stage list 1 position 68" $T/run.log && ok "continue 6 -> MM3" || bad "continue: $(grep 'front end:' $T/run.log)"

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
