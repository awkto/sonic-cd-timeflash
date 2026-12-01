#!/bin/bash
# Regression tests for issue #6 (spawn safety, player-state blocking, act 3 / boss, rollback).
# usage: tools/remote.sh 'tests/check_spawn_safety.sh'     (needs the built game; takes a couple of minutes)
# Trace columns: 1 frame 2 list 3 pos 4 stage 5 mode 6 stagemode 7 px 8 py 9 xvel 10 yvel 11 gvel ... 16 period 17 rings 18 pstate
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
row() { awk -v f="$2" '$1==f' "$1"; }       # trace row of a frame
col() { row "$1" "$2" | awk -v c="$3" '{print $c}'; }
expect() { # description trace frame column value
  v=$(col "$2" "$3" "$4"); [ "$v" = "$5" ] && ok "$1 ($v)" || bad "$1: got '$v', wanted '$5'"
}
swaps() { grep -c "^TF: swap frame=" "$1/run.log"; }

echo "== R11A start swap (layout 2048 -> 1024 px): survives, lands on ground, all four periods"
T=shots/sp_start; STAGE_POS=0 tools/play.sh $T 600 tests/spawn_r11a_start.input 219,221,222,262,300,302,342,382 >/dev/null
[ "$(grep -c Death $T/trace.txt)" = 0 ] && ok "no Death state in the whole run" || bad "player died"
expect "after F2 in Past" $T/trace.txt 224 4 R11B
expect "grounded in Past" $T/trace.txt 224 18 Player_State_Ground
[ "$(col $T/trace.txt 224 8)" -lt 1024 ] && ok "inside the 1024 px layout (y=$(col $T/trace.txt 224 8))" || bad "y outside layout"
expect "after F3 Good Future" $T/trace.txt 304 4 R11C
expect "after F4 Bad Future" $T/trace.txt 344 4 R11D
expect "back in Present" $T/trace.txt 384 4 R11A
[ "$(swaps $T)" = 5 ] && ok "5 swaps" || bad "swap count $(swaps $T)"
grep "TF: swap spawn" $T/run.log | sed 's/^/        /'
expect "fell down the 2048 px layout and stands again" $T/trace.txt 599 18 Player_State_Ground

echo "== landing inside terrain / over a pit: pushed to the nearest safe spot (swap every 25 frames while running)"
T=shots/sp_push; STAGE_POS=0 tools/play.sh $T 700 tests/swap_sweep.input 299,301,449,451 >/dev/null
[ "$(grep -c Death $T/trace.txt)" = 0 ] && ok "no Death state in $(swaps $T) swaps" || bad "player died"
grep -q "spawn moved 246,970 -> 231,970 in R11D" $T/run.log && ok "swap at frame 300: inside a Bad Future pipe, stepped 15 px sideways onto the floor beside it (#54; was 316 px up before)" || bad "expected push-out at frame 300 missing: $(grep -o "spawn moved 246,970.*" $T/run.log)"
T2=shots/sp_air; STAGE_POS=30 tools/play.sh $T2 900 tests/spawn_r51a_airborne.input >/dev/null
[ "$(grep -c Death $T2/trace.txt)" = 0 ] && ok "R51A: no Death state in $(swaps $T2) swaps" || bad "R51A: player died"
grep -q "spawn moved .*airborne" $T2/run.log && ok "air case (R51A -> R51B, ceiling through his head): $(grep -o 'spawn moved.*airborne)' $T2/run.log | head -1)" || bad "no airborne relocation seen: $(grep -o 'spawn moved.*' $T2/run.log | tr '\n' ';')"
grep "TF: swap spawn" $T/run.log | head -6 | sed 's/^/        /'

