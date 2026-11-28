#!/bin/bash
# Contact sheets + GIFs for the play modes (#20-#23): the HUD selector states (zoomed crops) and one travel per mode with the
# default sweep transition. Writes shots/issue20/.
# usage: TF_DIR=tf20 tools/remote.sh 'tests/issue20_sheets.sh'
set -u
cd "$(dirname "$0")/.."
tools/setup.sh >/dev/null 2>&1   # remote.sh rsync --delete drops game/settings.ini
cp tools/settings.dev.ini game/settings.ini
export STAGE_POS=0
O=shots/issue20; mkdir -p $O
swapf() { grep "^TF: swap frame=" $1/run.log | head -1 | sed 's/.*frame=\([0-9]*\).*/\1/'; }

# ---- one travel per mode, every 3 frames from 6 before the swap ----
travel() { # name mode input exit extra-env title
  local name=$1 mode=$2 inp=$3 ex=$4 extra=$5 title=$6 R=shots/i20_$1
  env $extra RSDK_TF_GAMEMODE=$mode tools/play.sh $R $ex $inp >/dev/null
  local F; F=$(swapf $R)
  [ -n "$F" ] || { echo "$name: no swap"; return; }
  env $extra RSDK_TF_GAMEMODE=$mode tools/play.sh $R $ex $inp $(seq -s, $((F - 6)) 3 $((F + 42))) >/dev/null
  python3 tools/trans_sheet.py $R $O/travel_$name "$title (swap at frame $F, sweep)" 6 >/dev/null && echo "travel_$name: swap at $F"
}
travel rings rings tests/md_rings.input 360 "" "Rings: A = Past, D = travel for 10 rings (25 -> 15)"
travel free free tests/md_rings.input 360 "" "Free: A = Past, D = travel, no cost"
travel modern modern tests/md_modern.input 360 "RSDK_TF_MODERNRUN=25" "Modern: 1 credit, A = Past, D = arm, fires after the run (ModernRunFrames=25 here)"
travel modern90 modern tests/md_modern_post.input 470 "" "Modern: Past post = 1 credit, S = Future, D = arm, 90-frame run -> Bad Future"
travel classic classic tests/gw_flat.input 420 "RSDK_TF_RUNFRAMES=25" "Classic: post (test aid) + run at speed (RunFrames=25 here)"

# ---- HUD selector states: zoomed crops of the bottom-left HUD ----
R=shots/i20_hud_rings;   RSDK_TF_GAMEMODE=rings tools/play.sh $R 345 tests/md_rings.input 304,306,309,341 >/dev/null
R2=shots/i20_hud_modern; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 tools/play.sh $R2 330 tests/md_modern.input 302,303,305,306,318,319 >/dev/null
R3=shots/i20_hud_post;   RSDK_TF_GAMEMODE=modern tools/play.sh $R3 340 tests/md_modern_post.input 300,312,331,334 >/dev/null
printf '200 right down\n240 F5 down\n241 F5 up\n' > tests/md_f5_sheet.input
R4=shots/i20_f5;         RSDK_TF_GAMEMODE=rings tools/play.sh $R4 300 tests/md_f5_sheet.input 241,250 >/dev/null 2>&1 || true
python3 - "$O" <<'EOF'
import sys
from PIL import Image, ImageDraw
O = sys.argv[1]
cells = [
  ("shots/i20_hud_rings/frame00304.png", "Rings: nothing picked"),
  ("shots/i20_hud_rings/frame00306.png", "Rings: Past picked, 25 rings (solid = can travel)"),
  ("shots/i20_hud_rings/frame00341.png", "Rings: Past picked, 5 rings (faint = can't pay)"),
  ("shots/i20_hud_modern/frame00302.png", "Modern: 1 credit, no pick (sign alternates)"),
  ("shots/i20_hud_modern/frame00305.png", "Modern: Past picked, not armed (faint)"),
  ("shots/i20_hud_modern/frame00306.png", "Modern: armed (solid)"),
  ("shots/i20_hud_modern/frame00318.png", "Modern: charging (flicker on)"),
  ("shots/i20_hud_modern/frame00319.png", "Modern: charging (flicker off)"),
  ("shots/i20_hud_post/frame00300.png", "Modern: before the Past post"),
  ("shots/i20_hud_post/frame00312.png", "Modern: post touched = x1 credit"),
  ("shots/i20_hud_post/frame00331.png", "Modern: Future picked"),
  ("shots/i20_hud_post/frame00334.png", "Modern: armed for the Future"),
]
box = (0, 196, 150, 240); S = 3
cw, ch = (box[2] - box[0]) * S, (box[3] - box[1]) * S
cols = 3; rows = (len(cells) + cols - 1) // cols
sheet = Image.new("RGB", (cols * (cw + 8) + 8, 26 + rows * (ch + 26)), (24, 24, 28))
d = ImageDraw.Draw(sheet)
d.text((8, 6), "TimeFlash HUD selector (#20-#23): the vanilla time post sign + the HUD's own X and digits, 3x zoom", fill=(255, 255, 255))
for i, (f, label) in enumerate(cells):
    x = 8 + (i % cols) * (cw + 8); y = 26 + (i // cols) * (ch + 26)
    d.text((x, y), label, fill=(210, 210, 210))
    try:
        im = Image.open(f).convert("RGB").crop(box).resize((cw, ch), Image.NEAREST)
        sheet.paste(im, (x, y + 14))
    except Exception as e:
        d.text((x, y + 30), "missing: " + str(e)[:60], fill=(255, 80, 80))
sheet.save(O + "/hud_selector.png", optimize=True)
# F5 notice (full frames)
try:
    a = Image.open("shots/i20_f5/frame00241.png").convert("RGB"); b = Image.open("shots/i20_f5/frame00250.png").convert("RGB")
    n = Image.new("RGB", (a.width * 2 + 12, a.height + 20), (24, 24, 28)); dn = ImageDraw.Draw(n)
    dn.text((4, 4), "F5: on-screen mode notice (built-in pixel font), frames 241 and 250", fill=(255, 255, 255))
    n.paste(a, (4, 18)); n.paste(b, (a.width + 8, 18)); n = n.resize((n.width * 2, n.height * 2), Image.NEAREST)
    n.save(O + "/f5_notice.png", optimize=True)
except Exception as e:
    print("f5 notice:", e)
# animated GIF of the Modern HUD from arming through the charge (2x frames of the crop)
EOF
R5=shots/i20_hud_anim; RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 tools/play.sh $R5 340 tests/md_modern.input $(seq -s, 300 1 334) >/dev/null
python3 - "$O" <<'EOF'
import sys, glob
from PIL import Image
O = sys.argv[1]
fs = sorted(glob.glob("shots/i20_hud_anim/frame*.png"))
ims = [Image.open(f).convert("RGB").crop((0, 150, 260, 240)).resize((780, 270), Image.NEAREST) for f in fs]
if ims:
    ims[0].save(O + "/hud_modern_charge.gif", save_all=True, append_images=ims[1:], duration=1000 // 30, loop=0)
EOF
rm -rf shots/i20_*
ls -la $O
