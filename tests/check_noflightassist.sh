#!/bin/bash
# #76 the sidekick flight assist off rule ([TimeFlash] NoFlightAssist / env RSDK_TF_NOFLIGHTASSIST for a new game, [SlotN] NoFlightAssist=1 for a
# slot, script global TimeFlash.NoFlightAssist). Sonic CD has no AI sidekick (Tails is only ever the character the player controls), so there is nothing
# to switch off in CD: the rule is stored, shown and pushed, and it must not take the flight away from a Tails the player controls.
# usage: tools/remote.sh 'tests/check_noflightassist.sh'      (needs the built game; a few minutes)
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
gp() { grep "TH: gprint .* $2=" "$1/run.log" | tail -1 | sed 's/.*=//'; }
I=shots/nf2_in; mkdir -p $I
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini
export STAGE_LIST=0 STAGE_POS=0 TF_MODE=ini RSDK_TF_NATIVEFRONT=1
{ echo "260 A down"; echo "264 A up"; echo "400 gprint TimeFlash.NoFlightAssist"; } > $I/one.input
{ echo "260 A down"; echo "264 A up"; echo "280 A down"; echo "284 A up"; echo "400 gprint TimeFlash.NoFlightAssist"; } > $I/two.input
{ echo "200 right down"; echo "800 A down"; echo "804 A up"; echo "820 A down"; echo "824 A up"; echo "1000 gprint TimeFlash.NoFlightAssist"; } > $I/wtwo.input
seed() { # <slot> <char 0|1> <level> [env...]
  local s=$1 c=$2 lv=$3; shift 3
  rm -f game/SData.bin game/TimeFlashSaves.ini
  env "$@" RSDK_TF_NATIVESTART="newlevel $s classic $lv" tools/play.sh shots/nf2_seed 30 >/dev/null
  python3 - $s $c <<'PY'
import struct, sys
s, c = int(sys.argv[1]), int(sys.argv[2])
f = open('game/SData.bin', 'r+b'); base = (s - 1) * 8 if s <= 4 else 4096 + (s - 5) * 8
f.seek(base * 4); f.write(struct.pack('<i', c)); f.close()
PY
}
run() { local T=shots/nf2_$1; RSDK_TF_NATIVESTART="continue 1" play $T $2 $3; }

echo "== the rule is stored in the slot and pushed as a script global"
seed 1 1 R11A RSDK_TF_NOFLIGHTASSIST=1
grep -A6 '^\[Slot1\]' game/TimeFlashSaves.ini | grep -q '^NoFlightAssist=1' && ok "sidecar [Slot1] NoFlightAssist=1" || bad "sidecar: $(tr '\n' ' ' < game/TimeFlashSaves.ini)"
run on_two 500 $I/two.input
[ "$(gp shots/nf2_on_two TimeFlash.NoFlightAssist)" = 1 ] && ok "continue 1: TimeFlash.NoFlightAssist = 1 from the slot" || bad "global: $(gp shots/nf2_on_two TimeFlash.NoFlightAssist)"
seed 1 1 R11A
grep -A6 '^\[Slot1\]' game/TimeFlashSaves.ini | grep -q '^NoFlightAssist' && bad "NoFlightAssist in a slot started without it" || ok "no key in a slot started without the rule"

echo "== a Tails the player controls keeps his flight, with the rule on and off (CD has no AI sidekick)"
run off_one 500 $I/one.input; run off_two 500 $I/two.input
cmp -s shots/nf2_off_one/trace.txt shots/nf2_off_two/trace.txt && bad "the second press changed nothing: Tails does not fly" || ok "air: the second press flies without the rule"
seed 1 1 R11A RSDK_TF_NOFLIGHTASSIST=1
run on_two 500 $I/two.input
cmp -s shots/nf2_off_two/trace.txt shots/nf2_on_two/trace.txt && ok "air: the same flight trace with the rule on ($(wc -l < shots/nf2_on_two/trace.txt) frames)" || bad "the rule changed Tails' flight"
seed 1 1 R41A; run w_off 1100 $I/wtwo.input
seed 1 1 R41A RSDK_TF_NOFLIGHTASSIST=1; run w_on 1100 $I/wtwo.input
cmp -s shots/nf2_w_off/trace.txt shots/nf2_w_on/trace.txt && ok "water: the same swimming trace with the rule on" || bad "water: the rule changed the trace"

echo "== Sonic: the same traces with the rule on and off"
seed 1 0 R11A RSDK_TF_NOFLIGHTASSIST=1; run sonic_on 500 $I/two.input
seed 1 0 R11A; run sonic_off 500 $I/two.input
cmp -s shots/nf2_sonic_on/trace.txt shots/nf2_sonic_off/trace.txt && ok "Sonic: identical traces with and without the rule" || bad "Sonic differs with the rule"

cp tools/settings.dev.ini game/settings.ini
[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
