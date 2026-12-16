"""source_fix_proof.py: G/proof/source_fix.png: sprite | old input | new input | old drawing | new drawing, and close-ups beside GAPLUG."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, compare_trial as C, json
F = ImageFont.truetype('arialbd.ttf', 20); BG = (70, 84, 52); W = 700
# key: old drawing, close-ups (cx, cy) in 4x texels of the canvas
ROWS = {'ABAN02_A0': ('trial', '_r_ABAN02_A0', [(330, 260), (800, 480)]), 'CITY03_T0': ('fitted', '', [(330, 190), (440, 360)]),
        'CITY22_T0': ('fitted', '', [(340, 190), (430, 330)])}
NEW = dict(a.split('=') for a in sys.argv[1:])


def view(d):
    m = np.asarray(Image.open(d + '/master4x.png'), np.float32); a = np.asarray(Image.open(d + '/accent4x.png'), np.float32)[..., None] / 255
    n = m[..., :3]; c = n * (1 - a) + a * n.mean(-1, keepdims=True) / 200 * np.array([228, 172, 44.]); al = m[..., 3:] / 255
    return Image.fromarray(np.clip(c * al + np.array(BG) * (1 - al), 0, 255).astype(np.uint8))


def cell(im, t, h):
    o = Image.new('RGB', (W, h + 30), (18, 18, 22)); im = im.resize((W, round(im.height * W / im.width)), Image.LANCZOS); o.paste(im, (0, 30)); ImageDraw.Draw(o).text((6, 4), t, font=F, fill=(235, 235, 235)); return o


g = Image.open('F:/SUN-DEV/modernization/graphics/building_upscales/fitted/GAPLUG/GAPLUG_neutral_4x.png').convert('RGBA')
gp = Image.new('RGBA', g.size, BG + (255,)); gp.alpha_composite(g); gp = gp.convert('RGB'); R = []; cw, ch = 140, 112
gx = [(int(g.width * .50), int(g.height * .52)), (int(g.width * .68), int(g.height * .62))]
for k, (w, tag, pts) in ROWS.items():
    od, nd = view(P.OUT + '/%s/%s%s' % (w, k, tag)), view(P.OUT + '/trial/' + k + '_' + NEW[k]); f = json.load(open(P.OUT + '/inputs/s_%s.json' % k))['cells'][0]
    o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0)
    sp = Image.fromarray(np.where(o[..., 3:] > 0, o[..., :3], np.array(BG, np.uint8)).astype(np.uint8)).resize(od.size, 0); x, y, aw, ah = f['at']
    inp = [Image.open(P.OUT + '/inputs/%s' % q).convert('RGB').resize((2336, 1752), Image.LANCZOS).crop((x, y, x + aw, y + ah)).resize(od.size, Image.LANCZOS) for q in ('before_source_fix/r_%s_small.png' % k, 's_%s_small.png' % k)]
    ims = [(sp, k + ' sprite'), (inp[0], 'old input'), (inp[1], 'new input: block plan'), (od, 'old drawing'), (nd, 'new drawing')]
    R.append([cell(i, t, round(od.height * W / od.width)) for i, t in ims])
    for (cx, cy), q in zip(pts, gx):
        cl = lambda i, p: i.crop((p[0] - cw // 2, p[1] - ch // 2, p[0] + cw // 2, p[1] + ch // 2))
        R.append([cell(cl(i, (cx, cy)), t + ' 5x', ch * W // cw) for i, t in (ims[1], ims[2], ims[3], ims[4])] + [cell(cl(gp, q), 'GAPLUG, same size', ch * W // cw)])
s = Image.new('RGB', (W * 5 + 16, sum(r[0].height + 4 for r in R))); y = 0
for r in R:
    for i, c in enumerate(r): s.paste(c, (i * (W + 4), y))
    y += r[0].height + 4
s.save(P.OUT + '/proof/source_fix.png'); print(s.size)
