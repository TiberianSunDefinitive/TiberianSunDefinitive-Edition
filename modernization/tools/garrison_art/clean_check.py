"""clean_check.py KEY ...: two checks on clean/<KEY> (wave 3800, method of 2026-12-15 night), both inside the mask only.

CRUMBS: texels the clean picture has outside the sprite's own silhouette (grown by 3 texels at 4x; nothing of a building stands there), and
        texels of the mask that the garrisoned picture did not have and that touch the edge of the sprite from outside. Lists boxes in master4x
        coordinates (x0,y0,x1,y1) with their size. A crumb of a former prop shows here as a few texels of a different tone beside the outline.
SOFT:   high-frequency energy (Laplacian of the grey picture, 3x3 tiles of 16 texels) of the new texels compared with the median of the unchanged
        building around it. Tiles under SOFT_RATIO of that are listed as boxes: clouds in glass, melted rust or stone. Also the same for the
        fitted (garrisoned) picture's own tiles at the same place, so that a window the building has soft in both versions is not blamed on the clean one.
Exit text: OK, or CRUMB / SOFT lines. Look at every box at 3x anyway; the check finds candidates, not wrong drawings.
"""
import json, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
K = 4; SOFT_RATIO = 0.45; T = 16


def grey(m):
    return m[..., :3].astype(np.float32) @ np.array([.299, .587, .114], np.float32)


def hf(g, a):
    """local high-frequency energy: abs Laplacian of a lightly smoothed grey, only where alpha is full"""
    l = np.abs(ndi.laplace(ndi.gaussian_filter(g, .6)))
    return l


def boxes(m, mn):
    l, n = ndi.label(m); out = []
    for i, sl in enumerate(ndi.find_objects(l), 1):
        s = int((l[sl] == i).sum())
        if s >= mn: out.append((sl[1].start, sl[0].start, sl[1].stop, sl[0].stop, s))
    return out


def run(key):
    g = os.path.join(P.OUT, 'fitted', key); c = os.path.join(P.OUT, 'clean', key); f = json.load(open(g + '/fit.json'))
    old = np.asarray(Image.open(g + '/master4x.png').convert('RGBA')); res = np.asarray(Image.open(c + '/master4x.png').convert('RGBA'))
    m = np.asarray(Image.open(c + '/mask.png').convert('L')) > 127
    o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0)
    spr = (o[..., 3] > 0).repeat(K, 0).repeat(K, 1); near = ndi.binary_dilation(spr, iterations=3)
    bad = []
    # crumbs: opaque-ish texels of the result, in or beside the mask, away from the sprite silhouette
    cr = (res[..., 3] > 80) & ~near & ndi.binary_dilation(m, iterations=3)
    for b in boxes(cr, 4): bad.append('CRUMB  %s  %d texels outside the sprite outline' % (b[:4], b[4]))
    # speck: new texels that touch the sprite's rim from outside and were transparent before
    sp = (res[..., 3] > 80) & (old[..., 3] < 20) & ndi.binary_dilation(~spr, iterations=0) & ~spr
    for b in boxes(sp & m, 4): bad.append('CRUMB  %s  %d texels new, outside the sprite, none in the garrisoned picture' % (b[:4], b[4]))
    # holes: sprite body (eroded) that the result left empty or nearly
    hole = ndi.binary_erosion(spr, iterations=4) & (res[..., 3] < 100)
    for b in boxes(hole, 6): bad.append('HOLE   %s  %d texels empty inside the sprite' % (b[:4], b[4]))
    # soft
    full = (res[..., 3] > 250) & (old[..., 3] > 250)
    hr, ho = hf(grey(res), full), hf(grey(old), full)
    ref = np.median(ho[full & ~m & ndi.binary_erosion(spr, iterations=6)]) if (full & ~m).any() else 1
    H, W = m.shape
    for y in range(0, H - T + 1, T):
        for x in range(0, W - T + 1, T):
            t = (slice(y, y + T), slice(x, x + T)); q = m[t] & full[t]
            if q.mean() < .6: continue
            e = hr[t][q].mean(); eo = ho[t][q].mean()
            if e < SOFT_RATIO * ref and e < .7 * eo: bad.append('SOFT   (%d,%d,%d,%d)  energy %.2f, rest of building %.2f, garrisoned there %.2f' % (x, y, x + T, y + T, e, ref, eo))
    # merge soft tiles into one line count
    soft = [b for b in bad if b.startswith('SOFT')]
    other = [b for b in bad if not b.startswith('SOFT')]
    print(key, 'mask %d texels' % m.sum(), '| ref energy %.2f' % ref)
    for b in other: print('  ' + b)
    print('  SOFT tiles: %d (of %d tiles in the mask)' % (len(soft), int(((m.reshape(H // T if H % T == 0 else 1, -1)).size and 1) or 1)) if False else '  SOFT tiles: %d' % len(soft))
    for b in soft[:12]: print('  ' + b)
    if not bad: print('  OK')
    return bad


if __name__ == '__main__':
    for k in sys.argv[1:]: run(k)
