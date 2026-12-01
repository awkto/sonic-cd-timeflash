#!/bin/bash
# Regression tests for the time travel continuity bugs #37, #38, #40, #41, #61, #62, #64, #65.
# usage: tools/remote.sh 'tests/check_continuity.sh'      (needs the built game; about a minute)
# Each case fails on the code before the fix (main 020bc9b) and passes after it.
# Trace columns: 1 frame 4 stage 7 px 8 py 9 xvel 10 yvel 11 gvel 18 player state 30 angle 31 cmode 32 grav 33 plane 34 ctrl lock.
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
col() { awk -v f="$2" -v c="$3" 'NR>1 && $1==f{print $c}' "$1"; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
O=shots/continuity; mkdir -p $O

echo "== #38 loops: a travel just after a loop keeps him on the loop's exit path (R12A loop at 2176, Present -> Past)"
grep -v ' F2 ' tests/ct_loop.input > $O/loop_noswap.input
STAGE_POS=4 play $O/loop 360 tests/ct_loop.input
STAGE_POS=4 play $O/loop_n 360 $O/loop_noswap.input
[ "$(col $O/loop/trace.txt 294 4)" = R12B ] && ok "travelled to R12B at frame 294" || bad "no travel"
grep -q "TF: links: 1 loop triggers" $O/loop/run.log && ok "the Past's loop trigger took the Present's state (exit chunks)" || bad "loop trigger not linked"
n=0; for f in $(seq 294 330); do [ "$(col $O/loop/trace.txt $f 7),$(col $O/loop/trace.txt $f 8)" = "$(col $O/loop_n/trace.txt $f 7),$(col $O/loop_n/trace.txt $f 8)" ] || n=$((n+1)); done
[ $n = 0 ] && ok "frames 294-330: same path as without the travel ($(col $O/loop/trace.txt 330 7),$(col $O/loop/trace.txt 330 8))" || bad "$n frames off the no-travel path (frame 310 at $(col $O/loop/trace.txt 310 7),$(col $O/loop/trace.txt 310 8): back in the loop?)"

echo "== #37 platforms: ride the R12A swing platform through Present -> Past -> Present"
STAGE_POS=4 play $O/swing 470 tests/ct_swing.input 320,329,330,331,340,399,400,401,410
[ "$(grep -c '^TF: swap frame=' $O/swing/run.log)" = 2 ] && ok "2 travels" || bad "travels: $(grep -c '^TF: swap frame=' $O/swing/run.log)"
grep -q "TF: links: .* platforms in phase (standing on one)" $O/swing/run.log && ok "standing on a platform that is linked into the Past" || bad "platform not linked"
a=$(awk 'NR>1 && $1>=326 && $1<=346 && $18!="Player_State_Ground"' $O/swing/trace.txt | wc -l)
[ "$a" = 0 ] && ok "still standing on it after the travel (no air frame in 326-346)" || bad "$a air frames after the travel (fell off)"
d=$(awk 'NR>1 && $1>=326 && $1<=346 {if(p!=""){d=$8-p; if(d<0)d=-d; if(d>m)m=d}; p=$8} END{print m+0}' $O/swing/trace.txt)
[ "$d" -le 4 ] && ok "no vertical jump at the travel: max |dy| $d px per frame" || bad "y jumped $d px"
RSDK_OBJ_VALUES=1 STAGE_POS=50 play $O/rplat 350 tests/ct_rplat.input
sw() { sed -n "s/^TH: ovals frame=$2 [A-Z0-9]* RPlatform ent=[0-9]* \([-0-9]* \)\{5\}\([-0-9]*\) .*/\2/p" "$1/run.log"; }
a0=$(sw $O/rplat 300); a1=$(sw $O/rplat 302); b0=$(sw $O/rplat 340); b1=$(sw $O/rplat 342)
[ -n "$a1" ] && [ $((a1 - a0)) -ge 1 ] && [ $((a1 - a0)) -le 3 ] && [ $((b1 - b0)) -ge 1 ] && [ $((b1 - b0)) -le 3 ] \
  && ok "R71 rotating platform: swing angle continues across both travels ($a0 -> $a1, $b0 -> $b1)" || bad "R71 rotating platform phase: $a0 -> $a1, $b0 -> $b1"

echo "== #40 breakables: a broken Collision Chaos glass bumper stays broken (tiles too) after Present -> Past -> Present"
STAGE_POS=14 play $O/glass 345 tests/ct_glass.input 228,259,300,331,340
ti() { sed -n "s/^TH: tinfo frame=$2 [A-Z0-9]* [0-9]*,[0-9]*=//p" "$1/run.log"; }
[ "$(ti $O/glass 229)" != 0 ] && [ "$(ti $O/glass 260)" = 0 ] && ok "breaking it blanked its tiles ($(ti $O/glass 229) -> 0)" || bad "tiles before/after the break: $(ti $O/glass 229) / $(ti $O/glass 260)"
[ "$(ti $O/glass 300)" != 0 ] && ok "the Past keeps its own glass ($(ti $O/glass 300))" || bad "Past tile $(ti $O/glass 300)"
[ "$(ti $O/glass 330)" = 0 ] && ok "back in the Present the tiles are still blank" || bad "back in the Present the glass tile is $(ti $O/glass 330) again"
grep -q "^TH: objs frame=330 R32A GlassBumper ent=514 " $O/glass/run.log && bad "the broken bumper object is back" || ok "the bumper object is still gone (object continuity)"

echo "== #41 speed: a red spring run (16 px/frame) keeps its speed through a travel (Classic controls)"
play $O/spring 345 tests/ct_spring.input
x0=$(col $O/spring/trace.txt 255 9); x1=$(col $O/spring/trace.txt 258 9); s1=$(col $O/spring/trace.txt 258 18)
[ "$s1" = Player_State_Air ] && ok "arrived in the air (the Past has no floor there)" || bad "state after the travel: $s1"
[ "$x1" -gt 393216 ] && [ $((x1 * 100 / x0)) -ge 95 ] && ok "x velocity kept: $x0 -> $x1 (the Classic air cap would make it 393216)" || bad "x velocity $x0 -> $x1"
sed 's/^256 F2/262 F2/; s/^257 F2/263 F2/' tests/ct_spring.input > $O/spring_ledge.input
play $O/spring_ledge 345 $O/spring_ledge.input
x0=$(col $O/spring_ledge/trace.txt 261 9); x1=$(col $O/spring_ledge/trace.txt 263 9)
[ "$(col $O/spring_ledge/trace.txt 263 18)" = Player_State_Ground ] && [ "$x1" = "$x0" ] && ok "spot with a jump-through ledge: lands on it, stays on the ground, same speed ($x1)" \
  || bad "ledge case: $(col $O/spring_ledge/trace.txt 263 18) xvel $x0 -> $x1 ($(grep -o 'spawn moved.*' $O/spring_ledge/run.log))"
grep -q '^OriginalControls=0' game/settings.ini || bad "settings.ini OriginalControls not reset"

echo "== #61 Metallic Madness: the Twin Walker stays in step, mini Sonic stays small (R82A Present -> Past -> Present)"
RSDK_OBJ_VALUES=1 STAGE_POS=64 play $O/walker 480 tests/ct_walker.input 359,362
wp() { sed -n "s/^TH: objs frame=$2 [A-Z0-9]* TwinWalker ent=[0-9]* x=\([0-9]*\) y=\([0-9]*\).*/\1,\2/p" "$1/run.log"; }
w0=$(wp $O/walker 359); w1=$(wp $O/walker 362); w2=$(wp $O/walker 462)
[ -n "$w0" ] && [ "$w0" != 5874,1624 ] && ok "it walked before the travel ($w0)" || bad "the walker did not move: $w0"
[ "$w1" = "$w0" ] && [ "$w2" = "$w0" ] && ok "same place in the Past and back in the Present ($w1, $w2)" || bad "walker at $w0 -> $w1 -> $w2"
a=$(awk 'NR>1 && $1>=358 && $1<=380 && $18!="Player_State_Ground"' $O/walker/trace.txt | wc -l)
[ "$a" = 0 ] && ok "still standing on it after the travel" || bad "$a air frames after the travel"
STAGE_POS=64 play $O/mini 420 tests/ct_mini.input
gp() { sed -n "s/^TH: gprint frame=$2 [A-Z0-9]* Mini_PlayerFlag=//p" "$1/run.log"; }
[ "$(gp $O/mini 380)" = 1 ] && [ "$(gp $O/mini 403)" = 1 ] && grep -q "TF: carried the mini player size" $O/mini/run.log \
  && ok "shrunk by the laser, still mini in the Past" || bad "Mini_PlayerFlag $(gp $O/mini 380) -> $(gp $O/mini 403)"

echo "== #62 Tidal Tempest: under water a travel keeps the speed and the air timer (R41A)"
STAGE_POS=20 play $O/wspeed 440 tests/ct_water_speed.input
x0=$(col $O/wspeed/trace.txt 409 9); x1=$(col $O/wspeed/trace.txt 410 9)
[ "$(col $O/wspeed/trace.txt 410 4)" = R41B ] && [ "$x1" = "$x0" ] && ok "underwater speed kept through the travel ($x0 -> $x1)" || bad "x velocity $x0 -> $x1 at the travel"
STAGE_POS=20 play $O/wdrown 2250 tests/spawn_blocked_drown.input
STAGE_POS=20 play $O/water 2250 tests/ct_water.input
d0=$(awk '$18=="Player_State_Drown"{print $1; exit}' $O/wdrown/trace.txt); d1=$(awk '$18=="Player_State_Drown"{print $1; exit}' $O/water/trace.txt)
[ "$(grep -c '^TF: swap frame=' $O/water/run.log)" = 2 ] && [ -n "$d1" ] && [ $((d1 - d0)) -le 0 ] && [ $((d0 - d1)) -le 4 ] \
  && ok "two travels under water: still drowns at frame $d1 (no travel: $d0), the travels give no fresh air" || bad "drown frame $d1 with travels, $d0 without"

echo "== #64 Metallic Madness: the Spike Puzzle's dropping pieces stay where they are (R82A -> R82B)"
RSDK_OBJ_VALUES=1 STAGE_POS=64 play $O/spikes 620 tests/ct_spikes.input
py() { sed -n "s/^TH: objs frame=$2 [A-Z0-9]* SpikePuzzle ent=[0-9]* x=[0-9]* y=\([0-9]*\) .*/\1/p" "$1/run.log" | sed -n "$3p"; }
c0=$(py $O/spikes 600 1); c1=$(py $O/spikes 603 1); p0=$(py $O/spikes 600 2); p1=$(py $O/spikes 603 2)
[ -n "$p0" ] && [ $((p0 - c0)) -gt 100 ] && ok "the first piece dropped $((p0 - c0)) px below the stack in the Present" || bad "no drop: stack $c0 piece $p0"
[ -n "$p1" ] && d=$(( (p1 - c1) - (p0 - c0) )) && [ $d -ge 0 ] && [ $d -le 2 ] && ok "same drop in the Past: $((p1 - c1)) px (stack at $c0 / $c1)" || bad "piece in the Past at $p1 (stack $c1), was $p0 (stack $c0)"

echo "== #65 moving objects: duplicates keep their own state, hazards on timers stay in phase"
ov() { sed -n "s/^TH: ovals frame=$2 [A-Z0-9]* $3 ent=[0-9]* //p" "$1/run.log" | cut -d' ' -f"$4" | tr '\n' ' '; }
pos() { sed -n "s/^TH: objs frame=$2 [A-Z0-9]* $3 ent=[0-9]* x=\([0-9]*\) y=\([0-9]*\).*/\1,\2/p" "$1/run.log" | sort -u | wc -l; }
RSDK_OBJ_VALUES=1 STAGE_POS=22 play $O/link41 330 tests/ct_link41.input
a=$(ov $O/link41 302 LinkPlatforms 1 | tr ' ' '\n' | grep -c .); u=$(ov $O/link41 302 LinkPlatforms 1 | tr ' ' '\n' | grep . | sort -u | wc -l)
[ "$a" -ge 9 ] && [ "$u" = "$a" ] && ok "R41C -> R41D link platform chain: $u distinct angles after the travel (was one)" || bad "chain angles after the travel: $(ov $O/link41 302 LinkPlatforms 1)"
RSDK_OBJ_VALUES=1 STAGE_POS=60 play $O/cpab 330 tests/ct_cpab.input
n=$(pos $O/cpab 303 CPlatforms)
[ "$n" -ge 6 ] && ok "R81A -> R81B conveyor wheel: $n distinct platform positions (was stacked)" || bad "conveyor wheel positions after the travel: $n distinct"
RSDK_OBJ_VALUES=1 STAGE_POS=10 play $O/mspk 330 tests/ct_mspk31.input
t0=$(ov $O/mspk 298 MovingSpikes 1 | cut -d' ' -f1); t1=$(ov $O/mspk 302 MovingSpikes 1 | cut -d' ' -f1)
[ -n "$t1" ] && [ $((t1 - t0)) -ge 3 ] && [ $((t1 - t0)) -le 6 ] && ok "R31A -> R31C moving spikes: timer continues ($t0 -> $t1)" || bad "moving spikes timer $t0 -> $t1"
RSDK_OBJ_VALUES=1 STAGE_POS=50 play $O/slaunch 330 tests/ct_slaunch71.input
t0=$(ov $O/slaunch 298 SpikeLauncher 1 | cut -d' ' -f1); t1=$(ov $O/slaunch 302 SpikeLauncher 1 | cut -d' ' -f1)
[ -n "$t1" ] && [ $((t1 - t0)) -ge 3 ] && [ $((t1 - t0)) -le 6 ] && ok "R71A -> R71B spike launcher: timer continues ($t0 -> $t1)" || bad "spike launcher timer $t0 -> $t1"
RSDK_OBJ_VALUES=1 STAGE_POS=10 play $O/rspk 330 tests/ct_rspk31.input
c1=$(ov $O/rspk 302 RotatingSpikes 3 | cut -d' ' -f1); a0=$(ov $O/rspk 298 RotatingSpikes 1 | cut -d' ' -f1); a1=$(ov $O/rspk 302 RotatingSpikes 1 | cut -d' ' -f1)
[ "$c1" = 4 ] && [ $((a0 - a1)) -ge 6 ] && [ $((a0 - a1)) -le 12 ] && ok "R31A -> R31C rotating spikes: angle continues ($a0 -> $a1), the Future keeps its 4 spikes" || bad "rotating spikes angle $a0 -> $a1, count $c1"
RSDK_OBJ_VALUES=1 STAGE_POS=20 play $O/esc 310 tests/ct_esc41.input
[ "$(ov $O/esc 301 Escalator 1 | cut -d' ' -f1)" = 78 ] && ok "R41A -> R41C escalator: the ride he started continues at the same share (160 of 160 -> 78 of 80)" || bad "escalator after the travel: $(ov $O/esc 301 Escalator 1-4)"

echo "== #66 bumpers and the R8 spinning platforms"
RSDK_OBJ_VALUES=1 STAGE_POS=10 play $O/bump31 330 tests/ct_bump31.input
o0=$(ov $O/bump31 298 R3Setup 3); o1=$(ov $O/bump31 302 R3Setup 3)
[ -n "$o1" ] && d=$(( (${o1// /} - ${o0// /}) / 65536 )) && [ ${d#-} -ge 2 ] && [ ${d#-} -le 6 ] && ok "R31A -> R31C bumper oscillation (R3Setup V2) continues (${o0// /} -> ${o1// /})" || bad "R3Setup V2 ${o0:-?} -> ${o1:-?}"
b0=$(ov $O/bump31 298 Bumper 3 | cut -d' ' -f1); b1=$(ov $O/bump31 302 Bumper 3 | cut -d' ' -f1)
[ -n "$b1" ] && d=$(( (b1 - b0) / 65536 )) && [ ${d#-} -ge 2 ] && [ ${d#-} -le 6 ] && ok "R31A -> R31C oscillating bumper: phase continues ($b0 -> $b1)" || bad "bumper V2 ${b0:-?} -> ${b1:-?}"
RSDK_OBJ_VALUES=1 STAGE_POS=14 play $O/flat32 330 tests/ct_flat32.input
f0=$(ov $O/flat32 298 FlatBumper 1 | cut -d' ' -f1); f1=$(ov $O/flat32 302 FlatBumper 1 | cut -d' ' -f1)
[ -n "$f1" ] && d=$((f1 - f0)) && [ ${d#-} -ge 2 ] && [ ${d#-} -le 6 ] && ok "R32A -> R32B flat bumper: slide continues ($f0 -> $f1)" || bad "flat bumper V0 ${f0:-?} -> ${f1:-?}"
RSDK_OBJ_VALUES=1 STAGE_POS=60 play $O/spin81 330 tests/ct_spin81.input
r0=$(sed -n 's/^TH: ovals frame=298 .* R8Setup .*rot=//p' $O/spin81/run.log); r1=$(sed -n 's/^TH: ovals frame=302 .* R8Setup .*rot=//p' $O/spin81/run.log)
[ -n "$r1" ] && d=$(( (r1 - r0 + 144) % 144 )) && [ $d -ge 1 ] && [ $d -le 24 ] && ok "R81A -> R81B spinning platforms: R8 setup rotation continues ($r0 -> $r1)" || bad "R8 setup rotation ${r0:-?} -> ${r1:-?}"

echo "== determinism and cost"
STAGE_POS=4 play $O/loop2 360 tests/ct_loop.input
cmp -s $O/loop/trace.txt $O/loop2/trace.txt && ok "loop run: identical trace on a second run" || bad "loop trace differs"
STAGE_POS=14 play $O/glass2 345 tests/ct_glass.input 228,259,300,331,340
n=0; for f in $O/glass/frame*.png; do cmp -s $f $O/glass2/$(basename $f) || n=$((n+1)); done
cmp -s $O/glass/trace.txt $O/glass2/trace.txt && [ $n = 0 ] && ok "glass run: identical trace and screenshots" || bad "glass run not deterministic ($n shots differ)"
grep -h "TF: links:" $O/*/run.log | awk '{t=$(NF-1); if(t>m)m=t; s+=t; n++} END{printf "  links per swap: max %.3f ms, mean %.3f ms (%d swaps)\n", m, s/n, n}'
grep -h "TF: objects: left" $O/*/run.log | awk '{t=$(NF-1); if(t>m)m=t; s+=t; n++} END{printf "  object save incl. chunk definition diff per swap: max %.3f ms, mean %.3f ms (%d swaps)\n", m, s/n, n}'
grep -h "TF: swap frame=" $O/*/run.log | sed 's/.*load=//; s/ ms//' | sort -n | awk '{a[NR]=$1} END{printf "  swap load: median %.2f ms, max %.2f ms (%d swaps)\n", a[int((NR+1)/2)], a[NR], NR}'
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
