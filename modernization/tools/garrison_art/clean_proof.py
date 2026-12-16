"""clean_proof.py OUT KEY ...: sprite | garrisoned | clean, and one close-up of the ground floor (garrisoned | clean) per building."""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
BG = np.array([70, 84, 52.]); W = 760; F = ImageFont.truetype('arialbd.ttf', 24)


def pic(d, house=False):
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA'), np.float32); c = m[..., :3]
    if house:
        a = np.asarray(Image.open(d + '/accent4x.png').convert('L'), np.float32)[..., None] / 255
        c = c * (1 - a) + a * c.mean(-1, keepdims=True) / 200 * np.array([228, 172, 44.])
    al = m[..., 3:] / 255
    return Image.fromarray(np.clip(c * al + BG * (1 - al), 0, 255).astype(np.uint8))


def row(ims, labels, w):
    h = max(i.height * w // i.width for i in ims); s = Image.new('RGB', ((w + 6) * len(ims), h + 34), (18, 18, 22)); d = ImageDraw.Draw(s)
    for n, (i, l) in enumerate(zip(ims, labels)):
        s.paste(i.resize((w, i.height * w // i.width), Image.LANCZOS), (n * (w + 6), 34)); d.text((n * (w + 6) + 8, 3), l, font=F, fill='white')
    return s


rows = []
for k in sys.argv[2:]:
    g, c = os.path.join(P.OUT, 'fitted', k), os.path.join(P.OUT, 'clean', k); f = json.load(open(g + '/fit.json'))
    o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0); q = o.repeat(4, 0).repeat(4, 1)
    ims = [Image.fromarray(np.where(q[..., 3:] > 0, q[..., :3], BG).astype(np.uint8)), pic(g, True), pic(c)]
    rows.append(row(ims, [k + ': 1999 sprite', 'Garrisoned', 'Clean'], W))
    ys, xs = np.nonzero(q[..., 3] > 0); y1 = min(q.shape[0], ys.max() + 14); x0, x1 = xs.min() - 6, xs.max() + 6
    if 'CITY01' in k: x0 = int(x0 + (x1 - x0) * .18)                  # the lamp stands apart
    h = int((x1 - x0) * .5); bx = (int(x0), int(y1 - h), int(x1), int(y1))
    rows.append(row([i.crop(bx) for i in ims[1:]], ['Ground floor, garrisoned', 'Ground floor, clean'], (W * 3 + 6) // 2))
s = Image.new('RGB', (max(r.width for r in rows), sum(r.height for r in rows)), (18, 18, 22)); y = 0
for r in rows: s.paste(r, (0, y)); y += r.height
s.save(sys.argv[1]); print(s.size)
