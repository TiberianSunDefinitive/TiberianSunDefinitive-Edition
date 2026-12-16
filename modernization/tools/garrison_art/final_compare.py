"""final_compare.py OUT KEY:TAG ...: original | first drawing | redraw, whole building (2x) above a close-up, for the owner."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, compare_trial as C
F = ImageFont.truetype('arialbd.ttf', 26)


def main(out, items):
    rows = []
    for it in items:
        k, t = it.split(':'); cur, _, f = C.load(k, ''); new, _, _ = C.load(k, t); o, _ = P.body(f['name'], f['th'], f['frame'])
        o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0); n = np.repeat(np.repeat(o, 4, 0), 4, 1)
        org = np.where(n[..., 3:] > 0, n[..., :3], C.BG).astype(np.uint8)
        ys, xs = np.nonzero(n[..., 3] > 0); cx, cy = int(np.percentile(xs, 62)), int(np.percentile(ys, 45)); w, h = 130, 80
        W = 860; cells = []
        for a, lab in ((org, 'Original'), (cur, 'First drawing'), (new, 'Redrawn')):
            full = Image.fromarray(a).resize((W, a.shape[0] * W // a.shape[1]), Image.LANCZOS)
            cl = Image.fromarray(a[cy - h:cy + h, cx - w:cx + w]).resize((W, W * h // w), Image.NEAREST if a is org else Image.LANCZOS)
            im = Image.new('RGB', (W + 8, full.height + cl.height + 44), (18, 18, 22)); im.paste(full, (0, 36)); im.paste(cl, (0, 44 + full.height))
            ImageDraw.Draw(im).text((8, 3), lab, font=F, fill=(235, 235, 235)); cells.append(im)
        r = Image.new('RGB', (sum(i.width for i in cells), cells[0].height)); x = 0
        for i in cells: r.paste(i, (x, 0)); x += i.width
        rows.append(r); r.save(out.replace('.png', '_%s.png' % k.split('_')[0]))
    s = Image.new('RGB', (rows[0].width, sum(r.height for r in rows))); y = 0
    for r in rows: s.paste(r, (0, y)); y += r.height
    s.save(out); print(out, s.size)


if __name__ == '__main__': main(sys.argv[1], sys.argv[2:])
