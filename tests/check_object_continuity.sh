#!/bin/bash
# Regression tests for issue #9 (object continuity between periods).
# usage: tools/remote.sh 'tests/check_object_continuity.sh'      (needs the built game; about 2 minutes)
# Runs tests/obj_*.input with ObjectContinuity=world (default) and, as the baseline that shows the old behaviour, =off.
# Trace columns: 1 frame 2 list 3 pos 4 stage 6 stagemode 7 px 8 py 17 rings 18 player state 21 speed shoes timer.
# `TH: objs` / `TH: gprint` lines in run.log are the harness listings requested by the input files.
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
col() { awk -v f="$2" -v c="$3" 'NR>1 && $1==f{print $c}' "$1"; }
# obj <run> <frame> <type> <x> <y>: 1 if the listing of that frame has an object of exactly that type there
obj() { grep -q "^TH: objs frame=$2 [A-Z0-9]* $3 ent=[0-9]* x=$4 y=$5 " "$1/run.log" && echo 1 || echo 0; }
gp()  { sed -n "s/^TH: gprint frame=$2 [A-Z0-9]* $3=//p" "$1/run.log"; }
# tools/play.sh, retried once if the X server was not up in time (empty trace)
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
# ring positions taken in the test (Present underground, the row shared with the Past, the sparkling one, the Past-only one)
UNDER="496,1893 528,1893 560,1893 1152,1968"
ROW="2352,592 2384,592 2416,592 2448,592 2480,592"
SHOTS=559,584,622,645,750,840,862
W=shots/issue9/cont_world O=shots/issue9/cont_off
play $W 920 tests/obj_continuity.input $SHOTS
RSDK_OBJ_CONT=off play $O 920 tests/obj_continuity.input $SHOTS
for r in $W $O; do
  [ "$(grep -c '^TF: swap frame=' $r/run.log)" = 5 ] || bad "$r: expected 5 swaps, got $(grep -c '^TF: swap frame=' $r/run.log)"
done

