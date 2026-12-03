#!/bin/bash
# Regression tests for the play modes (#20 modes + settings, #21 Free, #22 Modern, #23 Rings, #27 direct buttons) and the
# #28 settings (spindash style, soundtrack, transition speed).
# usage: tools/remote.sh 'tests/check_modes.sh'      (needs the built game; a few minutes)
# Trace columns: 1 frame 3 pos 4 stage 7 px 17 rings 19 Warp.Timer 20 Warp.Destination 24 TimeFlash.Select 25 TimeFlash.Armed
# 26 TimeFlash.Credits 27 TimeFlash.Flash 28 Options.Soundtrack 29 Options.OriginalControls. RSDK_SFX_LOG=1 logs every sound effect ("TF: sfx frame=N id=25" = the tired / refused sound).
# The TimeFlash buttons (#27) are the input-file names tfpast / tfpresent / tffuture (X / Y / B, keyboard A / S / D by default).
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

echo "== Rings (#23, #27): X = one back, B = one forward, 10 rings per travel, Y unused, too few rings refused"
T=shots/md_rings; RSDK_TF_GAMEMODE=rings play $T 400 tests/md_rings.input
[ "$(grep -cE '^TF: sfx frame=305 id=(12|13|25|27) ' $T/run.log)" = 0 ] && [ "$(col $T/trace.txt 309 3)" = 0 ] && ok "rings: Y does nothing (no sound, no travel)" || bad "rings: Y did something"
[ "$(swapat $T)" = "310:1 326:0" ] && ok "rings: X Present -> Past at 310, B Past -> Present at 326" || bad "rings: swaps $(swapat $T)"
[ "$(col $T/trace.txt 309 17)/$(col $T/trace.txt 310 17)" = "25/15" ] && ok "rings: 25 -> 15 rings (cost taken in the new period)" || bad "rings: $(col $T/trace.txt 309 17) -> $(col $T/trace.txt 310 17)"
[ "$(col $T/trace.txt 326 17)" = 5 ] && ok "rings: second travel 15 -> 5" || bad "rings: $(col $T/trace.txt 326 17) after the second travel"
[ "$(tired $T 318)" = 1 ] && [ "$(col $T/trace.txt 318 3)" = 1 ] && ok "rings: X in the Past (nothing before it) = tired sound, no travel" || bad "rings: X in the Past not refused"
[ "$(tired $T 344)" = 1 ] && [ "$(swaps $T)" = 2 ] && [ "$(col $T/trace.txt 399 17)" = 5 ] && ok "rings: 5 rings < 10: tired sound, no travel, nothing paid" || bad "rings: low-ring travel not refused (swaps $(swaps $T), rings $(col $T/trace.txt 399 17))"
[ "$(grep -c 'transition start' $T/run.log)" = 2 ] && ok "rings: both travels played the transition" || bad "rings: transitions $(grep -c 'transition start' $T/run.log)"
grep -q "transition start style=tiles" $T/run.log && ok "rings: default transition is tiles (#43)" || bad "rings: default style not tiles ($(grep -o 'style=[a-z]*' $T/run.log | head -1))"
[ "$(col $T/trace.txt 312 27)" -gt 60 ] && [ "$(col $T/trace.txt 399 27)" = 0 ] && [ "$(awk 'NR>1 && $1<310 && $24!=0' $T/trace.txt | wc -l)" = 0 ] && ok "rings: no selector; the HUD sign flashes after a travel ($(col $T/trace.txt 312 27) frames left at 312)" || bad "rings: flash $(col $T/trace.txt 312 27) / $(col $T/trace.txt 399 27)"