echo "== states that must refuse the swap"
T=shots/sp_ramp; STAGE_POS=0 tools/play.sh $T 560 tests/spawn_blocked_ramp3d.input 509,512 >/dev/null
expect "Ramp3D at the request" $T/trace.txt 511 18 Player_State_Ramp3D
[ "$(swaps $T)" = 0 ] && ok "swap refused during Ramp3D" || bad "swapped during Ramp3D"
T=shots/sp_death; STAGE_POS=10 tools/play.sh $T 520 tests/spawn_blocked_death.input >/dev/null
expect "dead" $T/trace.txt 445 18 Player_State_Death
[ "$(swaps $T)" = 0 ] && expect "still R31A" $T/trace.txt 500 4 R31A || bad "swapped while dead"
T=shots/sp_hurt; STAGE_POS=14 tools/play.sh $T 1000 tests/spawn_blocked_hurt_tube.input >/dev/null
expect "tube roll at the first request" $T/trace.txt 410 18 Player_State_TubeRoll
expect "hurt at the second request" $T/trace.txt 928 18 Player_State_Hurt
[ "$(swaps $T)" = 0 ] && ok "no swap in a tube or while hurt" || bad "swapped in tube/hurt ($(swaps $T))"
T=shots/sp_drown; STAGE_POS=20 tools/play.sh $T 2200 tests/spawn_blocked_drown.input >/dev/null
expect "drowning" $T/trace.txt 2150 18 Player_State_Drown
[ "$(swaps $T)" = 0 ] && ok "swap refused while drowning" || bad "swapped while drowning"

T=shots/sp_tunnel; STAGE_POS=0 tools/play.sh $T 420 tests/pipe_refuse.input >/dev/null
expect "riding the R11A tunnel at the request" $T/trace.txt 250 18 Player_State_Static
[ "$(swaps $T)" = 0 ] && ok "no swap during a scripted ride (Static: pipes, tunnels, chutes, cages, #63)" || bad "swapped during the tunnel ride"
expect "the ride ends normally" $T/trace.txt 400 18 Player_State_Ground

echo "== act 3 (R13C): F1/F2 refused, C<->D allowed, refused near the boss"
T=shots/sp_act3; STAGE_POS=8 tools/play.sh $T 1700 tests/r13c_boss_swap.input >/dev/null
expect "F1/F2 refused (still C)" $T/trace.txt 322 4 R13C
expect "F4 in the open swaps to D" $T/trace.txt 402 4 R13D
expect "F3 back to C" $T/trace.txt 1002 4 R13C
expect "F4 near the boss refused" $T/trace.txt 1502 4 R13C
[ "$(swaps $T)" = 2 ] && ok "exactly 2 swaps" || bad "swap count $(swaps $T)"
grep -q "boss object near the camera" $T/run.log && ok "boss detected" || bad "boss not detected"

echo "== no safe spot: swap is rolled back to the exact pre-swap state"
T=shots/sp_revert; RSDK_SWAP_FAIL=1 STAGE_POS=0 tools/play.sh $T 400 tests/spawn_revert.input >/dev/null
B=shots/sp_revert_base; STAGE_POS=0 tools/play.sh $B 400 tests/hold_right.input >/dev/null
grep -q "spawn REFUSED" $T/run.log && ok "refused" || bad "not refused"
expect "still Present" $T/trace.txt 302 4 R11A
expect "period 0" $T/trace.txt 302 16 0
for f in 300 301 302 330 399; do
  a=$(row $T/trace.txt $f | awk '{print $7,$8,$9,$10,$11,$16,$17}'); b=$(row $B/trace.txt $f | awk '{print $7,$8,$9,$10,$11,$16,$17}')
  [ "$a" = "$b" ] && ok "frame $f identical to a run with no swap ($a)" || bad "frame $f differs: swapped-then-rolled-back '$a' vs no swap '$b'"
done
echo "== #54: time travel while pushing a wall keeps Sonic in place (R41A pit walls, both directions, all four periods)"
for dir in right left; do
  T=shots/sp_wall_$dir; STAGE_POS=20 tools/play.sh $T 1500 tests/wall_push_$dir.input >/dev/null
  [ "$(swaps $T)" = 5 ] && ok "$dir: 5 swaps" || bad "$dir: swap count $(swaps $T)"
  grep -q "spawn moved" $T/run.log && bad "$dir: spawn moved while pushing: $(grep -o 'spawn moved.*' $T/run.log | head -3 | tr '\n' ';')" || ok "$dir: no spawn move"
  for f in 1000 1100 1200 1300 1400; do
    b=$(row $T/trace.txt $((f - 1)) | awk '{print $7, $8}'); a=$(row $T/trace.txt $((f + 3)) | awk '{print $7, $8, $4, $18}')
    set -- $b $a
    if [ $# = 6 ] && [ $(( ($3 - $1) * ($3 - $1) <= 4 && ($4 - $2) * ($4 - $2) <= 4 )) = 1 ] && [ "$6" = Player_State_Ground ]; then
      ok "$dir: swap at $f to $5 kept $1,$2 -> $3,$4 ($6)"
    else
      bad "$dir: swap at $f: before '$b' after '$a'"
    fi
  done
done
exit $fail
