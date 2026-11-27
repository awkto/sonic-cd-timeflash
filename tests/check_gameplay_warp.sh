#!/bin/bash
# Regression tests for issue #5 (gameplay mode: time posts warp in place with the visual transition).
# usage: tools/remote.sh 'tests/check_gameplay_warp.sh'     (needs the built game; takes a few minutes)
# Trace columns: 1 frame 2 list 3 pos 4 stage 5 mode 6 stagemode 7 px 8 py 9 xvel 10 yvel ... 19 Warp.Timer 20 Warp.Destination
# Positions with a real post use `teleport` / `global` lines in the input files (test aids of the harness), see tests/gw_*.input.
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
col() { awk -v f="$2" -v c="$3" '$1==f{print $c}' "$1"; }
swaps() { grep -c "^TF: swap frame=" "$1/run.log"; }
# first frame whose list position differs from the previous frame's (after the intro)
swapframe() { awk 'NR>1 && $1>250 && prev!="" && $3!=prev {print $1; exit} {prev=$3}' "$1"; }
absd() { awk -v a="$1" -v b="$2" 'BEGIN{d=a-b; if(d<0)d=-d; print d}'; }
# nonvanilla warp checks: run name input frames mode runframes expectedpos
warp() {
  local name=$1 input=$2 frames=$3 runf=$4 want=$5 maxdx=$6 extra=${7:-}
  local T=shots/gw_$name
  env RSDK_TF_RUNFRAMES=$runf $extra TF_MODE=gameplay tools/play.sh $T $frames tests/$input >/dev/null
  local F; F=$(swapframe $T/trace.txt)
  if [ -z "$F" ]; then bad "$name: no swap happened"; return; fi
  ok "$name: swap at frame $F"
  [ "$(swaps $T)" = 1 ] && ok "$name: exactly one swap" || bad "$name: swap count $(swaps $T)"
  [ "$(col $T/trace.txt $F 3)" = "$want" ] && ok "$name: arrived at list pos $want ($(col $T/trace.txt $F 4))" || bad "$name: arrived at pos $(col $T/trace.txt $F 3), wanted $want"
  local w; w=$(col $T/trace.txt $((F-1)) 19)
  [ "$w" = $((runf-1)) ] && ok "$name: fired when Warp.Timer reached RunFrames=$runf" || bad "$name: Warp.Timer was $w the frame before, wanted $((runf-1))"
  [ "$(col $T/trace.txt $F 19)/$(col $T/trace.txt $F 20)" = "0/0" ] && ok "$name: Warp.Timer and Warp.Destination reset" || bad "$name: Warp.Timer/Destination not reset"
  local dx; dx=$(absd $(col $T/trace.txt $F 7) $(col $T/trace.txt $((F-1)) 7))
  [ "$dx" -le "$maxdx" ] && ok "$name: X continuous (dx=$dx px)" || bad "$name: X jumped $dx px"
  echo "        xvel $(col $T/trace.txt $((F-1)) 9) -> $(col $T/trace.txt $F 9), y $(col $T/trace.txt $((F-1)) 8) -> $(col $T/trace.txt $F 8)"
  local nl; nl=$(awk 'NR>1 && $1>250 && ($6!=1 || $5!=1)' $T/trace.txt | wc -l)
  [ "$nl" = 0 ] && ok "$name: no load/blank frame at all (stageMode stays NORMAL)" || bad "$name: $nl frames were not running"
  [ "$(grep -c 'transition start' $T/run.log)" = 1 ] && ok "$name: visual transition played" || bad "$name: no transition"
  [ "$(awk -v f=$F -v w=$want 'NR>1 && $1>f+60 && $3!=w' $T/trace.txt | wc -l)" = 0 ] && ok "$name: stayed in the new period (no second warp)" || bad "$name: period changed again"
  echo $F > $T/swapframe
}