echo "== 1. rings: collected ones stay gone in their period, the same-position rings of the other period are gone too"
[ "$(col $W/trace.txt 581 17)" = 10 ] && ok "10 rings collected before the first swap (the 10th 2 frames before it)" || bad "rings before the swap: $(col $W/trace.txt 581 17)"
m=$(awk 'NR>1 && $1>=602 && $1<=879 {if($17>m)m=$17} END{print m+0}' $W/trace.txt)
mo=$(awk 'NR>1 && $1>=602 && $1<=879 {if($17>m)m=$17} END{print m+0}' $O/trace.txt)
[ "$m" = 11 ] && ok "ring count stays 11 through 4 swaps and 13 recollect attempts (off/vanilla: $mo)" || bad "ring count rose to $m"
[ "$mo" -gt 11 ] && ok "baseline (off) does let them be collected again ($mo)" || bad "baseline did not reproduce the farming ($mo)"
n=0; no=0
for p in $ROW 2584,688; do x=${p%,*}; y=${p#*,}
  n=$((n + $(obj $W 584 Ring $x $y))); no=$((no + $(obj $O 584 Ring $x $y)))
done
[ $n = 0 ] && ok "Past on arrival: the 6 rings taken in the Present at the same positions are gone (off: $no of 6 there)" || bad "Past still has $n of them"
n=0
for p in $UNDER $ROW 2584,688 2616,688; do x=${p%,*}; y=${p#*,}; n=$((n + $(obj $W 622 Ring $x $y) + $(obj $W 862 Ring $x $y))); done
[ $n = 0 ] && ok "Present after the round trips: no collected ring is back (incl. the one still sparkling at the swap, and 2616,688 taken in the Past)" || bad "$n rings back in the Present"
[ "$(obj $O 622 Ring 2584 688)" = 1 ] && ok "baseline: the ring that was sparkling at the swap is back in vanilla (SaveStageState only records blank slots)" || bad "baseline sparkle case not reproduced"
[ "$(grep -c '^TH: objs frame=840 R11B Ring ' $W/run.log)" = 0 ] && ok "Past after the attempts: none of the 7 rings at 2300..2700 left" || bad "rings left in the Past at frame 840"

echo "== 2. badniks: a destroyed badnik stays destroyed"
[ "$(grep -c 'TH: objs frame=\(622\|862\) R11A Mosqui ent=225 ' $W/run.log)" = 0 ] && ok "Mosqui (slot 225) not back after two round trips" || bad "Mosqui 225 is back"
[ "$(obj $W 622 Flower 819 1910)" = 1 ] && ok "its flower is still there (vanilla blanks it: $(obj $O 622 Flower 819 1910))" || bad "flower of the badnik not restored"

echo "== 3. monitors: broken in both periods, no second power-up"
n=0; for f in 584 622 840 862; do n=$((n + $(obj $W $f BrokenMonitor 2128 728))); done
[ $n = 4 ] && ok "the sneakers monitor at 2128,728 is a Broken Monitor in the Present and the Past at every listing" || bad "broken monitor listings: $n of 4"
[ "$(obj $O 584 Monitor 2128 728)" = 1 ] && ok "baseline: the Past's monitor at the same place is intact in vanilla" || bad "baseline monitor case not reproduced"
up=$(awk 'NR>1 && $1>=500 && $1<=879 {if(p!="" && $21>p)u++; p=$21} END{print u+0}' $W/trace.txt)
upo=$(awk 'NR>1 && $1>=500 && $1<=879 {if(p!="" && $21>p)u++; p=$21} END{print u+0}' $O/trace.txt)
[ "$up" = 1 ] && ok "speed shoes timer was set once and only ran down afterwards (off: set $upo times)" || bad "speed shoes timer was raised $up times"

echo "== ring lives: a swap does not re-arm the 100-ring life"
[ "$(gp $W 892 Ring.ExtraLife)" = 200 ] && ok "Ring.ExtraLife kept at 200 across the swap (off: $(gp $O 892 Ring.ExtraLife))" || bad "Ring.ExtraLife $(gp $W 892 Ring.ExtraLife)"
[ "$(gp $W 900 Player.Lives)" = "$(gp $W 881 Player.Lives)" ] && ok "no life for ring 151 after the swap (off: lives $(gp $O 881 Player.Lives) -> $(gp $O 900 Player.Lives))" || bad "lives $(gp $W 881 Player.Lives) -> $(gp $W 900 Player.Lives)"

echo "== 4. standing on a moving platform while swapping (R11A/B vertical platform at 5403,482)"
P=shots/issue9/plat
play $P 520 tests/obj_platform.input 335,339,340,341,345,399,400,401,405,459,460,461,465
[ "$(grep -c '^TF: swap frame=' $P/run.log)" = 3 ] && ok "3 swaps" || bad "swap count $(grep -c '^TF: swap frame=' $P/run.log)"
d=$(awk 'NR>1 && $1>=270 && $1<=520 {if(p!=""){d=$8-p; if(d<0)d=-d; if(d>m)m=d}; p=$8} END{print m+0}' $P/trace.txt)
[ "$d" -le 4 ] && ok "no vertical jump: max |dy| per frame $d px over the whole ride" || bad "y jumped $d px"
[ "$(awk 'NR>1 && $1>=270 && $7!=5403' $P/trace.txt | wc -l)" = 0 ] && ok "x stays 5403" || bad "x moved"
[ "$(awk 'NR>1 && $1>=250 && ($18 ~ /Death|Hurt|GotHit/)' $P/trace.txt | wc -l)" = 0 ] && ok "no death or hurt" || bad "player died or was hurt"

echo "== 5. robot generator: destroyed in the Past -> a Future post in the Present goes to the Good Future"
G=shots/issue9/gen
RSDK_TF_RUNFRAMES=100 TF_MODE=both play $G 760 tests/obj_generator.input 300,330,360,400,421,657,658,722
[ "$(gp $G 400 Transporter_Destroyed)/$(gp $G 422 Transporter_Destroyed)" = 1/1 ] && ok "Transporter_Destroyed set in the Past and still set in the Present" || bad "Transporter_Destroyed $(gp $G 400 Transporter_Destroyed)/$(gp $G 422 Transporter_Destroyed)"
wf=$(awk 'NR>1 && $1>430 && $3==2 {print $1; exit}' $G/trace.txt)
[ -n "$wf" ] && [ "$(grep -c '^TF: swap frame=' $G/run.log)" = 4 ] && ok "the gameplay warp at the Future post went to the Good Future (R11C) at frame $wf" || bad "no Good Future warp"
grep -q '^TH: objs frame=722 R11B Transporter ent=114 .* prop=[12]$' $G/run.log && ok "back in the Past (from the Good Future): the generator is still destroyed" || bad "generator state in the Past: $(grep 'frame=722 R11B Transporter ent' $G/run.log)"

echo "== lamp post respawn after swaps"
L=shots/issue9/lamp
play $L 700 tests/obj_lamppost.input
rf=$(awk 'NR>1 && $1>400 && $6==1 && p==0 {print $1; exit} {p=$6}' $L/trace.txt)
rx=$(col $L/trace.txt $rf 7); ry=$(col $L/trace.txt $rf 8)
[ -n "$rf" ] && [ "$(col $L/trace.txt $rf 4)" = R11A ] && [ $(( rx > 2730 && rx < 2790 && ry > 720 && ry < 770 )) = 1 ] \
  && ok "touched the lamp post, swapped to the Past and back, died: respawn at $rx,$ry next to the lamp post (2760,744)" || bad "respawn at $rx,$ry ($rf)"

echo "== runtime layout edits (loop chunk swappers) stay with their period"
T=shots/issue9/loop
play $T 360 tests/obj_loop.input
RSDK_OBJ_CONT=off play ${T}_off 360 tests/obj_loop.input
t() { sed -n "s/^TH: tile frame=$2 [A-Z0-9]* 20,4=//p" "$1/run.log"; }
[ "$(t $T 301)/$(t $T 342)" = 7/7 ] && ok "chunk 20,4 of R11A edited to 7 ($(t $T 300 | head -1) before), still 7 after Past and back (off: $(t ${T}_off 342))" || bad "chunk $(t $T 301) -> $(t $T 342)"

echo "== 6. determinism, and the same result on the reload path"
play shots/issue9/cont_world2 920 tests/obj_continuity.input $SHOTS
cmp -s $W/trace.txt shots/issue9/cont_world2/trace.txt && ok "trace identical on a second run" || bad "trace differs"
n=0; for f in $W/frame*.png; do cmp -s $f shots/issue9/cont_world2/$(basename $f) || n=$((n+1)); done
[ $n = 0 ] && ok "all $(ls $W/frame*.png | wc -l) screenshots identical" || bad "$n screenshots differ"
RSDK_SWAP_RELOAD=1 play shots/issue9/cont_reload 920 tests/obj_continuity.input
cmp -s $W/trace.txt shots/issue9/cont_reload/trace.txt && ok "RSDK_SWAP_RELOAD=1 (no snapshots) gives the identical trace" || bad "reload path trace differs"

echo "== cost"
grep -h "TF: objects: \(left\|arrived\)" $W/run.log $G/run.log | awk '{t=$(NF-1); if(t>m)m=t; s+=t; n++} END{printf "  object save+restore per swap step: max %.3f ms, mean %.3f ms (%d steps)\n", m, s/n, n}'
grep -h "TF: swap frame=" $W/run.log | sed 's/.*load=/load=/' | tr '\n' ' '; echo
grep -h "TF: objects: world state" $W/run.log | sed 's/^TF: /  /'
exit $fail
