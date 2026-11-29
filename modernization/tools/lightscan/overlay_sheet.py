# Contact sheets of the survey's overlay loops, drawn with the unit palette (house colour ramp as its red).
# Usage: py -I overlay_sheet.py <game dir> <graphics dir> <survey.json> <out prefix> [rows per sheet]
import os, sys, json
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'graphics'))
import gcommon
from PIL import Image, ImageDraw
game, gfx, sj, prefix = sys.argv[1:5]
per_sheet = int(sys.argv[5]) if len(sys.argv) > 5 else 10
pal = gcommon.pal_from_bytes(open(os.path.join(gfx, 'palettes', 'UNITTEM.PAL'), 'rb').read())
rows = json.load(open(sj))
seen = set(); uniq = []
for r in rows:
    k = (r['building'], r['anim'])
    if k in seen: continue
    seen.add(k); uniq.append(r)
sheets = [uniq[i:i + per_sheet] for i in range(0, len(uniq), per_sheet)]
for si, chunk in enumerate(sheets):
    imgs = []
    for r in chunk:
        W, H, frames = gcommon.read_shp(open(os.path.join(gfx, r['file']), 'rb').read())
        lo, hi = r['frames']
        sel = list(range(lo, min(hi, lo + 24)))
        bx0 = by0 = 10 ** 6; bx1 = by1 = -10 ** 6
        for fi in sel:
            f = frames[fi]
            if f['w'] and f['h']:
                bx0 = min(bx0, f['x']); by0 = min(by0, f['y']); bx1 = max(bx1, f['x'] + f['w']); by1 = max(by1, f['y'] + f['h'])
        if bx1 <= bx0: continue
        cw, ch = bx1 - bx0, by1 - by0
        sc = max(1, min(6, 150 // max(cw, ch, 1)))
        cols = min(len(sel), max(1, 1500 // (cw * sc + 4)))
        nrow = (len(sel) + cols - 1) // cols
        im = Image.new('RGB', (cols * (cw * sc + 4) + 4, 14 + nrow * (ch * sc + 4)), (24, 24, 40))
        d = ImageDraw.Draw(im)
        d.text((2, 1), f"{r['building']} {r['anim']} frames {lo}..{hi-1} {r['theater']} scale {sc}", fill=(255, 255, 255))
        for n, fi in enumerate(sel):
            f = frames[fi]
            ox = 4 + (n % cols) * (cw * sc + 4); oy = 14 + (n // cols) * (ch * sc + 4)
            for yy in range(f['h']):
                for xx in range(f['w']):
                    v = f['pix'][yy * f['w'] + xx]
                    if v:
                        c = pal[v]
                        x0 = ox + (f['x'] + xx - bx0) * sc; y0 = oy + (f['y'] + yy - by0) * sc
                        d.rectangle([x0, y0, x0 + sc - 1, y0 + sc - 1], fill=c)
        imgs.append(im)
    Wd = max(i.width for i in imgs); Ht = sum(i.height + 6 for i in imgs)
    out = Image.new('RGB', (Wd, Ht), (0, 0, 0)); y = 0
    for i in imgs:
        out.paste(i, (0, y)); y += i.height + 6
    out.save(f"{prefix}{si}.png")
    print(prefix, si, out.size)