echo "== flat stretch, RunFrames=25 (arrival with the same speed and the same terrain)"
warp flat gw_flat.input 420 25 1 20
T=shots/gw_flat; F=$(cat $T/swapframe)
[ "$(col $T/trace.txt $F 9)" = "$(col $T/trace.txt $((F-1)) 9)" ] && ok "flat: X velocity identical across the swap" || bad "flat: xvel changed"
[ "$(absd $(col $T/trace.txt $F 8) $(col $T/trace.txt $((F-1)) 8))" -le 2 ] && ok "flat: Y within 2 px across the swap" || bad "flat: y changed"
# screenshots through the transition (every 4 frames from 4 before the swap)
env RSDK_TF_RUNFRAMES=25 TF_MODE=gameplay tools/play.sh shots/gw_flat_shots 420 tests/gw_flat.input $(seq -s, $((F-4)) 4 $((F+44))) >/dev/null
cmp -s shots/gw_flat_shots/trace.txt $T/trace.txt && ok "flat: screenshot run has the identical trace (deterministic)" || bad "flat: trace differs between runs"

echo "== first Past post in R11A (3724,424), natural run, RunFrames=100"
warp past100 gw_past_short.input 520 100 1 60

echo "== first Past post, vanilla RunFrames=204"
warp past204 gw_past.input 640 204 1 100

echo "== Future post (3584,328) from the Present: Bad Future without the destroyed generator, Good Future with it"
warp future_bad gw_future.input 560 100 3 80
cp tests/gw_future.input /tmp/gw_future_good.input
sed -i 's/^300 teleport.*/&\n250 global Transporter_Destroyed 1/' /tmp/gw_future_good.input; cp /tmp/gw_future_good.input tests/gw_future_good.input
warp future_good gw_future_good.input 560 100 2 80

echo "== gameplay swap carries rings, speed shoes and invincibility (flat stretch)"
T=shots/gw_carry
{ cat tests/gw_flat.input; printf '302 pvalue 0 77\n302 pvalue 3 1500\n302 pvalue 4 1300\n'; } > tests/gw_carry.input
env RSDK_TF_RUNFRAMES=25 TF_MODE=gameplay tools/play.sh $T 420 tests/gw_carry.input >/dev/null
F=$(swapframe $T/trace.txt)
r0=$(col $T/trace.txt $((F-1)) 17); r1=$(col $T/trace.txt $F 17)
[ "$r0" = 77 ] && [ "$r1" = 77 ] && ok "carry: 77 rings before and after" || bad "carry: rings $r0 -> $r1"
s0=$(col $T/trace.txt $((F-1)) 21); s1=$(col $T/trace.txt $F 21)
[ "$s1" -gt 0 ] && [ $((s0-s1)) -le 2 ] && ok "carry: speed shoes timer continues ($s0 -> $s1)" || bad "carry: speed shoes $s0 -> $s1"
i0=$(col $T/trace.txt $((F-1)) 22); i1=$(col $T/trace.txt $F 22)
[ "$i1" -gt 0 ] && [ $((i0-i1)) -le 2 ] && ok "carry: invincibility timer continues ($i0 -> $i1, not the 8000-frame arrival value)" || bad "carry: invincibility $i0 -> $i1"

echo "== refused swap: the charge restarts and the post stays armed (RSDK_SWAP_FAIL=1 pretends there is no safe spot)"
T=shots/gw_refused
RSDK_SWAP_FAIL=1 RSDK_TF_RUNFRAMES=25 TF_MODE=gameplay tools/play.sh $T 420 tests/gw_flat.input >/dev/null
[ "$(awk 'NR>1 && $1>250 && $3!=0' $T/trace.txt | wc -l)" = 0 ] && ok "refused: stayed in the Present" || bad "refused: period changed"
n=$(awk 'NR>1 && $19==24' $T/trace.txt | wc -l)
[ "$n" -ge 2 ] && ok "refused: the charge restarted and was retried ($n attempts in the run)" || bad "refused: only $n attempts"
[ "$(awk 'NR>1 && $1>310 && $1<380 && $20==1' $T/trace.txt | wc -l)" -gt 40 ] && ok "refused: Warp.Destination kept" || bad "refused: destination lost"
[ "$(grep -c 'refus\|rolled back\|no safe' $T/run.log)" -ge 1 ] && ok "refused: logged" || echo "        (no log line matched, not fatal)"

