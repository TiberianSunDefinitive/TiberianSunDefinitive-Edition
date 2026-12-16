"""proof.py: sheets of original | today's overlays | new art, per type, from graphics/garrison_art/fitted.

    py -I proof.py OUT.png COLS KEY...        KEY = a fitted folder name, e.g. CITY02_T0
"""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
AC = P.AC
RED, GOLD, BLUEH = (214, 30, 24), (228, 172, 44), (52, 108, 236)


def paint(key, rgb):
    """The 4x master with the accent in a house colour."""
    d = os.path.join(P.OUT, 'fitted', key)
    m = np.asarray(Image.open(d + '/master4x.png')).astype(np.float32)
    a = np.asarray(Image.open(d + '/accent4x.png')).astype(np.float32)[..., None] / 255
    l = (m[..., :3] @ np.array([.299, .587, .114], np.float32))[..., None] / 190.
    c = np.clip(np.array(rgb, np.float32) * l, 0, 255)
    return np.dstack([m[..., :3] * (1 - a) + c * a, m[..., 3]]).astype(np.uint8), json.load(open(d + '/fit.json'))


def over(rgba, ground, scale=None):
    a = rgba[..., 3:4].astype(np.float32) / 255
    return Image.fromarray((rgba[..., :3] * a + np.array(ground) * (1 - a)).astype(np.uint8))


def row(key):
    img, j = paint(key, RED)
    gold, _ = paint(key, GOLD)
    n, th, fr, box = j['name'], j['th'], j['frame'], j['box']
    g = AC.THEATER[th]['ground']
    W, H = box[2] - box[0], box[3] - box[1]
    a, _ = P.body(n, th, fr)
    orig = over(P.crop(a, (a.shape[1] // 2, a.shape[0] // 2), box, 0), g)
    cv = AC.tile(AC.TYPES[n], th, RED, damaged=bool(fr))
    cur = Image.fromarray(P.crop(np.array(cv.px, np.uint8), cv.P, box, g))
    z = 3
    f = lambda i: i.resize((W * z, H * z), Image.NEAREST)
    h = lambda i: over(i, g).resize((W * z, H * z), Image.LANCZOS)
    pm = Image.fromarray(img).convert('RGBa').resize((W, H), Image.BOX).convert('RGBA')
    nat = over(np.asarray(pm), g)
    cells = [f(orig), f(cur), h(img), h(gold), f(nat)]
    out = Image.new('RGB', (sum(c.width for c in cells) + 4 * 4, H * z + 18), (18, 18, 22))
    x = 0
    for c, t in zip(cells, (n + ' original', 'today', 'new 4x red', 'new 4x gold', 'new at game size')):
        out.paste(c, (x, 18)); ImageDraw.Draw(out).text((x + 3, 3), t, fill=(235, 235, 235)); x += c.width + 4
    return out


if __name__ == '__main__':
    cols = int(sys.argv[2])
    rs = [row(k) for k in sys.argv[3:]]
    rows = [rs[i:i + cols] for i in range(0, len(rs), cols)]
    W = max(sum(r.width + 10 for r in q) for q in rows); H = sum(max(r.height for r in q) + 8 for q in rows)
    out = Image.new('RGB', (W, H), (0, 0, 0)); y = 0
    for q in rows:
        x = 0
        for r in q: out.paste(r, (x, y)); x += r.width + 10
        y += max(r.height for r in q) + 8
    out.save(sys.argv[1]); print(out.size)