echo "== Rings: B from the Present = vanilla Good/Bad rule; B in a Future refused; X back from the Future"
T=shots/md_rings_bad; RSDK_TF_GAMEMODE=rings play $T 400 tests/md_rings_future.input
[ "$(swapat $T)" = "310:3 342:0" ] && ok "rings: Past machine intact -> Bad Future, X -> Present ($(swapat $T))" || bad "rings: swaps $(swapat $T)"
[ "$(tired $T 326)" = 1 ] && [ "$(col $T/trace.txt 399 17)" = 30 ] && ok "rings: B in a Future = tired (no cheating), 50 -> 40 -> 30 rings" || bad "rings: B in the Future / rings $(col $T/trace.txt 399 17)"
T=shots/md_rings_good; { cat tests/md_rings_future.input; echo "250 global Transporter_Destroyed 1"; } > tests/md_rings_good.input
RSDK_TF_GAMEMODE=rings play $T 400 tests/md_rings_good.input
[ "$(swapat $T)" = "310:2 342:0" ] && ok "rings: Past machine destroyed -> Good Future ($(swapat $T))" || bad "rings: swaps $(swapat $T)"
T=shots/md_rings_toggle; RSDK_TF_GAMEMODE=rings RSDK_TF_RINGSFUTURE=toggle play $T 400 tests/md_rings_future.input
[ "$(swapat $T)" = "310:2 326:3 342:0" ] && ok "rings (hidden RingsFutureChoice=toggle): Good first, B toggles ($(swapat $T))" || bad "rings toggle: swaps $(swapat $T)"
grep -q 'RingsFutureChoice=vanilla' tools/native/settings.native.ini && grep -q 'RingsFutureChoice=vanilla' web/settings.web.ini && ok "rings: shipped RingsFutureChoice=vanilla" || bad "rings: shipped choice"

echo "== Rings: engine rollback (RSDK_SWAP_FAIL=1, no safe spot) refunds / never charges"
T=shots/md_rings_fail; RSDK_SWAP_FAIL=1 RSDK_TF_GAMEMODE=rings play $T 400 tests/md_rings.input
[ "$(awk 'NR>1 && $1>250 && $3!=0' $T/trace.txt | wc -l)" = 0 ] && ok "rollback: stayed in the Present" || bad "rollback: period changed"
[ "$(awk 'NR>1 && $1>=302 && $1<340 && $17!=25' $T/trace.txt | wc -l)" = 0 ] && ok "rollback: rings stay 25 through the refused travels" || bad "rollback: rings changed"
[ "$(tired $T 310)" = 1 ] && ok "rollback: tired sound" || bad "rollback: no tired sound"
[ "$(awk 'NR>1 && $27!=0' $T/trace.txt | wc -l)" = 0 ] && ok "rollback: no HUD flash" || bad "rollback: the sign flashed"

echo "== Free (#21, #27): X Past, Y Present, B Future (Bad first, then Bad <-> Good), no cost"
T=shots/md_free; RSDK_TF_GAMEMODE=free play $T 440 tests/md_free.input
[ "$(swapat $T)" = "310:1 326:0 342:3 358:2 374:3 390:1 406:0" ] && ok "free: Past, Present, Bad, Good, Bad, Past, Present ($(swapat $T))" || bad "free: swaps $(swapat $T)"
[ "$(tired $T 305)/$(tired $T 318)" = "1/1" ] && ok "free: Y in the Present / X in the Past = tired" || bad "free: same-period press not refused ($(tired $T 305)/$(tired $T 318))"
[ "$(awk 'NR>1 && $1>=302 && $17<25' $T/trace.txt | wc -l)" = 0 ] && ok "free: rings never drop below 25 (no cost; one is picked up in a Future)" || bad "free: rings changed"
[ "$(anytired $T)" = 2 ] && ok "free: Y + B held together from 406 = one travel (Y wins), no repeat" || bad "free: tired count $(anytired $T)"
T=shots/md_free_good; { cat tests/md_free.input; echo "250 global Transporter_Destroyed 1"; } > tests/md_free_good.input
RSDK_TF_GAMEMODE=free play $T 440 tests/md_free_good.input
[ "$(swapat $T | cut -d' ' -f3)" = "342:3" ] && ok "free: B from the Present is the Bad Future either way" || bad "free: swaps $(swapat $T)"

