#!/bin/bash
# Regression tests for the play modes (#20 modes + settings, #21 Free, #22 Modern, #23 Rings).
# usage: tools/remote.sh 'tests/check_modes.sh'      (needs the built game; a few minutes)
# Trace columns: 1 frame 3 pos 4 stage 7 px 17 rings 19 Warp.Timer 20 Warp.Destination 24 TimeFlash.Select 25 TimeFlash.Armed
# 26 TimeFlash.Credits. RSDK_SFX_LOG=1 logs every sound effect ("TF: sfx frame=N id=25" = the tired / refused sound).
# The TimeFlash buttons are the input-file names tfpast / tffuture / tftravel (keyboard A / S / D by default).
set -u
cd "$(dirname "$0")/.."
export STAGE_POS=0 RSDK_SFX_LOG=1
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
col() { awk -v f="$2" -v c="$3" '$1==f{print $c}' "$1"; }
swaps() { grep -c "^TF: swap frame=" "$1/run.log"; }
swapat() { grep "^TF: swap frame=" "$1/run.log" | sed 's/.*frame=\([0-9]*\).*pos=\([0-9]*\).*/\1:\2/' | tr '\n' ' ' | sed 's/ $//'; }
tired() { grep -c "^TF: sfx frame=$2 id=25 " "$1/run.log"; }
anytired() { grep -c "^TF: sfx frame=.* id=25 " "$1/run.log"; }
# play with retry when the X server was not up in time (empty trace)
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
cp tools/settings.dev.ini game/settings.ini   # remote.sh rsync --delete drops it; the mode-setting tests below edit it

echo "== Rings (#23): pick + travel for 10 rings, Past -> Present, too few rings refused"
T=shots/md_rings; RSDK_TF_GAMEMODE=rings play $T 400 tests/md_rings.input
[ "$(swapat $T)" = "310:1 326:0" ] && ok "rings: travelled to the Past at 310 and back to the Present at 326" || bad "rings: swaps $(swapat $T)"
[ "$(col $T/trace.txt 309 17)/$(col $T/trace.txt 310 17)" = "25/15" ] && ok "rings: 25 -> 15 rings (cost taken in the new period)" || bad "rings: $(col $T/trace.txt 309 17) -> $(col $T/trace.txt 310 17)"
[ "$(col $T/trace.txt 326 17)" = 5 ] && ok "rings: second travel 15 -> 5" || bad "rings: $(col $T/trace.txt 326 17) after the second travel"
[ "$(col $T/trace.txt 310 24)" = 0 ] && ok "rings: selection cleared on arrival" || bad "rings: selection kept"
[ "$(tired $T 318)" = 1 ] && [ "$(col $T/trace.txt 318 24)" = 0 ] && ok "rings: Past from the Past = tired sound, nothing selected" || bad "rings: Past in the Past not refused"
[ "$(tired $T 344)" = 1 ] && [ "$(swaps $T)" = 2 ] && [ "$(col $T/trace.txt 399 17)" = 5 ] && ok "rings: 5 rings < 10: tired sound, no travel, nothing paid" || bad "rings: low-ring travel not refused (swaps $(swaps $T), rings $(col $T/trace.txt 399 17))"
[ "$(grep -c 'transition start' $T/run.log)" = 2 ] && ok "rings: both travels played the transition" || bad "rings: transitions $(grep -c 'transition start' $T/run.log)"
grep -q "transition start style=sweep\|style=sweep" $T/run.log && ok "rings: default transition is sweep" || bad "rings: default style not sweep ($(grep -o 'style=[a-z]*' $T/run.log | head -1))"

echo "== Rings: engine rollback (RSDK_SWAP_FAIL=1, no safe spot) refunds / never charges"
T=shots/md_rings_fail; RSDK_SWAP_FAIL=1 RSDK_TF_GAMEMODE=rings play $T 400 tests/md_rings.input
[ "$(awk 'NR>1 && $1>250 && $3!=0' $T/trace.txt | wc -l)" = 0 ] && ok "rollback: stayed in the Present" || bad "rollback: period changed"
[ "$(awk 'NR>1 && $1>=302 && $1<340 && $17!=25' $T/trace.txt | wc -l)" = 0 ] && ok "rollback: rings stay 25 through two refused travels" || bad "rollback: rings changed"
[ "$(tired $T 310)" = 1 ] && ok "rollback: tired sound" || bad "rollback: no tired sound"
[ "$(col $T/trace.txt 311 24)" = 1 ] && ok "rollback: the Past selection is kept" || bad "rollback: selection $(col $T/trace.txt 311 24)"