echo "== Mode switch: keys vs posts"
printf '200 right up\n250 F2 down\n252 F2 up\n' > tests/gw_key.input
for m in debug both gameplay; do
  T=shots/gw_key_$m; TF_MODE=$m tools/play.sh $T 330 tests/gw_key.input >/dev/null
  p=$(col $T/trace.txt 329 3)
  case $m in gameplay) [ "$(swaps $T)" = 0 ] && ok "Mode=gameplay: F2 does not swap periods" || bad "Mode=gameplay: F2 swapped";;
             *) [ "$p" = 1 ] && ok "Mode=$m: F2 swaps to the Past" || bad "Mode=$m: F2 did not swap (pos $p)";; esac
done
echo "== Mode=debug keeps the vanilla Time Warp cutscene (no in-place swap)"
T=shots/gw_vanilla
TF_MODE=debug tools/play.sh $T 1250 tests/gw_past.input 560,640,700 >/dev/null
[ "$(swaps $T)" = 0 ] && ok "vanilla: no in-place swap" || bad "vanilla: in-place swap happened"
n=$(awk 'NR>1 && $1>400 && $6!=1' $T/trace.txt | wc -l)
[ "$n" -gt 0 ] && ok "vanilla: a stage load happened ($n non-running frames, the LoadStage reload)" || bad "vanilla: no load"
[ "$(awk 'NR>1 && $1>1000 {print $3; exit}' $T/trace.txt)" = 1 ] && ok "vanilla: ended in the Past (via cutscene)" || bad "vanilla: not in the Past"
[ "$(awk 'NR>1 && $19>=204' $T/trace.txt | wc -l)" -gt 0 ] && ok "vanilla: Warp.Timer ran past 204 (Time Warp object spawned)" || bad "vanilla: timer never reached 204"

echo "== DashOnly"
T=shots/gw_dash0; RSDK_TF_DASHONLY=1 RSDK_TF_RUNFRAMES=100 TF_MODE=gameplay tools/play.sh $T 520 tests/gw_run_nodash.input >/dev/null
[ "$(awk 'NR>1 && $19>0' $T/trace.txt | wc -l)" = 0 ] && ok "DashOnly=true: plain running through the post never starts the charge" || bad "DashOnly: plain run started the charge"
[ "$(awk 'NR>1 && $20==1' $T/trace.txt | wc -l)" -gt 0 ] && ok "DashOnly=true: the post was still hit (Warp.Destination set)" || bad "DashOnly: post not hit"
[ "$(swaps $T)" = 0 ] && ok "DashOnly=true: no warp" || bad "DashOnly: warp happened"
T=shots/gw_dash1; RSDK_TF_DASHONLY=0 RSDK_TF_RUNFRAMES=100 TF_MODE=gameplay tools/play.sh $T 520 tests/gw_run_nodash.input >/dev/null
[ "$(awk 'NR>1 && $19>0' $T/trace.txt | wc -l)" -gt 0 ] && ok "DashOnly=false: the same run starts the charge" || bad "DashOnly=false: no charge"
T=shots/gw_dash2; RSDK_TF_DASHONLY=1 RSDK_TF_RUNFRAMES=100 TF_MODE=gameplay tools/play.sh $T 520 tests/gw_dash.input >/dev/null
[ "$(awk 'NR>1 && $19>0' $T/trace.txt | wc -l)" -gt 20 ] && ok "DashOnly=true: a spindash run starts the charge" || bad "DashOnly: spindash did not start it"
[ "$(swaps $T)" = 1 ] && ok "DashOnly=true: spindash run warps ($(swapframe $T/trace.txt))" || bad "DashOnly: spindash warp missing"

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
