#!/bin/bash
# Media for #27 / #28: Modern time posts with the neutral TIME sign (vs the vanilla Classic sign), and the HUD in each mode
# (Free / Rings sign flash after a travel, Modern credits / armed). Writes shots/issue27/.
# usage: TF_DIR=tfbtn tools/remote.sh 'tests/issue27_sheets.sh'
set -u
cd "$(dirname "$0")/.."
cp tools/settings.dev.ini game/settings.ini
export STAGE_POS=0
O=shots/issue27; mkdir -p $O
for m in modern classic; do
  RSDK_TF_GAMEMODE=$m tools/play.sh shots/i27_post_$m 460 tests/md_post_slow.input 318,362,366,370,450 >/dev/null
done
RSDK_TF_GAMEMODE=free tools/play.sh shots/i27_free 400 tests/md_free.input 309,312,330,345,368 >/dev/null
RSDK_TF_GAMEMODE=rings tools/play.sh shots/i27_rings 340 tests/md_rings.input 309,312,330 >/dev/null
RSDK_TF_GAMEMODE=modern RSDK_TF_MODERNRUN=25 tools/play.sh shots/i27_modern 330 tests/md_modern.input 304,306,318,319 >/dev/null
python3 - "$O" <<'PY'
import sys, os
from PIL import Image, ImageDraw
O = sys.argv[1]
def sheet(cells, box, S, cols, title, out):
    cw, ch = (box[2] - box[0]) * S, (box[3] - box[1]) * S
    rows = (len(cells) + cols - 1) // cols
    im = Image.new("RGB", (cols * (cw + 8) + 8, 26 + rows * (ch + 26)), (24, 24, 28))
    d = ImageDraw.Draw(im)
    d.text((8, 6), title, fill=(255, 255, 255))
    for i, (f, label) in enumerate(cells):
        x = 8 + (i % cols) * (cw + 8); y = 26 + (i // cols) * (ch + 26)
        d.text((x, y), label, fill=(210, 210, 210))
        try:
            c = Image.open(f).convert("RGB").crop(box).resize((cw, ch), Image.NEAREST)
            im.paste(c, (x, y + 14))
        except Exception as e:
            d.text((x, y + 30), "missing: " + str(e)[:60], fill=(255, 80, 80))
    im.save(out, optimize=True)
    print("wrote", out)
sheet([("shots/i27_post_modern/frame00318.png", "Modern: post = credit, sign says TIME"),
       ("shots/i27_post_modern/frame00366.png", "Modern: touched, spinning"),
       ("shots/i27_post_modern/frame00450.png", "Modern: used (dim TIME)"),
       ("shots/i27_post_classic/frame00318.png", "Classic: vanilla PAST post"),
       ("shots/i27_post_classic/frame00366.png", "Classic: spinning"),
       ("shots/i27_post_classic/frame00450.png", "Classic: used")],
      (0, 0, 320, 240), 2, 3, "#27 Modern time posts: neutral TIME sign (DrawRect + 5x7 pixel font, no game art) vs Classic", O + "/posts.png")
sheet([("shots/i27_post_modern/frame00318.png", "Modern TIME sign (4x)"), ("shots/i27_post_classic/frame00318.png", "Classic PAST sign (4x)")],
      (110, 40, 230, 150), 4, 2, "#27 post sign close-up", O + "/post_closeup.png")
hud = (0, 196, 150, 240)
sheet([("shots/i27_free/frame00309.png", "Free: before the travel (no selector)"),
       ("shots/i27_free/frame00312.png", "Free: X -> Past, the Past sign flashes"),
       ("shots/i27_free/frame00330.png", "Free: Y -> Present (from the Past = forward)"),
       ("shots/i27_free/frame00345.png", "Free: B -> Good Future"),
       ("shots/i27_free/frame00368.png", "Free: B again -> Bad Future"),
       ("shots/i27_rings/frame00312.png", "Rings: X -> Past for 10 rings"),
       ("shots/i27_rings/frame00330.png", "Rings: B -> Present"),
       ("shots/i27_modern/frame00304.png", "Modern: 1 credit, nothing armed"),
       ("shots/i27_modern/frame00306.png", "Modern: X armed (solid)"),
       ("shots/i27_modern/frame00318.png", "Modern: charging (flicker on)"),
       ("shots/i27_modern/frame00319.png", "Modern: charging (flicker off)")],
      hud, 3, 3, "#27 HUD: Free / Rings flash the way you went after a travel; Modern keeps credits + armed / charging (3x)", O + "/hud.png")
PY
