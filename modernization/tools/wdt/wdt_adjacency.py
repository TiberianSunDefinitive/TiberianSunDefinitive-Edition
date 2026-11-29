"""Territory adjacency for the World Domination Tour continents, measured from the
original click maps (colour index = territory index, 255 = no territory).

Usage: python wdt_adjacency.py <work_wdt dir> [gap]
Prints, per continent, each territory's neighbours: territories whose shapes come
within <gap> pixels of each other (default 10). Also writes <dir>/adj_<name>.png with
the territory numbers drawn on, for checking by eye.
"""
import sys, os
import numpy as np
from PIL import Image, ImageDraw

def load(path):
    return np.array(Image.open(path))

def neighbours(px, gap):
    pts = {}
    for t in range(30):
        ys, xs = np.nonzero(px == t)
        # Edge pixels only: enough for a minimum distance and far fewer points.
        m = np.zeros(px.shape, bool); m[ys, xs] = True
        inner = m.copy()
        inner[1:-1, 1:-1] = m[1:-1, 1:-1] & m[:-2, 1:-1] & m[2:, 1:-1] & m[1:-1, :-2] & m[1:-1, 2:]
        ey, ex = np.nonzero(m & ~inner)
        pts[t] = np.stack([ex, ey], 1).astype(np.int32)
    dist = np.full((30, 30), 9999.0)
    for a in range(30):
        for b in range(a + 1, 30):
            d = pts[a][:, None, :] - pts[b][None, :, :]
            dist[a, b] = dist[b, a] = np.sqrt((d * d).sum(2).min())
    adj = {t: [u for u in range(30) if u != t and dist[t, u] <= gap] for t in range(30)}
    return adj, dist

def picture(px, out):
    rng = np.random.RandomState(7)
    pal = rng.randint(60, 230, (256, 3)).astype(np.uint8); pal[255] = (16, 16, 24)
    im = Image.fromarray(pal[px]).resize((1280, 800), Image.NEAREST)
    d = ImageDraw.Draw(im)
    for t in range(30):
        ys, xs = np.nonzero(px == t)
        d.text((xs.mean() * 2 - 8, ys.mean() * 2 - 6), str(t), fill=(0, 0, 0))
    im.save(out)

if __name__ == '__main__':
    root = sys.argv[1]
    gap = float(sys.argv[2]) if len(sys.argv) > 2 else 10.0
    for name, f in (('NorthAmerica', 'WDT.MIX__AMERCLICK1.PCX'), ('Europe', 'WDT.MIX__EUROCLICK1.PCX')):
        px = load(os.path.join(root, f))
        adj, dist = neighbours(px, gap)
        picture(px, os.path.join(root, 'adj_%s.png' % name))
        print('[%s] gap=%g' % (name, gap))
        for t in range(30):
            near = sorted((dist[t, u], u) for u in range(30) if u != t)[:6]
            print('  %02d: %-28s nearest %s' % (t, ','.join(map(str, adj[t])), ' '.join('%d@%.0f' % (u, d) for d, u in near)))