echo "== Act 3 (R13C: only Good / Bad Future): Free B swaps the Future, X / Y refused; Rings / Modern refused"
T=shots/md_act3_free; STAGE_POS=8 RSDK_TF_GAMEMODE=free play $T 360 tests/md_act3.input
[ "$(swapat $T)" = "260:9 330:8" ] && ok "act 3 free: B = Good -> Bad -> Good ($(swapat $T))" || bad "act 3 free: swaps $(swapat $T)"
[ "$(tired $T 290)/$(tired $T 300)" = "1/1" ] && ok "act 3 free: X / Y = tired" || bad "act 3 free: X/Y not refused"
for m in rings modern; do
  T=shots/md_act3_$m; STAGE_POS=8 RSDK_TF_GAMEMODE=$m play $T 360 tests/md_act3.input
  [ "$(swaps $T)" = 0 ] && [ "$(tired $T 260)/$(tired $T 290)" = "1/1" ] && ok "act 3 $m: X / B refused (tired), no travel" || bad "act 3 $m: swaps $(swaps $T)"
done

echo "== Jump conflict (#27): a TimeFlash key/button does not also jump in Modern / Free / Rings"
cp tools/settings.dev.ini game/settings.ini; sed -i 's/^KeyFuture=.*/KeyFuture=27/' game/settings.ini
T=shots/md_jump_free; RSDK_TF_GAMEMODE=free play $T 300 tests/md_jump.input
[ "$(swapat $T)" = "260:3" ] && [ "$(awk 'NR>1 && $1>=255 && $1<300 && $10<0' $T/trace.txt | wc -l)" = 0 ] && ok "free: the Future key on X (= RSDK jump B) travels, no jump" || bad "free: swaps $(swapat $T), jump frames $(awk 'NR>1 && $1>=255 && $10<0' $T/trace.txt | wc -l)"
T=shots/md_jump_classic; RSDK_TF_GAMEMODE=classic play $T 300 tests/md_jump.input
[ "$(swaps $T)" = 0 ] && [ "$(awk 'NR>1 && $1>=255 && $1<300 && $10<0' $T/trace.txt | wc -l)" -gt 0 ] && ok "classic: the same key is a normal jump" || bad "classic: no jump"
cp tools/settings.dev.ini game/settings.ini

echo "== Free / Rings: time posts are scenery"
for m in free rings; do
  T=shots/md_post_$m; RSDK_TF_GAMEMODE=$m RSDK_TF_RUNFRAMES=100 play $T 520 tests/gw_past_short.input
  [ "$(awk 'NR>1 && ($20!=0 || $19!=0 || $26!=0)' $T/trace.txt | wc -l)" = 0 ] && [ "$(swaps $T)" = 0 ] && ok "$m: running through the Past post sets nothing, no warp" || bad "$m: the post did something"
  grep -q "id=13 " $T/run.log && bad "$m: the post played its sound" || ok "$m: the post stays silent"
done

