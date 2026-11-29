#!/bin/bash
# Camera style (#42): CameraStyle=classic is the Sonic CD camera unchanged, CameraStyle=mania follows Sonic the way Sonic Mania does.
# usage: tools/remote.sh 'tests/check_camera.sh'            (needs the built game; about 2 minutes on 8 vCPU)
#        BASE=~/tf-main tests/check_camera.sh              also runs every classic scenario on a build of main in that dir, live
#        GOLDEN=write tests/check_camera.sh                only on a build of main: rewrites tests/check_camera.golden
# Classic: trace (it has xscroll / yscroll, columns 14 / 15) and screenshots of every scenario must be byte-identical to
# tests/check_camera.golden, which was written by the main build before #42 (same Data.rsdk), with CameraStyle=classic and
# with no CameraStyle at all (#54 rewrote the push lines: tests/swap_sweep.input lands beside a pipe instead of on top of it). Mania: Sonic stays in Mania's window across jumps, falls, slopes, tubes, water, the act 3 boss and
# time travel; special stages and the title are untouched; the live switch does not jump.
# Trace columns: 1 frame 2 list 4 stage 7 px 8 py 13 player state 15 yscroll 20 ... 32 grav (1 = air). Sonic's screen row = py - yscroll.
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
cp tools/settings.dev.ini game/settings.ini   # remote.sh rsync --delete drops it
export RSDK_TF_CLASSICMENUS=1                   # #36: the title scenario is the original title (the golden), not the TimeFlash front end
GF=tests/check_camera.golden

# name list pos frames input shots
SCEN="jump 1 0 420 tests/cam_jump.input 260,300,320
run 1 0 700 tests/hold_right.input 400,600
fall 1 0 420 tests/cam_fall.input 260,320
look 1 0 700 tests/cam_look.input 400,650
travel 1 0 600 tests/cam_travel.input 300,350,441,521
push 1 0 700 tests/swap_sweep.input 299,301,449,451
travel2 1 4 700 tests/r12a_trans.input 539,540,541
tube 1 14 1000 tests/hold_right.input 420,600
water 1 20 1200 tests/hold_right.input 1000
boss 1 8 1700 tests/hop_right.input 1600
special 3 0 600 tests/hold_right.input 400
title 0 0 600 - 300"

sums() { (cd "$1" && md5sum trace.txt frame*.png 2>/dev/null) | sed "s|^|$2 |"; }
runall() { # $1 = shots prefix, rest = env. One at a time: tools/play.sh writes the start stage into game/settings.ini.
    local pre=$1; shift
    echo "$SCEN" | while read -r n l p f in sh; do
        [ "$in" = - ] && in=""
        # the title scenario boots the real title screen (StartStage only applies while StartingCategory/Scene are 0)
        if [ $n = title ]; then sed -i 's/^StartStage=.*/StartStage=Title/' game/settings.ini; else sed -i 's/^StartStage=.*/StartStage=R11A/' game/settings.ini; fi
        for t in 1 2 3; do # a short trace = the X server was not up in time
            env "$@" STAGE_LIST=$l STAGE_POS=$p tools/play.sh shots/${pre}_$n $f $in $sh >/dev/null
            [ "$(wc -l < shots/${pre}_$n/trace.txt 2>/dev/null || echo 0)" = $((f + 1)) ] && break
        done
    done
}
allsums() { echo "$SCEN" | while read -r n rest; do sums shots/${1}_$n $n; done; }

if [ "${GOLDEN:-}" = write ]; then
    runall cg
    allsums cg > $GF
    echo "wrote $GF ($(wc -l < $GF) lines)"; exit 0
fi

echo "== classic is unchanged (trace + screenshots vs $GF)"
runall cc RSDK_TF_CAMERA=classic
runall cd
allsums cc > shots/cam_classic.sums; allsums cd > shots/cam_default.sums
if diff -q $GF shots/cam_classic.sums >/dev/null; then ok "CameraStyle=classic: $(wc -l < $GF) traces and screenshots identical to main"; else bad "classic differs from main: $(diff $GF shots/cam_classic.sums | grep '^>' | awk '{print $2"/"$4}' | tr '\n' ' ')"; fi
if diff -q $GF shots/cam_default.sums >/dev/null; then ok "no CameraStyle (default): identical to main"; else bad "default differs from main"; fi
grep -q "^TF: camera style classic" shots/cd_jump/run.log && ok "default style is classic" || bad "default style: $(grep 'camera style' shots/cd_jump/run.log)"
if [ -n "${BASE:-}" ]; then
    here=$(pwd); cp tests/cam_*.input "$BASE/tests/"
    (cd "$BASE" && cp tools/settings.dev.ini game/settings.ini && SCEN="$SCEN" && runall cb)
    for n in $(echo "$SCEN" | awk '{print $1}'); do
        if diff -q <(sums "$BASE/shots/cb_$n" $n) <(sums shots/cc_$n $n) >/dev/null; then ok "live vs the main build in $BASE: $n identical"; else bad "live vs main: $n differs"; fi
    done
