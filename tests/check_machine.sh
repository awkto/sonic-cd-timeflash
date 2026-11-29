#!/bin/bash
# Regression tests for issue #55: the Past machine (Transporter) and the Good Future credit.
# usage: tools/remote.sh 'tests/check_machine.sh'      (needs the built game; about a minute)
# Free mode and the debug keys reach the Futures without destroying the Past machine. The machine must stay operative
# until it is destroyed, stay destroyed for the rest of the act once it is, and only destroying it earns the act's Good
# Future credit (Good_Future_Count at the act end). Classic and Rings, which reach the Good Future only after destroying
# it, are unchanged. R11A Past machine: x=9064, standing on it and jumping onto it destroys it (a real destroy, no globals set).
# Transporter PropertyValue: 0 operative, 2 destroyed; state 2 = exploding.
# `TH: objs` / `TH: gprint` lines in run.log are the harness listings requested by the input files.
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
col() { awk -v f="$2" -v c="$3" 'NR>1 && $1==f{print $c}' "$1"; }
gp()  { sed -n "s/^TH: gprint frame=$2 [A-Z0-9]* $3=//p" "$1/run.log"; }
# machine <run> <frame>: "prop/state" of the Past machine in that frame's listing
machine() { sed -n "s/^TH: objs frame=$2 R11B Transporter ent=[0-9]* x=9064 y=[0-9]* state=\([0-9]*\) prop=\([0-9]*\)$/\2\/\1/p" "$1/run.log"; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
O=shots/machine; mkdir -p $O
cp tools/settings.dev.ini game/settings.ini   # the test edits nothing else; start from the dev settings

# the act end from frame F: teleport before the goal post of the period you are in, run right, press Start (skip) a few times
actend() { # <frame> <y>
  echo "$1 teleport 9900 $2 393216"; echo "$1 right down"
  for f in $(seq $(($1 + 80)) 20 $(($1 + 400))); do echo "$f start down"; echo "$((f + 1)) start up"; done
}
# destroy the Past machine: in the Past, put him on top of it and jump; it explodes when he falls back onto it (~frame 318)
destroy() { echo "230 teleport 9064 40 0"; echo "270 a down"; echo "274 a up"; }

echo "== Free: visiting the Futures does not destroy the Past machine (B: the Bad Future first, again the Good Future)"
{ echo "210 tffuture down"; echo "211 tffuture up"; echo "220 gprint Good_Future"; echo "220 gprint Transporter_Destroyed"
  echo "226 tffuture down"; echo "227 tffuture up"; echo "236 gprint Good_Future"; echo "236 gprint Transporter_Destroyed"
  echo "242 tfpast down"; echo "243 tfpast up"; echo "250 objs Transporter"; echo "250 gprint Transporter_Destroyed"; echo "250 gprint Good_Future"
  echo "258 tfpresent down"; echo "259 tfpresent up"; echo "266 gprint Good_Future"
  echo "274 tffuture down"; echo "275 tffuture up"; echo "282 gprint Good_Future"
  echo "290 tffuture down"; echo "291 tffuture up"; echo "298 gprint Good_Future"; actend 306 700
  echo "816 gprint Good_Future_Count"; } > $O/free_visit.input
RSDK_TF_GAMEMODE=free play $O/free_visit 826 $O/free_visit.input
[ "$(col $O/free_visit/trace.txt 220 4)" = R11D ] && [ "$(gp $O/free_visit 220 Good_Future)" = 0 ] && [ "$(gp $O/free_visit 220 Transporter_Destroyed)" = 0 ] \
  && ok "B from the Present: the Bad Future, Good_Future 0, Transporter_Destroyed stays 0" \
  || bad "Bad Future: $(col $O/free_visit/trace.txt 220 4) Good_Future=$(gp $O/free_visit 220 Good_Future) Transporter_Destroyed=$(gp $O/free_visit 220 Transporter_Destroyed)"
[ "$(col $O/free_visit/trace.txt 236 4)" = R11C ] && [ "$(gp $O/free_visit 236 Good_Future)" = 1 ] && [ "$(gp $O/free_visit 236 Transporter_Destroyed)" = 0 ] \
  && ok "B again: the Good Future, Good_Future 1 (badniks become flowers), Transporter_Destroyed stays 0" \
  || bad "Good Future: $(col $O/free_visit/trace.txt 236 4) Good_Future=$(gp $O/free_visit 236 Good_Future) Transporter_Destroyed=$(gp $O/free_visit 236 Transporter_Destroyed)"
[ "$(machine $O/free_visit 250)" = 0/0 ] && [ "$(gp $O/free_visit 250 Transporter_Destroyed)" = 0 ] && [ "$(gp $O/free_visit 250 Good_Future)" = 0 ] \
  && ok "first visit to the Past after the Futures: the machine is operative (prop/state 0/0), no Good Future flags" \
  || bad "Past after the Futures: machine $(machine $O/free_visit 250) Transporter_Destroyed=$(gp $O/free_visit 250 Transporter_Destroyed) Good_Future=$(gp $O/free_visit 250 Good_Future)"
[ "$(col $O/free_visit/trace.txt 266 4)" = R11A ] && [ "$(gp $O/free_visit 266 Good_Future)" = 0 ] && ok "back in the Present: Good_Future 0 (no badniks turn into flowers)" \
  || bad "Present: $(col $O/free_visit/trace.txt 266 4) Good_Future=$(gp $O/free_visit 266 Good_Future)"
[ "$(col $O/free_visit/trace.txt 282 4)/$(gp $O/free_visit 282 Good_Future)" = R11D/0 ] && [ "$(col $O/free_visit/trace.txt 298 4)/$(gp $O/free_visit 298 Good_Future)" = R11C/1 ] \
  || bad "second visit: $(col $O/free_visit/trace.txt 282 4)/$(gp $O/free_visit 282 Good_Future) then $(col $O/free_visit/trace.txt 298 4)/$(gp $O/free_visit 298 Good_Future)"
[ "$(col $O/free_visit/trace.txt 816 4)" = R12A ] && [ "$(gp $O/free_visit 816 Good_Future_Count)" = 0 ] && ok "act finished in the Good Future without the machine destroyed: no Good Future credit (Good_Future_Count 0)" \
  || bad "act end: $(col $O/free_visit/trace.txt 816 4) Good_Future_Count=$(gp $O/free_visit 816 Good_Future_Count)"

echo "== Free: Past visited before the Good Future (object continuity keeps its table)"
{ echo "210 tfpast down"; echo "211 tfpast up"; echo "218 objs Transporter"
  echo "226 tfpresent down"; echo "227 tfpresent up"; echo "242 tffuture down"; echo "243 tffuture up"; echo "258 tffuture down"; echo "259 tffuture up"
  echo "274 tfpast down"; echo "275 tfpast up"; echo "282 objs Transporter"; echo "282 gprint Transporter_Destroyed"; } > $O/free_order.input
RSDK_TF_GAMEMODE=free play $O/free_order 290 $O/free_order.input
[ "$(machine $O/free_order 218)" = 0/0 ] && [ "$(machine $O/free_order 282)" = 0/0 ] && [ "$(gp $O/free_order 282 Transporter_Destroyed)" = 0 ] \
  && ok "Past -> Present -> Bad Future -> Good Future -> Past: operative and Transporter_Destroyed 0 (it was 1 with an operative machine: credit without a destroy)" \
  || bad "machine $(machine $O/free_order 218) -> $(machine $O/free_order 282), Transporter_Destroyed=$(gp $O/free_order 282 Transporter_Destroyed)"

echo "== Free: destroyed in the Past, it stays destroyed through Present / Bad Future / Good Future / Past, and earns the credit"
{ echo "210 tfpast down"; echo "211 tfpast up"; destroy; echo "300 objs Transporter"; echo "300 gprint Transporter_Destroyed"
  echo "330 objs Transporter"; echo "330 gprint Transporter_Destroyed"; echo "330 gprint Good_Future"; echo "430 objs Transporter"
  echo "440 tfpresent down"; echo "441 tfpresent up"; echo "448 gprint Good_Future"; echo "448 gprint Transporter_Destroyed"
  echo "456 tffuture down"; echo "457 tffuture up"; echo "464 gprint Good_Future"
  echo "472 tffuture down"; echo "473 tffuture up"; echo "480 gprint Good_Future"
  echo "488 tfpast down"; echo "489 tfpast up"; echo "496 objs Transporter"; echo "496 gprint Transporter_Destroyed"
  echo "504 tffuture down"; echo "505 tffuture up"; echo "520 tffuture down"; echo "521 tffuture up"; echo "527 gprint Good_Future"
  actend 528 700; echo "1036 gprint Good_Future_Count"; } > $O/free_destroy.input
RSDK_TF_GAMEMODE=free play $O/free_destroy 1046 $O/free_destroy.input
[ "$(machine $O/free_destroy 300)" = 0/0 ] && [ "$(gp $O/free_destroy 300 Transporter_Destroyed)" = 0 ] || bad "machine before the destroy: $(machine $O/free_destroy 300)"
[ "$(machine $O/free_destroy 330 | cut -d/ -f2)" = 2 ] && [ "$(gp $O/free_destroy 330 Transporter_Destroyed)" = 1 ] && [ "$(gp $O/free_destroy 330 Good_Future)" = 1 ] \
  && ok "jumping onto it destroyed it (exploding, both flags 1)" || bad "destroy: machine $(machine $O/free_destroy 330), Transporter_Destroyed=$(gp $O/free_destroy 330 Transporter_Destroyed)"
p430=$(machine $O/free_destroy 430); p496=$(machine $O/free_destroy 496)
[ "$(col $O/free_destroy/trace.txt 448 4)" = R11A ] && [ "$(gp $O/free_destroy 448 Good_Future)/$(gp $O/free_destroy 448 Transporter_Destroyed)" = 1/1 ] \
  && ok "Present after the destroy: Good_Future 1 (the Present's bad badniks become flowers), Transporter_Destroyed 1" || bad "Present after the destroy: $(gp $O/free_destroy 448 Good_Future)/$(gp $O/free_destroy 448 Transporter_Destroyed)"
[ "$(col $O/free_destroy/trace.txt 464 4)/$(gp $O/free_destroy 464 Good_Future)" = R11D/0 ] && [ "$(col $O/free_destroy/trace.txt 480 4)/$(gp $O/free_destroy 480 Good_Future)" = R11C/1 ] \
  && ok "B: Bad Future Good_Future 0, B again: Good Future 1" || bad "futures: $(col $O/free_destroy/trace.txt 464 4)/$(gp $O/free_destroy 464 Good_Future) $(col $O/free_destroy/trace.txt 480 4)/$(gp $O/free_destroy 480 Good_Future)"
[ "$p430" = 2/0 ] && [ "$p496" = 2/0 ] && [ "$(gp $O/free_destroy 496 Transporter_Destroyed)" = 1 ] \
  && ok "back in the Past: still destroyed, as it was left ($p430 -> $p496)" || bad "Past again: machine $p430 -> $p496 Transporter_Destroyed=$(gp $O/free_destroy 496 Transporter_Destroyed)"
[ "$(col $O/free_destroy/trace.txt 527 4)/$(gp $O/free_destroy 527 Good_Future)" = R11C/1 ] && [ "$(col $O/free_destroy/trace.txt 1036 4)" = R12A ] \
  && [ "$(gp $O/free_destroy 1036 Good_Future_Count)" = 1 ] && ok "act finished in the Good Future after the destroy: Good Future credit (Good_Future_Count 1)" \
  || bad "act end after the destroy: $(col $O/free_destroy/trace.txt 527 4)/$(gp $O/free_destroy 527 Good_Future) $(col $O/free_destroy/trace.txt 1036 4) Good_Future_Count=$(gp $O/free_destroy 1036 Good_Future_Count)"
# a fresh Past load (object continuity off) reads the flag: destroyed
{ echo "210 tfpast down"; echo "211 tfpast up"; destroy; echo "440 tfpresent down"; echo "441 tfpresent up"
  echo "456 tfpast down"; echo "457 tfpast up"; echo "464 objs Transporter"; } > $O/free_fresh.input
RSDK_OBJ_CONT=off RSDK_TF_GAMEMODE=free play $O/free_fresh 470 $O/free_fresh.input
[ "$(machine $O/free_fresh 464)" = 2/0 ] && ok "ObjectContinuity=off: the reloaded Past shows the machine destroyed (prop 2)" || bad "continuity off: machine $(machine $O/free_fresh 464)"

echo "== debug keys in Classic: F3 to the Good Future does not destroy it either"
{ echo "210 F3 down"; echo "211 F3 up"; echo "220 gprint Transporter_Destroyed"; echo "226 F2 down"; echo "227 F2 up"; echo "234 objs Transporter"
  echo "234 gprint Transporter_Destroyed"; } > $O/classic_keys.input
RSDK_TF_GAMEMODE=classic play $O/classic_keys 240 $O/classic_keys.input
[ "$(col $O/classic_keys/trace.txt 220 4)" = R11C ] && [ "$(machine $O/classic_keys 234)" = 0/0 ] && [ "$(gp $O/classic_keys 234 Transporter_Destroyed)" = 0 ] \
  && ok "Classic F3 then F2: machine operative, Transporter_Destroyed 0" || bad "Classic debug keys: $(col $O/classic_keys/trace.txt 220 4) machine $(machine $O/classic_keys 234) TD=$(gp $O/classic_keys 234 Transporter_Destroyed)"

echo "== Classic and Rings unchanged"
{ echo "210 F2 down"; echo "211 F2 up"; destroy; echo "440 F1 down"; echo "441 F1 up"; echo "448 gprint Good_Future"; echo "456 F3 down"; echo "457 F3 up"
  echo "464 gprint Good_Future"; echo "464 gprint Transporter_Destroyed"; actend 472 700; echo "980 gprint Good_Future_Count"; } > $O/classic.input
RSDK_TF_GAMEMODE=classic play $O/classic 990 $O/classic.input
[ "$(gp $O/classic 448 Good_Future)" = 1 ] && [ "$(gp $O/classic 464 Good_Future)/$(gp $O/classic 464 Transporter_Destroyed)" = 1/1 ] \
  && [ "$(col $O/classic/trace.txt 980 4)/$(gp $O/classic 980 Good_Future_Count)" = R12A/1 ] && ok "Classic: destroy, Present, Good Future, act end: both flags 1, credit 1" \
  || bad "Classic: Present GF=$(gp $O/classic 448 Good_Future), GF $(gp $O/classic 464 Good_Future)/$(gp $O/classic 464 Transporter_Destroyed), end $(col $O/classic/trace.txt 980 4)/$(gp $O/classic 980 Good_Future_Count)"
{ echo "205 pvalue 0 50"; echo "210 tfpast down"; echo "211 tfpast up"; destroy; echo "440 tffuture down"; echo "441 tffuture up"
  echo "456 tffuture down"; echo "457 tffuture up"; echo "464 gprint Good_Future"; echo "464 gprint Transporter_Destroyed"; } > $O/rings.input
RSDK_TF_GAMEMODE=rings play $O/rings 470 $O/rings.input
[ "$(col $O/rings/trace.txt 448 4)" = R11A ] && [ "$(col $O/rings/trace.txt 464 4)" = R11C ] && [ "$(gp $O/rings 464 Good_Future)/$(gp $O/rings 464 Transporter_Destroyed)" = 1/1 ] \
  && ok "Rings: destroy in the Past, B, B: the Good Future (vanilla rule), both flags 1" || bad "Rings destroy: $(col $O/rings/trace.txt 448 4) $(col $O/rings/trace.txt 464 4) $(gp $O/rings 464 Good_Future)/$(gp $O/rings 464 Transporter_Destroyed)"
{ echo "205 pvalue 0 50"; echo "210 tffuture down"; echo "211 tffuture up"; echo "220 gprint Good_Future"; actend 230 700; echo "740 gprint Good_Future_Count"; } > $O/rings_bad.input
RSDK_TF_GAMEMODE=rings play $O/rings_bad 750 $O/rings_bad.input
[ "$(col $O/rings_bad/trace.txt 220 4)/$(gp $O/rings_bad 220 Good_Future)" = R11D/0 ] && [ "$(col $O/rings_bad/trace.txt 740 4)/$(gp $O/rings_bad 740 Good_Future_Count)" = R12A/0 ] \
  && ok "Rings without the destroy: B goes to the Bad Future, no credit" || bad "Rings no destroy: $(col $O/rings_bad/trace.txt 220 4)/$(gp $O/rings_bad 220 Good_Future) end $(col $O/rings_bad/trace.txt 740 4)/$(gp $O/rings_bad 740 Good_Future_Count)"

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