echo "== Rings: selector details (nothing selected, clear by pressing again, a held button is one press)"
T=shots/md_toggle; RSDK_TF_GAMEMODE=rings play $T 400 tests/md_free_toggle.input
[ "$(tired $T 305)" = 1 ] && [ "$(awk 'NR>1 && $1==306' $T/trace.txt | awk '{print $3}')" = 0 ] && ok "toggle: travel with nothing selected = tired, no travel" || bad "toggle: travel without a selection"
[ "$(col $T/trace.txt 308 24)/$(col $T/trace.txt 312 24)" = "2/0" ] && ok "toggle: Future selected, pressed again = cleared" || bad "toggle: $(col $T/trace.txt 308 24)/$(col $T/trace.txt 312 24)"
[ "$(tired $T 316)" = 1 ] && ok "toggle: travel after clearing = tired" || bad "toggle: no tired at 316"
[ "$(col $T/trace.txt 325 24)" = 2 ] && ok "toggle: held Future = selected once (not toggled every frame)" || bad "toggle: held button toggled ($(col $T/trace.txt 325 24))"
[ "$(swapat $T)" = "330:3" ] && [ "$(col $T/trace.txt 330 17)" = 40 ] && ok "toggle: held D = one travel to the Bad Future (generator not destroyed), 50 -> 40 rings" || bad "toggle: swaps $(swapat $T), rings $(col $T/trace.txt 330 17)"

echo "== Free (#21): the same buttons, no cost"
T=shots/md_free; RSDK_TF_GAMEMODE=free play $T 400 tests/md_rings.input
[ "$(swapat $T)" = "310:1 326:0 344:1" ] && ok "free: three travels incl. the one Rings refused ($(swapat $T))" || bad "free: swaps $(swapat $T)"
[ "$(awk 'NR>1 && $1>=302 && $1<=344 && $17!=25' $T/trace.txt | wc -l)" = 0 ] && ok "free: rings stay 25 through all three travels (no cost)" || bad "free: rings changed"
T=shots/md_free_good; { cat tests/md_free_toggle.input; echo "250 global Transporter_Destroyed 1"; } > tests/md_free_good.input
RSDK_TF_GAMEMODE=free play $T 400 tests/md_free_good.input
[ "$(swapat $T)" = "330:2" ] && ok "free: Future with the generator destroyed = Good Future" || bad "free: swaps $(swapat $T)"

echo "== Free / Rings: time posts are scenery"
for m in free rings; do
  T=shots/md_post_$m; RSDK_TF_GAMEMODE=$m RSDK_TF_RUNFRAMES=100 play $T 520 tests/gw_past_short.input
  [ "$(awk 'NR>1 && ($20!=0 || $19!=0 || $26!=0)' $T/trace.txt | wc -l)" = 0 ] && [ "$(swaps $T)" = 0 ] && ok "$m: running through the Past post sets nothing, no warp" || bad "$m: the post did something"
  grep -q "id=13 " $T/run.log && bad "$m: the post played its sound" || ok "$m: the post stays silent"
done

