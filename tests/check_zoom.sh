#!/bin/bash
# Zoom out (#52): [TimeFlash] Zoom=0|1|2 renders a 1x / 1.25x / 1.5x larger screen (240 / 300 / 360 lines, same aspect) in zones.
# For every zone in ZONES (default R11A and R31A) and every level it boots the act, takes screenshots of the title card, the
# HUD, the pause menu, a Free mode time travel with the tiles transition (mid-way and after) and checks:
#   - no crash: exit code 0 and a full trace; the run log reports the zoomed screen size, the PNGs have that size;
#   - HUD: the SCORE label is in the top left and the lives counter at the bottom left (same pixels as the default level);
#   - objects at the new screen edge are active: entities beyond the default activation range (right of the default
#     screen + 128 px) but inside the zoomed one move between two frames (R11A: the Mosqui badniks); none do at the default level;
#   - the pause menu opens (stage mode paused) and the time travel reaches the Past (stage folder R?1B);
#   - a live switch (`tfset zoomcycle`) in a running zone changes the size at once, keeps the picture centred on Sonic, and
#     waits while paused;
#   - special stage / title stay at the default size (a zoom 2 run through the dev stage list's special stage 1);
#   - BASE=<dir with a build of main>: the default level (Zoom=0) gives the same trace and screenshots as main, byte for byte.
# Screenshots are copied to results/issue52/.
# usage: tools/remote.sh 'tests/check_zoom.sh'     (BASE=~/tf-zoom-base tests/check_zoom.sh to also compare with main)
set -u
cd "$(dirname "$0")/.."
ZONES=${ZONES:-"R11A:0 R31A:10"}
W0=$(grep -m1 '^ScreenWidth=' game/settings.ini | cut -d= -f2); W0=${W0:-530}
OUT=shots/issue52; RES=results/issue52
mkdir -p $OUT $RES
fail=0
ok()  { echo "ok:   $*"; }
bad() { echo "FAIL: $*"; fail=1; }
play() { tools/play.sh "$@" >/dev/null; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
H=(240 300 360)
width() { echo $(( (W0 * ${H[$1]} + 120) / 240 & ~1 )); }
dims() { identify -format '%wx%h' "$1" 2>/dev/null; }
# HUD check: the HUD's own pixels (white, black, yellow) of a region of the default-level shot (file0 x0 y0) are in the same
# place in another shot (file1 x1 y1), w x h; prints the share that matches (the level behind the HUD differs between zooms)
hudmatch() {
  python3 - "$@" <<'PY'
import subprocess, sys
f0, x0, y0, f1, x1, y1, w, h = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4], int(sys.argv[5]), int(sys.argv[6]), int(sys.argv[7]), int(sys.argv[8])
def px(f, x, y):
    out = subprocess.run(["convert", f, "-crop", "%dx%d+%d+%d" % (w, h, x, y), "+repage", "-depth", "8", "rgb:-"], capture_output=True).stdout
    return [out[i:i + 3] for i in range(0, len(out), 3)]
a, b = px(f0, x0, y0), px(f1, x1, y1)
hud = lambda c: c in (b"\xe7\xe3\xe7", b"\x00\x00\x00", b"\xe7\xe3\x00")
idx = [i for i, c in enumerate(a) if hud(c)]
same = sum(1 for i in idx if i < len(b) and b[i] == a[i])
print("%d" % (100 * same // max(1, len(idx))) if len(idx) > 20 else "0")
PY
}
EXIT=640
SHOTS=30,120,250,380,470,520,630
cat > $OUT/zoom.input <<'EOF'
# #52 zoom check: stand at the act start, dump objects twice (edge activity), pause / unpause, Free mode travel to the Past
300 objs *
340 objs *
360 start down
361 start up
420 start down
421 start up
460 tfpast down
461 tfpast up
EOF
export RSDK_TF_GAMEMODE=free RSDK_TRANS_STYLE=tiles

for zp in $ZONES; do
  Z=${zp%%:*}; POS=${zp##*:}
  for L in 0 1 2; do
    D=$OUT/${Z}_z$L
    STAGE_POS=$POS RSDK_TF_ZOOM=$L play $D $EXIT $OUT/zoom.input $SHOTS
    n=$(wc -l < $D/trace.txt 2>/dev/null || echo 0)
    if [ "$n" -eq $((EXIT + 1)) ] && ! grep -qiE "segmentation|abort|script error" $D/run.log; then ok "$Z zoom $L: ran $EXIT frames"; else bad "$Z zoom $L: trace $n lines (crash?)"; tail -5 $D/run.log; continue; fi
    w=$(width $L); h=${H[$L]}
    [ "$(dims $D/frame00250.png)" = "${w}x$h" ] && ok "$Z zoom $L: screen ${w}x$h" || bad "$Z zoom $L: screenshot $(dims $D/frame00250.png), want ${w}x$h"
    [ $L = 0 ] || grep -q "TF: zoom $L: screen ${w}x$h" $D/run.log || bad "$Z zoom $L: no 'TF: zoom $L: screen' line"
    # HUD: SCORE label top left, lives bottom left (same pixels as the default level)
    if [ $L -gt 0 ]; then
      B=$OUT/${Z}_z0
      m=$(hudmatch $B/frame00250.png 14 8 $D/frame00250.png 14 8 50 16)
      [ "$m" -ge 90 ] && ok "$Z zoom $L: HUD SCORE label top left ($m% of its pixels)" || bad "$Z zoom $L: HUD SCORE label not top left ($m%)"
      m=$(hudmatch $B/frame00250.png 14 210 $D/frame00250.png 14 $((h - 30)) 46 22)
      [ "$m" -ge 90 ] && ok "$Z zoom $L: HUD lives bottom left, y $((h - 30)) ($m% of its pixels)" || bad "$Z zoom $L: HUD lives not at the bottom left ($m%)"
    fi
    # objects beyond the default activation range (screen + 128 px) but inside the zoomed one: moving = active
    mv=$(python3 - $D/trace.txt $D/run.log $W0 $w $h <<'EOF'
import re, sys
tr, log, w0, w, h = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
xs = ys = None
for l in open(tr):
    f = l.split()
    if f and f[0] == "300": xs, ys = int(f[13]), int(f[14])
d = {}
for l in open(log):
    m = re.match(r"TH: objs frame=(\d+) \S+ (\S+) ent=(\d+) x=(-?\d+) y=(-?\d+) state=(-?\d+)", l)
    if m: d.setdefault(int(m.group(3)), {})[int(m.group(1))] = (m.group(2), int(m.group(4)), int(m.group(5)), int(m.group(6)))
band = moved = 0; names = []
for e, v in d.items():
    if 300 not in v or 340 not in v: continue
    n, x, y, s = v[300]
    if n in ("PlayerObject", "HUD", "TitleCard", "StageSetup") or ys is None: continue
    # right of the default screen's activation border, left of the zoomed one, vertically inside both
    if xs + w0 + 0x80 < x < xs + max(w, w0) + 0x80 and ys - 0x100 < y < ys + 240 + 0x100:
        band += 1
        if v[340][1:] != v[300][1:]: moved += 1; names.append(n)
print(band, moved, ",".join(sorted(set(names))))
EOF
)
    set -- $mv; nb=${1:-0}; nm=${2:-0}
    if [ $L = 0 ]; then [ "$nm" = 0 ] && ok "$Z zoom 0: nothing beyond the default activation range moves" || bad "$Z zoom 0: $nm objects beyond the range move"
    elif [ "$nb" -gt 0 ]; then
      if [ "$nm" -gt 0 ]; then ok "$Z zoom $L: $nm of $nb objects in the new edge band are active (${3:-})"; elif [ $Z = R11A ]; then bad "$Z zoom $L: none of $nb edge-band objects moved"; else echo "note: $Z zoom $L: $nb static objects in the edge band (no movers to check)"; fi
    else [ $Z = R11A ] && bad "$Z zoom $L: no objects in the edge band" || echo "note: $Z zoom $L: no objects in the edge band"; fi
    # pause menu (stage mode 2) and the time travel to the Past
    pm=$(awk '$1==380{print $6}' $D/trace.txt); [ "$pm" = 2 ] && ok "$Z zoom $L: paused at 380" || bad "$Z zoom $L: stage mode $pm at 380 (want 2 = paused)"
    st=$(awk '$1==630{print $4}' $D/trace.txt); want=${Z%A}B
    [ "$st" = "$want" ] && ok "$Z zoom $L: travelled to $st" || bad "$Z zoom $L: stage $st at 630 (want $want)"
    grep -q "transition" $D/run.log && ok "$Z zoom $L: transition played" || echo "note: $Z zoom $L: no transition line in the log"
    for f in 30 120 250 380 470 520 630; do cp $D/$(printf frame%05d.png $f) $RES/${Z}_zoom${L}_f$f.png 2>/dev/null; done
  done
done

# live switch in a running zone: 0 -> 1 -> 2 -> 0 -> 2, the picture stays centred on Sonic
cat > $OUT/live.input <<'EOF'
# R11A flat stretch, standing (teleport snaps the camera onto Sonic)
240 teleport 4806 236 0
260 tfset zoomcycle 1
300 tfset zoomcycle 1
340 tfset zoomcycle 1
380 tfset zoom 2
EOF
D=$OUT/live; RSDK_TF_ZOOM=0 play $D 400 $OUT/live.input 259,261,299,301,339,341,379,381
for fr in 259:240 261:300 299:300 301:360 339:360 341:240 379:240 381:360; do
  f=${fr%%:*}; h=${fr##*:}; L=0; [ $h = 300 ] && L=1; [ $h = 360 ] && L=2
  [ "$(dims $D/frame00$f.png)" = "$(width $L)x$h" ] && ok "live: frame $f is $(width $L)x$h" || bad "live: frame $f is $(dims $D/frame00$f.png), want $(width $L)x$h"
done
python3 - $D/trace.txt $W0 <<'PY' && ok "live: Sonic stays at the picture centre across the switches" || bad "live: the picture jumped"
import sys
w0 = int(sys.argv[2]); H = {0: 240, 1: 300, 2: 360}
rows = {int(l.split()[0]): l.split() for l in open(sys.argv[1]) if l[0].isdigit()}
def rel(f, lv):
    r = rows[f]; w = (w0 * H[lv] + 120) // 240 & ~1
    return int(r[6]) - int(r[13]) - w // 2
bad = 0
for f, a, b in ((260, 0, 1), (300, 1, 2), (340, 2, 0), (380, 0, 2)):
    d = abs(rel(f + 1, b) - rel(f - 1, a))
    print("  switch at %d: Sonic %+d px from the centre before, %+d after" % (f, rel(f - 1, a), rel(f + 1, b)))
    if d > 24: bad = 1
sys.exit(bad)
PY
for f in 259 261 299 301 339 341; do cp $D/frame00$f.png $RES/live_f$f.png 2>/dev/null; done

# a change while paused waits until the game runs again (the paused stage does not redraw its tile layers)
cat > $OUT/pause.input <<'EOF'
360 start down
361 start up
380 tfset zoom 2
420 start down
421 start up
EOF
D=$OUT/pause; RSDK_TF_ZOOM=0 play $D 480 $OUT/pause.input 379,400,440,479
back=$(awk '$1>421 && $6==1 {print $1; exit}' $D/trace.txt)
# (paused, the shot is the pause status panel's UI composite at 3x, #67)
pd=$(dims $D/frame00400.png); { [ "$pd" = "${W0}x240" ] || [ "$pd" = "$((W0 * 3))x720" ]; } && ok "pause: a change while paused waits (frame 400 ${W0}x240)" || bad "pause: frame 400 is $(dims $D/frame00400.png) while paused"
[ "$(dims $D/frame00479.png)" = "$(width 2)x360" ] && ok "pause: applied once the game runs again (running from frame $back, $(width 2)x360)" || bad "pause: frame 479 is $(dims $D/frame00479.png)"
grep -q "TF: zoom 2: screen" $D/run.log && ok "pause: $(grep -m1 'TF: zoom 2: screen' $D/run.log)" || bad "pause: never applied"
cp $D/frame00400.png $RES/pause_change_waits_f400.png 2>/dev/null; cp $D/frame00479.png $RES/pause_after_f479.png 2>/dev/null

# act end at Zoom=2 (R11A sign post, no skip): results screen, then R12A loads zoomed
printf '200 teleport 10250 470 0\n200 right down\n' > $OUT/actend.input
D=$OUT/actend_z2; RSDK_TF_SKIPACTEND=0 RSDK_TF_ZOOM=2 play $D 1600 $OUT/actend.input 400,700,900,1100,1590
n=$(wc -l < $D/trace.txt 2>/dev/null || echo 0)
st=$(awk '$1==1590{print $4}' $D/trace.txt)
[ "$n" -eq 1601 ] && [ "$st" = R12A ] && ok "act end at Zoom=2: results, then $st" || bad "act end at Zoom=2: $n trace lines, stage $st at 1590"
[ "$(dims $D/frame01590.png)" = "$(width 2)x360" ] && ok "act end at Zoom=2: R12A is zoomed too" || bad "act end: R12A frame is $(dims $D/frame01590.png)"
for f in 400 700 900 1100 1590; do cp $D/$(printf frame%05d.png $f) $RES/actend_zoom2_f$f.png 2>/dev/null; done

# special stage (dev stage list 3) at Zoom=2 stays 240 lines
D=$OUT/special_z2; STAGE_LIST=3 STAGE_POS=0 RSDK_TF_ZOOM=2 play $D 200 "" 150
[ "$(dims $D/frame00150.png)" = "${W0}x240" ] && ok "special stage at Zoom=2: ${W0}x240 (not zoomed)" || bad "special stage at Zoom=2: $(dims $D/frame00150.png)"
cp $D/frame00150.png $RES/special_zoom2.png 2>/dev/null

# the default level is the main build's game, byte for byte
if [ -n "${BASE:-}" ]; then
  cp $OUT/zoom.input "$BASE/shots/z52_zoom.input" 2>/dev/null || { mkdir -p "$BASE/shots"; cp $OUT/zoom.input "$BASE/shots/z52_zoom.input"; }
  for zp in $ZONES; do
    Z=${zp%%:*}; POS=${zp##*:}
    (cd "$BASE" && cp tools/settings.dev.ini game/settings.ini && STAGE_POS=$POS tools/play.sh shots/z52_base_$Z $EXIT shots/z52_zoom.input $SHOTS >/dev/null)
    diff -q "$BASE/shots/z52_base_$Z/trace.txt" $OUT/${Z}_z0/trace.txt >/dev/null && ok "$Z zoom 0 vs main: trace identical" || bad "$Z zoom 0 vs main: trace differs"
    for f in "$BASE"/shots/z52_base_$Z/frame*.png; do
      cmp -s "$f" $OUT/${Z}_z0/$(basename "$f") || { bad "$Z zoom 0 vs main: $(basename "$f") differs"; continue; }
    done
    ok "$Z zoom 0 vs main: screenshots compared ($(ls "$BASE"/shots/z52_base_$Z/frame*.png | wc -l))"
  done
fi
echo "screenshots: $RES"
echo "RESULT: $([ $fail = 0 ] && echo PASS || echo FAIL)"
exit $fail
