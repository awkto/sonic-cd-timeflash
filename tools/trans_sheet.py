#!/usr/bin/env python3
"""Contact sheet + animated GIF of a screenshot sequence (issue #14 transition checks).
usage: tools/trans_sheet.py <shot-dir> <out-prefix> [title] [cols]
Writes <out-prefix>.png (grid of every frameNNNNN.png, labelled) and <out-prefix>.gif (the frames in order, 2x scale)."""
import sys, glob, os, re
from PIL import Image, ImageDraw

src, out = sys.argv[1], sys.argv[2]
title = sys.argv[3] if len(sys.argv) > 3 else os.path.basename(src)
cols = int(sys.argv[4]) if len(sys.argv) > 4 else 4
files = sorted(glob.glob(os.path.join(src, 'frame*.png')))
if not files:
    sys.exit('no frames in ' + src)
ims = [Image.open(f).convert('RGB') for f in files]
w, h = ims[0].size
rows = (len(ims) + cols - 1) // cols
pad, top = 4, 22
sheet = Image.new('RGB', (cols * (w + pad) + pad, top + rows * (h + pad + 12) + pad), (24, 24, 28))
d = ImageDraw.Draw(sheet)
d.text((pad, 5), title, fill=(255, 255, 255))
for i, (f, im) in enumerate(zip(files, ims)):
    x = pad + (i % cols) * (w + pad)
    y = top + (i // cols) * (h + pad + 12)
    sheet.paste(im, (x, y + 12))
    d.text((x, y), 'frame ' + re.sub(r'\D', '', os.path.basename(f)).lstrip('0'), fill=(200, 200, 200))
sheet.save(out + '.png', optimize=True)
big = [im.resize((w * 2, h * 2), Image.NEAREST) for im in ims]
big[0].save(out + '.gif', save_all=True, append_images=big[1:], duration=1000 // 15, loop=0, optimize=False)
print('wrote', out + '.png', out + '.gif', len(ims), 'frames')