echo "== Modern (#22): one credit, pick Past, arm, run (RSDK_TF_MODERNRUN=25) -> warp"
T=shots/md_modern; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern.input
F=$(grep "^TF: swap frame=" $T/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/')
[ "$(swapat $T)" = "$F:1" ] && ok "modern: one warp, to the Past at $F" || bad "modern: swaps $(swapat $T)"
[ "$(col $T/trace.txt 306 25)/$(col $T/trace.txt 306 20)" = "1/1" ] && ok "modern: D armed it (Armed=1, Warp.Destination=Past)" || bad "modern: not armed"
[ "$(col $T/trace.txt $((F-1)) 19)" = 24 ] && ok "modern: fired when the charge reached ModernRunFrames=25" || bad "modern: Warp.Timer $(col $T/trace.txt $((F-1)) 19) before the swap"
[ "$(col $T/trace.txt $F 19)/$(col $T/trace.txt $F 20)/$(col $T/trace.txt $F 25)" = "0/0/0" ] && ok "modern: timer, destination and arm reset on arrival" || bad "modern: state not reset"
[ "$(col $T/trace.txt $((F-1)) 26)/$(col $T/trace.txt $F 26)" = "1/0" ] && ok "modern: the credit was spent on arrival (1 -> 0)" || bad "modern: credits $(col $T/trace.txt $((F-1)) 26) -> $(col $T/trace.txt $F 26)"
[ "$(col $T/trace.txt $F 17)" = 25 ] && ok "modern: no ring cost" || bad "modern: rings $(col $T/trace.txt $F 17)"
[ "$(grep -c 'transition start' $T/run.log)" = 1 ] && ok "modern: transition played" || bad "modern: no transition"
grep -q "^TF: sfx frame=306 id=13 " $T/run.log && ok "modern: arming plays the Past post sound" || bad "modern: no arm sound"

echo "== Modern: no credit = D gives the tired sound, nothing armed"
T=shots/md_modern_nocredit; grep -v Credits tests/md_modern.input > tests/md_modern_nocredit.input
RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_nocredit.input
[ "$(tired $T 306)" = 1 ] && [ "$(awk 'NR>1 && ($25!=0 || $19!=0)' $T/trace.txt | wc -l)" = 0 ] && [ "$(swaps $T)" = 0 ] && ok "modern: no credit -> tired, no arm, no charge, no warp" || bad "modern: armed without a credit"

echo "== Modern: picking without arming never charges"
T=shots/md_modern_noarm; { cat tests/md_modern_noarm.input; echo "302 global TimeFlash.Credits 1"; } > tests/md_modern_noarm2.input
RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_noarm2.input
[ "$(col $T/trace.txt 320 24)" = 1 ] && [ "$(awk 'NR>1 && ($19!=0 || $20!=0)' $T/trace.txt | wc -l)" = 0 ] && [ "$(swaps $T)" = 0 ] && ok "modern: Past selected at top speed, not armed: no charge, no warp" || bad "modern: warp without arming"

echo "== Modern: D again cancels (the credit is kept)"
T=shots/md_modern_cancel; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_cancel.input
[ "$(col $T/trace.txt 314 19)" -gt 0 ] && ok "modern: charging before the cancel (Warp.Timer $(col $T/trace.txt 314 19))" || bad "modern: no charge before the cancel"
[ "$(col $T/trace.txt 315 19)/$(col $T/trace.txt 315 20)/$(col $T/trace.txt 315 25)" = "0/0/0" ] && ok "modern: cancelled at 315" || bad "modern: not cancelled"
[ "$(swaps $T)" = 0 ] && [ "$(col $T/trace.txt 419 26)" = 1 ] && ok "modern: no warp, the credit is still there" || bad "modern: swaps $(swaps $T), credits $(col $T/trace.txt 419 26)"

echo "== Modern: picking Future while charging re-targets the armed warp"
T=shots/md_modern_retarget; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_retarget.input
[ "$(col $T/trace.txt 312 20)" = 2 ] && [ "$(col $T/trace.txt 312 19)" -gt "$(col $T/trace.txt 311 19)" ] && ok "modern: destination Future, the charge kept going" || bad "modern: retarget failed"
[ "$(swapat $T | cut -d: -f2)" = 3 ] && ok "modern: arrived in the Bad Future ($(swapat $T))" || bad "modern: swaps $(swapat $T)"

echo "== Modern: refused warp (RSDK_SWAP_FAIL=1) keeps the credit and the arm"
T=shots/md_modern_fail; RSDK_SWAP_FAIL=1 RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern.input
[ "$(awk 'NR>1 && $1>250 && $3!=0' $T/trace.txt | wc -l)" = 0 ] && ok "modern rollback: stayed in the Present" || bad "modern rollback: period changed"
[ "$(anytired $T)" -ge 1 ] && ok "modern rollback: tired sound" || bad "modern rollback: no tired"
[ "$(awk 'NR>1 && $1>=302 && $1<=419 && $26!=1' $T/trace.txt | wc -l)" = 0 ] && ok "modern rollback: credit kept" || bad "modern rollback: credit lost"
[ "$(awk 'NR>1 && $1>=306 && $1<=340 && $25!=1' $T/trace.txt | wc -l)" = 0 ] && ok "modern rollback: still armed, it retries" || bad "modern rollback: arm lost"

echo "== Modern: default ModernRunFrames=90, natural run, 2 credits -> 1 left (credits survive the travel)"
T=shots/md_modern_run; RSDK_TF_GAMEMODE=modern play $T 560 tests/md_modern_run.input
F=$(grep "^TF: swap frame=" $T/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/')
[ "$(swaps $T)" = 1 ] && [ "$(col $T/trace.txt ${F:-0} 3)" = 1 ] && ok "modern 90: warped to the Past at $F" || bad "modern 90: swaps $(swapat $T)"
[ "$(col $T/trace.txt $((F-1)) 19)" = 89 ] && ok "modern 90: fired at Warp.Timer 90" || bad "modern 90: timer $(col $T/trace.txt $((F-1)) 19)"
[ "$(col $T/trace.txt 559 26)" = 1 ] && ok "modern 90: one credit left in the new period" || bad "modern 90: credits $(col $T/trace.txt 559 26)"

echo "== Modern: a real time post = one credit, no vanilla charge; used for the Future"
T=shots/md_modern_post; RSDK_TF_GAMEMODE=modern play $T 560 tests/md_modern_post.input
P=$(awk 'NR>1 && $26==1 {print $1; exit}' $T/trace.txt)
[ -n "$P" ] && ok "post: credit 1 from frame $P" || bad "post: no credit"
[ "$(awk -v p=${P:-0} 'NR>1 && $1>=p && $1<333 && ($19!=0 || $20!=0)' $T/trace.txt | wc -l)" = 0 ] && ok "post: touching it starts no charge, no destination" || bad "post: the post started the vanilla charge"
[ "$(swaps $T)" = 1 ] && [ "$(swapat $T | cut -d: -f2)" = 3 ] && ok "post: armed for the Future -> Bad Future ($(swapat $T))" || bad "post: swaps $(swapat $T)"
[ "$(col $T/trace.txt 559 26)" = 0 ] && ok "post: credit spent" || bad "post: credits $(col $T/trace.txt 559 26)"

echo "== Classic (#20): the old Mode=gameplay, buttons do nothing"
A=shots/md_classic; B=shots/md_legacy
RSDK_TF_GAMEMODE=classic RSDK_TF_RUNFRAMES=100 play $A 520 tests/gw_past_short.input
TF_MODE=gameplay RSDK_TF_RUNFRAMES=100 play $B 520 tests/gw_past_short.input
cmp -s $A/trace.txt $B/trace.txt && ok "classic: trace identical to the legacy Mode=gameplay run" || bad "classic: differs from Mode=gameplay"
[ "$(swaps $A)" = 1 ] && [ "$(awk 'NR>1 && $26!=0' $A/trace.txt | wc -l)" = 0 ] && ok "classic: the post warp happened, no credits" || bad "classic: swaps $(swaps $A)"
T=shots/md_classic_btn; RSDK_TF_GAMEMODE=classic play $T 400 tests/md_rings.input
[ "$(swaps $T)" = 0 ] && [ "$(awk 'NR>1 && $24!=0' $T/trace.txt | wc -l)" = 0 ] && [ "$(anytired $T)" = 0 ] && ok "classic: A/S/D do nothing (no selection, no sound, no travel)" || bad "classic: the buttons did something"

echo "== Mode setting: settings.ini GameMode, env override, legacy Mode, DebugKeys"
# (the engine rewrites settings.ini on exit, so every case starts from the shipped dev file; keys are set inside [TimeFlash])
setini() { cp tools/settings.dev.ini game/settings.ini; for kv in "$@"; do k=${kv%%=*}; sed -i "/^$k=/d" game/settings.ini
  [ "${kv#*=}" = DEL ] || sed -i "/^\[TimeFlash\]/a $kv" game/settings.ini; done; }
printf '200 right up\n250 F2 down\n252 F2 up\n' > tests/md_key.input
mlog() { grep -o "TF: game mode [a-z]* (debug keys o[nf]*)" $1/run.log | head -1; }
setini GameMode=modern DebugKeys=false; T=shots/md_ini1; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode modern (debug keys off)" ] && [ "$(swaps $T)" = 0 ] && ok "ini GameMode=modern DebugKeys=false: modern, F2 does nothing" || bad "ini1: $(mlog $T), swaps $(swaps $T)"
setini GameMode=modern DebugKeys=true; T=shots/md_ini2; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode modern (debug keys on)" ] && [ "$(col $T/trace.txt 329 3)" = 1 ] && ok "ini DebugKeys=true: F2 jumps to the Past in modern mode" || bad "ini2: $(mlog $T), pos $(col $T/trace.txt 329 3)"
setini GameMode=modern DebugKeys=false; T=shots/md_env; RSDK_TF_GAMEMODE=free RSDK_TF_DEBUGKEYS=1 TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode free (debug keys on)" ] && [ "$(col $T/trace.txt 329 3)" = 1 ] && ok "env RSDK_TF_GAMEMODE=free RSDK_TF_DEBUGKEYS=1 win over the ini" || bad "env: $(mlog $T)"
setini GameMode=DEL DebugKeys=DEL Mode=both DebugSwap=true; T=shots/md_leg1; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode classic (debug keys on)" ] && ok "legacy ini Mode=both (DebugSwap=true, no GameMode/DebugKeys) = classic with keys" || bad "legacy both: $(mlog $T)"
setini GameMode=DEL DebugKeys=DEL Mode=gameplay DebugSwap=true; T=shots/md_leg2; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode classic (debug keys off)" ] && [ "$(swaps $T)" = 0 ] && ok "legacy ini Mode=gameplay (+DebugSwap=true) = classic, keys forced off" || bad "legacy gameplay: $(mlog $T)"
setini GameMode=DEL DebugKeys=DEL DebugSwap=true; T=shots/md_leg3; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode debug (debug keys on)" ] && ok "no GameMode and no Mode = debug (DebugSwap decides the keys), as before" || bad "legacy none: $(mlog $T)"
setini; T=shots/md_ship; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode rings (debug keys on)" ] && ok "dev settings.ini ships GameMode=rings" || bad "shipped: $(mlog $T)"
cp tools/settings.dev.ini game/settings.ini
for f in tools/native/settings.native.ini web/settings.web.ini; do
  echo "        $f: $(grep -E '^(GameMode|DebugKeys|TransitionStyle|RingCost|ModernRunFrames)=' $f | tr '\n' ' ')"
done
grep -q "^GameMode=rings" tools/native/settings.native.ini && grep -q "^DebugKeys=false" tools/native/settings.native.ini && ok "native package: rings, debug keys off" || bad "native ini"
grep -q "^GameMode=rings" web/settings.web.ini && grep -q "^DebugKeys=true" web/settings.web.ini && ok "web: rings, debug keys on (page checkbox)" || bad "web ini"

echo "== F5 cycles the mode live: rings -> classic -> modern -> free, then a Free travel works"
T=shots/md_f5; printf '200 right down\n240 F5 down\n241 F5 up\n244 F5 down\n245 F5 up\n248 F5 down\n249 F5 up\n%s\n' "$(grep -v '^#\|^200 ' tests/md_rings.input)" > tests/md_f5.input
RSDK_TF_GAMEMODE=rings play $T 330 tests/md_f5.input 241,250
[ "$(grep -o 'TF: game mode [a-z]*$' $T/run.log | tr '\n' ' ')" = "TF: game mode classic TF: game mode modern TF: game mode free " ] && ok "F5: classic, modern, free" || bad "F5: $(grep 'TF: game mode' $T/run.log | tr '\n' ' ')"
[ "$(swapat $T)" = "310:1 326:0" ] && [ "$(col $T/trace.txt 326 17)" = 25 ] && ok "F5: Free after the switch: travels, no cost" || bad "F5: swaps $(swapat $T)"

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