fi

echo "== mania"
runall cm RSDK_TF_CAMERA=mania
grep -q "^TF: camera style mania" shots/cm_jump/run.log && ok "RSDK_TF_CAMERA=mania picked" || bad "mania not picked"
row() { awk -v f="$2" 'NR>1 && $1==f {print $8-$15}' "$1/trace.txt"; }
ys()  { awk -v f="$2" 'NR>1 && $1==f {print $15}' "$1/trace.txt"; }
# frames a scenario is alive and in a zone stage: list 1, not dying / drowning, and not the frame of a teleport or stage change
alive() { awk 'NR>1 && $1>=2 && $2==1 && $13 !~ /Death|Drown|Dead/ {print}' "$1/trace.txt"; } # frames 0-1: stage start, the screen is placed

for n in jump run fall look travel travel2 push tube water boss; do
    # Sonic on screen: his centre at least 16 px inside the 240 px picture, every live frame
    # (unless classic loses him there too: R11A's run ends with a ramp launch over the top of the level)
    r=$(alive shots/cm_$n | awk -v C=shots/cc_$n/trace.txt 'BEGIN{while((getline l < C)>0){split(l,a," "); cr[a[1]]=a[8]-a[15]}} {r=$8-$15; c=cr[$1]; if ((r<16||r>224) && c>=16 && c<=224) {print $1":"r; exit}}')
    [ -z "$r" ] && ok "$n: Sonic always on screen (rows $(alive shots/cm_$n | awk 'BEGIN{a=999;b=-999}{r=$8-$15; if(r<a)a=r; if(r>b)b=r} END{print a".."b}'))" || bad "$n: Sonic off screen at frame $r"
    # the camera never jumps: at most 24 px a frame (Mania's cap), except where the stage, a teleport or Sonic himself jumped
    # the picture moves at most 24 px a frame (+2 for looking), more only when Sonic himself jumped (a time travel that remaps him)
    # (a time travel frame is checked below: the boundaries of the new period apply at once there, as in classic)
    j=$(alive shots/cm_$n | awk 'p!="" && $4==s {d=$15-p; if(d<0)d=-d; m=$8-q; if(m<0)m=-m; if(d>26 && d>m+26) {print $1":"$15-p; exit}} {p=$15; q=$8; s=$4}')
    [ -z "$j" ] && ok "$n: picture moves at most 24 px a frame" || bad "$n: picture jumped at frame $j"
done

T=shots/cm_jump; C=shots/cc_jump
# take-off at 240: in the air the window is 32 px (+5 px of the rolling offset), so the camera does not move until Sonic is 32 px above
# (the rolling offset shifts the target 5 px up at take-off, so both move a few px)
d=$(( $(ys $T 239) - $(ys $T 245) )); dc=$(( $(ys $C 239) - $(ys $C 245) ))
[ $d -le $dc ] && ok "jump: camera no faster than classic at take-off (classic $dc px) for the first 32 px of the jump ($d px by frame 245; Sonic rose $(( $(awk '$1==239{print $8}' $T/trace.txt) - $(awk '$1==245{print $8}' $T/trace.txt) )) px)" || bad "jump: camera moved $d px early (classic $dc)"
lo=$(awk 'NR>1 && $1>=240 && $1<=301 {r=$8-$15; if(min==""||r<min)min=r; if(r>max)max=r} END{print min" "max}' $T/trace.txt)
[ "$lo" = "77 141" ] && ok "jump: Sonic rides the window, rows 77..141 (focus 104 -32 / +32, plus the 5 px rolling offset)" || bad "jump: rows $lo"
# landing at 302: classic pulls him back to the focus in 6 frames, mania lets the window shut by 1/8 a frame
cr=$(row $C 312); mr=$(row $T 312)
[ "$cr" -le 101 ] && [ "$mr" -ge 112 ] && ok "jump: 10 frames after landing classic is back at row $cr, mania still eases (row $mr)" || bad "jump: after landing classic $cr mania $mr"
m=$(awk 'NR>1 && $1>=302 && $1<=329 {r=$8-$15; if(p!="" && r>p) {print $1; exit} p=r}' $T/trace.txt)
[ -z "$m" ] && ok "jump: after the landing mania eases back without overshooting (row $(row $T 302) -> $(row $T 329))" || bad "jump: ease not monotonic at $m"
r=$(row $T 410); [ "$r" -ge 102 ] && [ "$r" -le 106 ] && ok "jump: settled on the ground at row $r (Mania's focus: centre - 16 = 104)" || bad "jump: settled at $r"