echo "== Modern (#22, #27): one credit, X arms the Past, run (RSDK_TF_MODERNRUN=25) -> warp"
T=shots/md_modern; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern.input
F=$(grep "^TF: swap frame=" $T/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/')
[ "$(swapat $T)" = "$F:1" ] && ok "modern: one warp, to the Past at $F" || bad "modern: swaps $(swapat $T)"
[ "$(col $T/trace.txt 306 25)/$(col $T/trace.txt 306 20)/$(col $T/trace.txt 306 24)" = "1/1/1" ] && ok "modern: X armed it (Armed=1, Warp.Destination=Past)" || bad "modern: not armed"
[ "$(col $T/trace.txt $((F-1)) 19)" = 24 ] && ok "modern: fired when the charge reached ModernRunFrames=25" || bad "modern: Warp.Timer $(col $T/trace.txt $((F-1)) 19) before the swap"
[ "$(col $T/trace.txt $F 19)/$(col $T/trace.txt $F 20)/$(col $T/trace.txt $F 25)" = "0/0/0" ] && ok "modern: timer, destination and arm reset on arrival" || bad "modern: state not reset"
[ "$(col $T/trace.txt $((F-1)) 26)/$(col $T/trace.txt $F 26)" = "1/0" ] && ok "modern: the credit was spent on arrival (1 -> 0)" || bad "modern: credits $(col $T/trace.txt $((F-1)) 26) -> $(col $T/trace.txt $F 26)"
[ "$(col $T/trace.txt $F 17)" = 25 ] && ok "modern: no ring cost" || bad "modern: rings $(col $T/trace.txt $F 17)"
[ "$(grep -c 'transition start' $T/run.log)" = 1 ] && ok "modern: transition played" || bad "modern: no transition"
grep -q "^TF: sfx frame=306 id=13 " $T/run.log && ok "modern: arming plays the Past post sound" || bad "modern: no arm sound"

echo "== Modern: no credit = X gives the tired sound, nothing armed"
T=shots/md_modern_nocredit; grep -v Credits tests/md_modern.input > tests/md_modern_nocredit.input
RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_nocredit.input
[ "$(tired $T 306)" = 1 ] && [ "$(awk 'NR>1 && ($25!=0 || $19!=0)' $T/trace.txt | wc -l)" = 0 ] && [ "$(swaps $T)" = 0 ] && ok "modern: no credit -> tired, no arm, no charge, no warp" || bad "modern: armed without a credit"

echo "== Modern: Y does nothing"
T=shots/md_modern_y; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_y.input
[ "$(grep -cE '^TF: sfx frame=306 id=(12|13|25|27) ' $T/run.log)" = 0 ] && [ "$(awk 'NR>1 && ($19!=0 || $20!=0 || $25!=0)' $T/trace.txt | wc -l)" = 0 ] && [ "$(swaps $T)" = 0 ] && ok "modern: Y with a credit: no arm, no sound, no warp" || bad "modern: Y did something"

echo "== Modern: X again cancels (the credit is kept)"
T=shots/md_modern_cancel; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 play $T 420 tests/md_modern_cancel.input
[ "$(col $T/trace.txt 314 19)" -gt 0 ] && ok "modern: charging before the cancel (Warp.Timer $(col $T/trace.txt 314 19))" || bad "modern: no charge before the cancel"
[ "$(col $T/trace.txt 315 19)/$(col $T/trace.txt 315 20)/$(col $T/trace.txt 315 25)/$(col $T/trace.txt 315 24)" = "0/0/0/0" ] && ok "modern: cancelled at 315" || bad "modern: not cancelled"
[ "$(swaps $T)" = 0 ] && [ "$(col $T/trace.txt 419 26)" = 1 ] && ok "modern: no warp, the credit is still there" || bad "modern: swaps $(swaps $T), credits $(col $T/trace.txt 419 26)"

echo "== Modern: B while charging re-targets the armed warp"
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
# the charge completes in the R11A tunnel ride (Static, #63): it is held and fires when the ride ends
T=shots/md_modern_run; RSDK_TF_GAMEMODE=modern play $T 720 tests/md_modern_run.input
F=$(grep "^TF: swap frame=" $T/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/')
[ "$(swaps $T)" = 1 ] && [ "$(col $T/trace.txt ${F:-0} 3)" = 1 ] && ok "modern 90: warped to the Past at $F" || bad "modern 90: swaps $(swapat $T)"
[ "$(col $T/trace.txt $((F-1)) 19)" = 89 ] && ok "modern 90: fired at Warp.Timer 90" || bad "modern 90: timer $(col $T/trace.txt $((F-1)) 19)"
[ "$(col $T/trace.txt 719 26)" = 1 ] && ok "modern 90: one credit left in the new period" || bad "modern 90: credits $(col $T/trace.txt 719 26)"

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
[ "$(swaps $T)" = 0 ] && [ "$(awk 'NR>1 && $24!=0' $T/trace.txt | wc -l)" = 0 ] && [ "$(anytired $T)" = 0 ] && ok "classic: X/Y/B (A/S/D) do nothing (no selection, no sound, no travel)" || bad "classic: the buttons did something"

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
setini GameMode=debug DebugKeys=false; T=shots/md_oldname; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode original (debug keys off)" ] && ok "#70: GameMode=debug (the old name) = original" || bad "old name: $(mlog $T)"
setini GameMode=DEL DebugKeys=DEL Mode=both DebugSwap=true; T=shots/md_leg1; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode classic (debug keys on)" ] && ok "legacy ini Mode=both (DebugSwap=true, no GameMode/DebugKeys) = classic with keys" || bad "legacy both: $(mlog $T)"
setini GameMode=DEL DebugKeys=DEL Mode=gameplay DebugSwap=true; T=shots/md_leg2; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode classic (debug keys off)" ] && [ "$(swaps $T)" = 0 ] && ok "legacy ini Mode=gameplay (+DebugSwap=true) = classic, keys forced off" || bad "legacy gameplay: $(mlog $T)"
setini GameMode=DEL DebugKeys=DEL DebugSwap=true; T=shots/md_leg3; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode original (debug keys on)" ] && ok "no GameMode and no Mode = original (DebugSwap decides the keys), as before" || bad "legacy none: $(mlog $T)"
setini; T=shots/md_ship; TF_MODE=ini DEBUG_SWAP=ini play $T 330 tests/md_key.input
[ "$(mlog $T)" = "TF: game mode rings (debug keys on)" ] && ok "dev settings.ini ships GameMode=rings" || bad "shipped: $(mlog $T)"
cp tools/settings.dev.ini game/settings.ini
for f in tools/native/settings.native.ini web/settings.web.ini; do
  echo "        $f: $(grep -E '^(GameMode|DebugKeys|TransitionStyle|RingCost|ModernRunFrames)=' $f | tr '\n' ' ')"
done
grep -q "^GameMode=rings" tools/native/settings.native.ini && grep -q "^DebugKeys=false" tools/native/settings.native.ini && ok "native package: rings, debug keys off" || bad "native ini"
grep -q "^GameMode=rings" web/settings.web.ini && grep -q "^DebugKeys=true" web/settings.web.ini && ok "web: rings, debug keys on (page checkbox)" || bad "web ini"

echo "== F5 cycles the mode live: rings -> original -> classic -> modern -> free, then a Free travel works"
T=shots/md_f5; printf '200 right down\n240 F5 down\n241 F5 up\n244 F5 down\n245 F5 up\n248 F5 down\n249 F5 up\n252 F5 down\n253 F5 up\n%s\n' "$(grep -v '^#\|^200 ' tests/md_rings.input)" > tests/md_f5.input
RSDK_TF_GAMEMODE=rings play $T 330 tests/md_f5.input 241,254
[ "$(grep -o 'TF: game mode [a-z]*$' $T/run.log | tr '\n' ' ')" = "TF: game mode original TF: game mode classic TF: game mode modern TF: game mode free " ] && ok "F5: original, classic, modern, free" || bad "F5: $(grep 'TF: game mode' $T/run.log | tr '\n' ' ')"
[ "$(swapat $T)" = "310:1 326:3" ] && [ "$(col $T/trace.txt 326 17)" = 25 ] && ok "F5: Free after the switch: X Past, B Bad Future, no cost" || bad "F5: swaps $(swapat $T)"

echo "== Button settings (#27): the 0.1 keys KeyTravel / PadTravel are migrated"
setini KeyPresent=DEL PadPresent=DEL KeyPast=4 KeyFuture=22 KeyTravel=7 PadPast=9 PadFuture=10 PadTravel=3; T=shots/md_migrate
RSDK_TF_GAMEMODE=free play $T 330 tests/md_rings.input
grep -q "migrated the 0.1 TimeFlash buttons .*keys 4 22 7, pad 2 3 1" $T/run.log && ok "old A/S/D + LB/RB/Y -> new A/S/D + X/Y/B" || bad "migration: $(grep migrated $T/run.log)"
[ "$(swapat $T)" = "310:1 326:3" ] && ok "migrated keys work (A = Past, D = Future)" || bad "migrated: swaps $(swapat $T)"
grep -q "^KeyPresent=22" game/settings.ini && grep -q "^PadFuture=1" game/settings.ini && ! grep -q "Travel=" game/settings.ini && ok "settings.ini rewritten with KeyPresent / PadFuture, no *Travel keys" || bad "migrated ini: $(grep -E '^(Key|Pad)' game/settings.ini | tr '\n' ' ')"
cp tools/settings.dev.ini game/settings.ini

echo "== Spindash style (#28): Sonic 2 vs Sega CD, from settings.ini and live"
T=shots/md_sd_s2; play $T 330 tests/md_spindash.input
sed -i 's/^OriginalControls=.*/OriginalControls=1/' game/settings.ini
T2=shots/md_sd_cd; play $T2 330 tests/md_spindash.input
cp tools/settings.dev.ini game/settings.ini
T3=shots/md_sd_live; play $T3 330 tests/md_spindash_live.input
g() { awk -v f=$2 '$1==f{print $11}' $1/trace.txt; }
echo "        ground speed 1 / 10 / 30 frames after releasing down: S2 $(g $T 291) $(g $T 300) $(g $T 320), CD $(g $T2 291) $(g $T2 300) $(g $T2 320), live $(g $T3 291) $(g $T3 300) $(g $T3 320)"
[ "$(col $T/trace.txt 300 29)/$(col $T2/trace.txt 300 29)" = "0/1" ] && ok "Options.OriginalControls follows the ini (0 / 1)" || bad "OriginalControls $(col $T/trace.txt 300 29)/$(col $T2/trace.txt 300 29)"
[ "$(g $T 291)" != "$(g $T2 291)" ] && [ "$(g $T 291)" -gt 0 ] && [ "$(g $T2 291)" -gt 0 ] && ok "the spindash differs: S2 $(g $T 291), CD $(g $T2 291) right after the release" || bad "spindash identical / no dash ($(g $T 291) vs $(g $T2 291))"
[ "$(awk 'NR>1 && $1>=240 {print $7, $11}' $T3/trace.txt | md5sum)" = "$(awk 'NR>1 && $1>=240 {print $7, $11}' $T2/trace.txt | md5sum)" ] && ok "live switch at 230: the run is identical to the CD-from-ini run" || bad "live switch differs from the CD run"
grep -q "TF: spindash style Sega CD" $T3/run.log && ok "live: logged" || bad "live: not logged"
grep -q "^OriginalControls=0" tools/native/settings.native.ini && grep -q "^OriginalControls=0" web/settings.web.ini && ok "shipped: Modern (Sonic 2) spindash" || bad "shipped spindash"

echo "== Soundtrack (#28): Soundtrack=jp|us picks the stage music, also on time travel and when switched live"
T=shots/md_ost_jp; RSDK_TF_GAMEMODE=free play $T 300 tests/md_rings.input
sed -i 's/^Soundtrack=.*/Soundtrack=us/' game/settings.ini
T2=shots/md_ost_us; RSDK_TF_GAMEMODE=free play $T2 340 tests/md_rings.input
cp tools/settings.dev.ini game/settings.ini
mus() { grep -o "TF: music load: Data/Music/[A-Za-z0-9/]*.ogg" $1/run.log | sed 's/.*Music.//' | tr '\n' ' ' | sed 's/ $//'; }
echo "        jp: $(mus $T) | us: $(mus $T2)"
[ "$(mus $T | cut -d' ' -f1)" = "JP/R1A.ogg" ] && [ "$(col $T/trace.txt 250 28)" = 0 ] && ok "Soundtrack=jp (dev default): JP/R1A" || bad "jp: $(mus $T)"
[ "$(mus $T2 | cut -d' ' -f1)" = "US/R1A.ogg" ] && [ "$(col $T2/trace.txt 250 28)" = 1 ] && ok "Soundtrack=us: US/R1A" || bad "us: $(mus $T2)"
mus $T2 | grep -q "US/R1D.ogg" && ok "us: B from the Past = Bad Future plays US/R1D (title card on the swap)" || bad "us: travel music $(mus $T2)"
T3=shots/md_ost_live; RSDK_TF_GAMEMODE=free play $T3 420 tests/md_soundtrack.input
echo "        live: $(mus $T3)"
grep -q "soundtrack switch to US: .* stage track Data/Music/US/R1A.ogg" $T3/run.log && ok "live switch at 280: the playing JP/R1A restarts as US/R1A" || bad "live: $(grep 'soundtrack switch' $T3/run.log)"
[ "$(mus $T3)" = "JP/R1A.ogg US/R1A.ogg US/R1D.ogg JP/R1D.ogg" ] && ok "live: then the Bad Future travel plays US/R1D, back to JP = JP/R1D" || bad "live: loads $(mus $T3)"
grep -q "soundtrack table: [1-9][0-9]* tracks" $T3/run.log && ok "live: loop points from the title card scripts ($(grep -o 'table: [0-9]* tracks' $T3/run.log))" || bad "live: no soundtrack table"
grep -q "^Soundtrack=jp" tools/native/settings.native.ini && grep -q "^Soundtrack=jp" web/settings.web.ini && ok "shipped: JP soundtrack" || bad "shipped soundtrack"

echo "== Transition speed (#28): slow / slower for every style finish cleanly, gameplay unchanged"
T0=shots/md_ts_base; RSDK_TF_GAMEMODE=free RSDK_TRANS_STYLE=sweep RSDK_TRANS_SPEED=normal play $T0 440 tests/md_tspeed.input
grep -q "transition end style=sweep .*frames=40 " $T0/run.log && ok "normal speed: 40 frames" || bad "normal: $(grep 'transition end' $T0/run.log)"
for st in tiles anchored sweep wind rip warpstrip radial dither blinds; do
  for sp in slow slower; do
    want=$([ $sp = slow ] && echo 80 || echo 120)
    T=shots/md_ts_${st}_$sp; RSDK_TF_GAMEMODE=free RSDK_TRANS_STYLE=$st RSDK_TRANS_SPEED=$sp play $T 440 tests/md_tspeed.input
    endre="transition end style=$st .*frames=$want "
    # #46: anchored lasts until Sonic has left the old period behind; TransitionSpeed scales its safety cap (300 / 360 frames)
    [ $st = anchored ] && { want="<= $([ $sp = slow ] && echo 300 || echo 360)"; endre="transition end style=anchored .*frames=[0-9]+ \((left behind|cap reached), cap $([ $sp = slow ] && echo 300 || echo 360)\)"; }
    e=$(grep -Ec "$endre" $T/run.log); c=$(grep -c "transition cancelled" $T/run.log)
    same=$([ "$(awk 'NR>1 {print $1,$3,$7,$8,$11,$17}' $T/trace.txt | md5sum)" = "$(awk 'NR>1 {print $1,$3,$7,$8,$11,$17}' $T0/trace.txt | md5sum)" ] && echo y || echo n)
    [ "$e" = 1 ] && [ "$c" = 0 ] && [ $same = y ] && ok "$st $sp: $want frames, ended cleanly, gameplay trace identical to normal speed" || bad "$st $sp: end=$e cancelled=$c same=$same"
  done
done
printf '200 right down\n300 teleport 4806 236 398893\n305 tfset tspeed 2\n310 tfpast down\n311 tfpast up\n' > tests/md_tspeed_live.input
T=shots/md_ts_live; RSDK_TF_GAMEMODE=free play $T 440 tests/md_tspeed_live.input
grep -q "transition speed slower (120 frames)" $T/run.log && grep -q "transition end style=tiles .*frames=120 " $T/run.log && ok "live speed switch (Android / web path): next travel takes 120 frames" || bad "live speed"
setini TransitionSpeed=normal; T=shots/md_ts_ini; RSDK_TF_GAMEMODE=free play $T 440 tests/md_tspeed.input
grep -q "transition end style=tiles .*frames=40 " $T/run.log && ok "settings.ini TransitionSpeed=normal" || bad "ini speed: $(grep 'transition end' $T/run.log)"
# #31: slow is the default: no TransitionSpeed key at all = slow (engine default), and all three shipped ini files say slow
setini TransitionSpeed=DEL; T=shots/md_ts_def; RSDK_TF_GAMEMODE=free play $T 440 tests/md_tspeed.input
grep -q "transition end style=tiles .*frames=80 " $T/run.log && ok "default (no TransitionSpeed in settings.ini): slow, 80 frames" || bad "default speed: $(grep 'transition end' $T/run.log)"
[ "$(grep -l '^TransitionSpeed=slow' tools/settings.dev.ini tools/native/settings.native.ini web/settings.web.ini | wc -l)" = 3 ] && ok "shipped: TransitionSpeed=slow (dev, native, web)" || bad "shipped transition speed"
[ "$(grep -l '^TransitionStyle=tiles$' tools/native/settings.native.ini web/settings.web.ini | wc -l)" = 2 ] && ok "shipped: TransitionStyle=tiles (native, web; #59)" || bad "shipped transition style"
# #59: no TransitionStyle key at all = tiles (engine default; #50 had the tiles / anchored / sweep pool)
setini TransitionStyle=DEL; T=shots/md_style_def; RSDK_TF_GAMEMODE=free play $T 440 tests/md_tspeed.input
grep -q "transition end style=tiles " $T/run.log && ! grep -q "random transition" $T/run.log && ok "default (no TransitionStyle in settings.ini): tiles (#59)" || bad "default style: $(grep -E 'transition end|random transition' $T/run.log | head -2)"
# #44: a comma list in settings.ini = random pool; the Android / web pool (style bits) and F6 cycling (singles, then "random")
setini TransitionStyle=anchored,warpstrip; T=shots/md_pool_ini; RSDK_TF_GAMEMODE=free play $T 440 tests/md_tspeed.input
grep -q "transition style=anchored,warpstrip " $T/run.log && grep -Eq "random transition: (anchored|warpstrip) \(pool anchored,warpstrip\)" $T/run.log \
  && ok "settings.ini TransitionStyle=anchored,warpstrip: random pool" || bad "ini pool: $(grep -E 'transition style=|random transition' $T/run.log | head -2)"
cp tools/settings.dev.ini game/settings.ini
# bits: tiles 2, wind 8, anchored 256 -> 266; then one bit (rip 16) = that single style
printf '200 right down\n250 tfset tpool 266\n300 teleport 4806 236 398893\n310 tfpast down\n311 tfpast up\n400 tfset tpool 16\n' > tests/md_tpool.input
T=shots/md_pool_live; RSDK_TF_GAMEMODE=free play $T 440 tests/md_tpool.input
grep -q "TimeFlash transition: random (tiles,anchored,wind)" $T/run.log && grep -Eq "random transition: (tiles|anchored|wind) " $T/run.log \
  && grep -q "TimeFlash transition: rip " $T/run.log && ok "live pool (Android / web path): random (tiles,anchored,wind), then a single style" || bad "live pool: $(grep -E 'TimeFlash transition|random transition' $T/run.log | tr '\n' ' ')"
printf '200 right down\n208 tfset tcycle -1\n210 tfset tcycle -1\n212 tfset tcycle 1\n214 tfset tcycle 1\n216 tfset tcycle 1\n' > tests/md_tcycle.input
T=shots/md_cycle; RSDK_TF_GAMEMODE=free play $T 230 tests/md_tcycle.input
cyc=$(grep -o "TimeFlash transition: [a-z]*" $T/run.log | awk '{print $3}' | tr '\n' ' ')
[ "$cyc" = "instant random instant tiles anchored " ] && ok "cycle: tiles -> back: instant, random (all); forward: instant, tiles, anchored" || bad "cycle: $cyc"

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
