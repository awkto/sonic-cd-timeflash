#!/usr/bin/env python3
"""Before/after contact sheets and GIFs for issue #37/#38/#40/#41 from tests/issue37_media.sh runs.
usage: tools/issue37_sheet.py <before dir> <after dir> <out dir>"""
import os, sys
from PIL import Image, ImageDraw

before, after, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
W, H = 424, 240

def trace(d):
    t = {}
    with open(os.path.join(d, 'trace.txt')) as f:
        next(f)
        for line in f:
            c = line.split()
            t[int(c[0])] = c
    return t

def shot(d, f):
    p = os.path.join(d, 'frame%05d.png' % f)
    return Image.open(p).convert('RGB') if os.path.exists(p) else Image.new('RGB', (W, H))

def label(im, text, y=0, fill=(255, 255, 0)):
    dr = ImageDraw.Draw(im)
    dr.rectangle([0, y, W, y + 12], fill=(0, 0, 0))
    dr.text((3, y + 1), text, fill=fill)

def sheet(name, frames, title, sc=0.5):
    tb, ta = trace(os.path.join(before, name)), trace(os.path.join(after, name))
    cols = len(frames)
    w, h = int(W * sc), int(H * sc)
    im = Image.new('RGB', (w * cols, (h + 14) * 2 + 16), (20, 20, 20))
    label(im, title, 0, (255, 255, 255))
    for i, f in enumerate(frames):
        for j, (d, t, nm) in enumerate(((before, tb, 'before'), (after, ta, 'after'))):
            s = shot(os.path.join(d, name), f).resize((w, h), Image.NEAREST)
            y = 16 + j * (h + 14)
            im.paste(s, (i * w, y + 14))
            c = t.get(f)
            txt = '%s %s f%d %s,%s v%.1f %s' % (nm, c[3], f, c[6], c[7], int(c[8]) / 65536, c[17].replace('Player_State_', '')) if c else nm
            dr = ImageDraw.Draw(im)
            dr.rectangle([i * w, y, i * w + w - 1, y + 13], fill=(0, 0, 0) if j else (60, 0, 0))
            dr.text((i * w + 2, y + 1), txt, fill=(255, 220, 120) if j == 0 else (140, 255, 140))
    im.save(os.path.join(out, name + '_sheet.png'))

def gif(name, frames, ms=50):
    tb, ta = trace(os.path.join(before, name)), trace(os.path.join(after, name))
    seq = []
    for f in frames:
        im = Image.new('RGB', (W * 2, H + 14), (0, 0, 0))
        for j, (d, t, nm) in enumerate(((before, tb, 'BEFORE (main)'), (after, ta, 'AFTER (fix)'))):
            im.paste(shot(os.path.join(d, name), f), (j * W, 14))
            c = t.get(f)
            txt = '%s  %s f%d  xvel %.2f  %s' % (nm, c[3], f, int(c[8]) / 65536, c[17].replace('Player_State_', '')) if c else nm
            ImageDraw.Draw(im).text((j * W + 3, 1), txt, fill=(255, 220, 120) if j == 0 else (140, 255, 140))
        seq.append(im.quantize(colors=255, method=Image.MEDIANCUT, dither=Image.NONE))
    seq[0].save(os.path.join(out, name + '.gif'), save_all=True, append_images=seq[1:], duration=ms, loop=0)

sheet('loop', [292, 294, 298, 302, 308, 316, 326], '#38 loop: R12A, travel to the Past at frame 294 just after the loop (before: back into the loop)')
gif('loop', range(284, 335))
sheet('swing', [329, 330, 332, 336, 340, 344, 350], '#37 swing platform: ride it, travel to the Past at frame 330 (before: falls off, out of phase)')
gif('swing', range(318, 357))
sheet('glass', [259, 300, 331], '#40 glass bumpers (R32A): broken at 259, Past at 290, back at 320 (before: broken glass drawn again)', 1.0)
gif('glass', [229, 259, 289, 300, 319, 322, 326, 331, 336, 340], ms=600)
sheet('spring', [250, 255, 256, 258, 262, 268, 276], '#41 red spring at 16 px/f, Classic controls, travel at 256 (before: speed cut to 6 px/f)')
gif('spring', range(246, 291))
print('wrote', out)