T=shots/cm_look; C=shots/cc_look
# look up (Mania 96 px, CD 112 px), look down 96 px in both
cu=$(awk 'NR>1 && $1>=230 && $1<=420 {r=$8-$15; if(r>m)m=r} END{print m}' $C/trace.txt); mu=$(awk 'NR>1 && $1>=230 && $1<=420 {r=$8-$15; if(r>m)m=r} END{print m}' $T/trace.txt)
cdn=$(awk 'NR>1 && $1>=470 && $1<=660 {r=$8-$15; if(m==""||r<m)m=r} END{print m}' $C/trace.txt); mdn=$(awk 'NR>1 && $1>=470 && $1<=660 {r=$8-$15; if(m==""||r<m)m=r} END{print m}' $T/trace.txt)
[ $((cu - mu)) -ge 14 ] && [ $((cu - mu)) -le 18 ] && ok "look up: classic row $cu (112 px), mania $mu (96 px)" || bad "look up: classic $cu mania $mu"
[ $((cdn - mdn)) -ge -4 ] && [ $((cdn - mdn)) -le 4 ] && ok "look down: classic row $cdn, mania $mdn (96 px both)" || bad "look down: classic $cdn mania $mdn"
a=$(row $T 699); b=$(row $C 699); [ $((a - b)) -ge -4 ] && [ $((a - b)) -le 4 ] && ok "look: coming back from looking down like classic (row $a, classic $b)" || bad "look: return mania $a classic $b"

T=shots/cm_fall
# fall from the sky (teleport at 240, lands at 314): window 32 px, so he falls to row 136 and stays there
r=$(awk 'NR>1 && $1>=258 && $1<=313 {r=$8-$15; if(r!=136) {print $1":"r; exit}}' $T/trace.txt)
[ -z "$r" ] && ok "fall: Sonic held at the bottom of the window (row 136) all the way down" || bad "fall: row $r"

T=shots/cm_travel
sw=$(grep -c "^TF: swap frame=" $T/run.log)
[ "$sw" = 4 ] && ok "travel: 4 swaps (ground, rising, falling, back)" || bad "travel: $sw swaps"
for f in $(grep "^TF: swap frame=" $T/run.log | sed 's/.*frame=\([0-9]*\).*/\1/'); do
    # R11A is 16 chunks high, R11B/C/D 8: at 300 / 440 Sonic is remapped onto the smaller layout and both styles show its bottom
    # (the same picture); back in R11A (350 / 520) the picture follows at most 24 px a frame
    a=$(ys $T $((f-1))); b=$(ys $T $f); c=$(ys $T $((f+1))); cb=$(ys shots/cc_travel $f)
    [ "$b" = "$cb" ] || { [ $(( b > a ? b - a : a - b )) -le 26 ] && [ $(( c > b ? c - b : b - c )) -le 26 ]; } \
        && ok "travel at $f: picture carried (yscroll $a -> $b -> $c, classic $cb), Sonic at row $(row $T $f)" || bad "travel at $f: yscroll $a -> $b -> $c (classic $cb)"
