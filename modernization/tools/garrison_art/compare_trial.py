"""compare_trial.py OUT TAG[,TAG..] KEY...: original | current | trials, house colour gold, with the stair score; plus 3x close-ups."""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, destair as D
F = ImageFont.truetype('arialbd.ttf', 18); BG = np.array([70, 84, 52.])


def load(key, tag):
    d = os.path.join(P.OUT, 'fitted' if not tag else 'trial', key + tag)
    m = np.asarray(Image.open(d + '/master4x.png'), np.float32); a = np.asarray(Image.open(d + '/accent4x.png'), np.float32)[..., None] / 255
    n = m[..., :3]; c = n * (1 - a) + a * n.mean(-1, keepdims=True) / 200 * np.array([228, 172, 44.])
    al = m[..., 3:] / 255
    return np.clip(c * al + BG * (1 - al), 0, 255).astype(np.uint8), D.teeth(m.astype(np.uint8)), json.load(open(d + '/fit.json'))


def lab(a, t):
    im = Image.new('RGB', (a.shape[1] + 6, a.shape[0] + 28), (18, 18, 22)); im.paste(Image.fromarray(a), (0, 28))
    ImageDraw.Draw(im).text((6, 4), t, font=F, fill=(235, 235, 235)); return im


def main(out, tags, keys):
    tags = tags.split(','); rows = []
    for k in keys:
        cur, t0, f = load(k, ''); o, _ = P.body(f['name'], f['th'], f['frame'])
        o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0); n = np.repeat(np.repeat(o, 4, 0), 4, 1)
        org = np.where(n[..., 3:] > 0, n[..., :3], BG).astype(np.uint8)
        ims = [(org, 'original'), (cur, 'now (teeth %.1f)' % t0)] + [(x[0], '%s (teeth %.1f)' % (t, x[1])) for t in tags for x in [load(k, t)]]
        big = n[..., 3] > 0; ys, xs = np.nonzero(big); cx, cy = int(np.median(xs)), int(np.percentile(ys, 38)); w, h = 85, 60
        rows.append([lab(a, k + ' ' + t) for a, t in ims])
        rows.append([lab(np.asarray(Image.fromarray(a[cy - h:cy + h, cx - w:cx + w]).resize((a.shape[1], int(a.shape[1] * h / w)), Image.LANCZOS)), 'close') for a, _ in ims])
    s = Image.new('RGB', (max(sum(i.width for i in r) for r in rows), sum(r[0].height for r in rows))); y = 0
    for r in rows:
        x = 0
        for i in r: s.paste(i, (x, y)); x += i.width
        y += r[0].height
    s.save(out); print(out, s.size)


if __name__ == '__main__': main(sys.argv[1], sys.argv[2], sys.argv[3:])