done
T=shots/cm_travel2; f=$(grep "^TF: swap frame=" $T/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/')
a=$(row $T $((f-1))); b=$(row $T $f); ya=$(ys $T $((f-1))); yb=$(ys $T $f)
[ -n "$f" ] && [ $(( b > a ? b - a : a - b )) -le 8 ] && [ $(( yb > ya ? yb - ya : ya - yb )) -le 8 ] && ok "travel R12A -> Bad Future at $f (same layout): Sonic row $a -> $b, yscroll $ya -> $yb" || bad "travel2 at $f: row $a -> $b yscroll $ya -> $yb"
cmp -s shots/cm_travel/trace.txt <(RSDK_TF_CAMERA=mania STAGE_POS=0 tools/play.sh shots/cm_travel_again 600 tests/cam_travel.input >/dev/null; cat shots/cm_travel_again/trace.txt) && ok "travel: mania deterministic (two runs identical)" || bad "travel: mania runs differ"

T=shots/cm_push
grep -q "moved" $T/run.log; f=$(grep "^TF: swap frame=" $T/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/')
r=$(awk -v f="$f" 'NR>1 && $1>=f && $1<=f+60 {r=$8-$15; if(r<16||r>224){print $1":"r; exit}}' $T/trace.txt)
[ -z "$r" ] && ok "push (spawn fix moves Sonic on arrival): on screen for the 60 frames after the swap at $f" || bad "push: off screen $r"

for n in special title; do
    cmp -s shots/cc_$n/trace.txt shots/cm_$n/trace.txt && diff -q <(sums shots/cc_$n x) <(sums shots/cm_$n x) >/dev/null \
        && ok "$n: mania trace and screenshots identical to classic (camera not used there)" || bad "$n: mania differs from classic"
done
awk 'NR>1{print $4}' shots/cm_special/trace.txt | sort -u | grep -q "^SS" && ok "special: the special stage ran ($(awk 'NR>1{print $4}' shots/cm_special/trace.txt | sort -u | tr '\n' ' '))" || bad "special: stages $(awk 'NR>1{print $4}' shots/cm_special/trace.txt | sort -u | tr '\n' ' ')"

T=shots/cm_boss
# act 3 (R13C): hopping into the boss arena; the checks above (on screen, no jumps) cover the arena boundaries
grep -q "boss object near the camera\|boss-type objects in R13C" $T/run.log && ok "boss: R13C boss objects loaded ($(grep -o 'boss-type objects in R13C: .*' $T/run.log | head -1 | cut -c1-80))" || bad "boss: no boss in the log"
[ "$(awk '$1==1699{print $7}' $T/trace.txt)" = "$(awk '$1==1699{print $7}' shots/cc_boss/trace.txt)" ] && ok "boss: the camera does not change the game (same x at 1699 as classic)" || bad "boss: gameplay differs"

echo "== live switch (tfset camera, the Android / web setting)"
T=shots/cm_toggle; RSDK_TF_CAMERA=classic STAGE_POS=0 play $T 600 tests/cam_toggle.input
grep -q "^TF: camera style mania" $T/run.log && grep -q "^TF: camera style classic" $T/run.log && ok "switched to mania and back" || bad "switch not logged"
for f in 300 500; do
    a=$(ys $T $((f-1))); b=$(ys $T $f); c=$(ys $T $((f+1)))
    [ $(( b > a ? b - a : a - b )) -le 16 ] && [ $(( c > b ? c - b : b - c )) -le 16 ] && ok "switch at $f: no jump (yscroll $a $b $c)" || bad "switch at $f: yscroll $a $b $c"
done
cmp -s <(awk 'NR>1 && $1<300' $T/trace.txt) <(awk 'NR>1 && $1<300' shots/cc_run/trace.txt) && ok "switch: identical to classic before the switch" || bad "switch: differs before 300"

echo "== settings"
sed -i 's/^CameraStyle=.*/CameraStyle=mania/' game/settings.ini
T=shots/cm_ini; STAGE_POS=0 play $T 260 tests/cam_jump.input
grep -q "^TF: camera style mania" $T/run.log && ok "settings.ini CameraStyle=mania" || bad "ini mania: $(grep 'camera style' $T/run.log)"
grep -q "^CameraStyle=mania" game/settings.ini && ok "settings.ini keeps CameraStyle when the engine rewrites it" || bad "ini rewrite lost CameraStyle"
cp tools/settings.dev.ini game/settings.ini
[ "$(grep -l '^CameraStyle=classic' tools/settings.dev.ini tools/native/settings.native.ini web/settings.web.ini | wc -l)" = 3 ] && ok "shipped: CameraStyle=classic (dev, native, web)" || bad "shipped camera style"

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
