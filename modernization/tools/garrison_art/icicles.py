"""icicles.py KEY DIR OUT: replace the drawn icicles (lilac, opaque, hanging in clumps) by thin single ones of clear grey-white ice.

Owner 2026-12-15 on the farm: "I'd stick to the centre look? Just the icicles don't feel right".
EAVES[KEY] = list of (edge line in master4x pixels, slope of the boards below it, light 0..1). Below each line the old ice is taken out and
filled with the same wall's boards beside it; a new icicle then hangs where the sprite's and the drawing's longest ones were.
The frost left on the roofs keeps its shape; only its lilac tint goes to the icicles' grey-white. Everything else stays to the pixel.
"""
import os, sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
EAVES = {'ABAN02_A0': [
    ([(263,270),(310,291),(350,311),(401,336)], .47, 1.), ([(412,244),(430,252),(450,262),(470,272),(487,281)], .47, 1.),
    ([(350,131),(365,141),(380,147),(395,150),(410,151),(426,150),(440,147)], 0, .95), ([(494,333),(505,342),(520,347),(535,350),(550,351),(565,350),(580,347),(600,340)], 0, 1.),
    ([(620,452),(640,464),(660,474),(680,482),(700,490),(718,500)], .47, .85), ([(719,500),(740,475),(760,451),(774,440)], -.47, .75),
    ([(775,440),(800,436),(838,432)], -.47, .6), ([(640,260),(692,263)], -.47, .5)]}
# wave 3800: other keys (master4x pixels of trial/<KEY>_r_<KEY>); sl 0 = the wall below is filled along the eave line itself
EAVES.update({
 'ABAN01_A0': [([(205,282),(215,281),(232,280)], 'v', 1.), ([(292,308),(310,322),(330,340),(348,348),(370,345),(390,330),(420,314)], 'v', 1.),
    ([(380,114),(400,115),(412,119)], 'v', 1.), ([(485,178),(520,160),(560,142),(600,126),(645,106)], 'v', 1.),
    ([(690,170),(720,157),(745,147),(765,135)], 'v', .9), ([(700,330),(715,300),(735,285)], 'v', .8)],
 'ABAN03_A0': [([(142,198),(155,200),(170,200)], 'v', .9)],
 'ABAN05_A0': [([(100,121),(130,136),(160,152),(190,166),(220,181),(250,196),(280,211),(300,221)], 0, 1.), ([(330,198),(350,190),(375,178),(400,166),(418,157)], 0, .8)],
 'ABAN06_A0': [([(310,207),(330,200),(350,191),(375,179),(400,166),(425,153),(450,141)], 'v', 1.)],
 'ABAN07_A0': [([(165,254),(178,250),(192,246),(206,243)], 'v', .9), ([(403,212),(412,214),(420,216)], 'v', .9), ([(212,212),(222,215),(232,222)], 'v', .9)],
 'ABAN08_A0': [([(410,287),(435,276),(460,266),(483,257)], 0, .7)]})
EAVES.update({'ABAN11_A0': [([(196,97),(215,107),(238,119)], 0, 1.), ([(279,138),(300,150),(327,162)], 0, 1.), ([(329,157),(345,140),(372,114),(382,106)], 'v', .9)]})   # wave 3800 owner-2 (ABAN11)
EAVES.update({'ABAN12_A0': [([(185,115),(205,106),(225,97),(240,90)], 'v', 1.), ([(262,113),(268,124),(276,134)], 'v', .9), ([(302,168),(330,153),(360,144),(380,136),(405,122),(420,113)], 'v', 1.)]})   # wave 3800 owner-2 (ABAN12)
EAVES.update({'ABAN13_A0': [([(150,88),(160,91),(180,100),(200,110),(216,118)], 'v', 1.), ([(220,117),(230,105),(238,93),(248,82),(256,73)], 'v', .9), ([(256,73),(266,75),(274,80)], 0, .9)]})   # wave 3800 owner-2 (ABAN13)
EAVES.update({'ABAN15_A0': [([(154,93),(172,99),(192,108),(210,116),(229,124)], 0, 1.), ([(232,122),(240,113),(251,102),(258,94)], 'v', .9), ([(272,79),(285,85),(298,91)], 0, .8)]})   # wave 3800 owner-2 (ABAN15)
BAND = 26   # keys other than the farm: lilac is taken out of the frost only this far above an eave line
FROST_Y = 500   # roof frost lies above this row (ground snow is left alone)
SS = 6


def main(key, d, out):
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA')).astype(np.float32); acc = np.asarray(Image.open(d + '/accent4x.png').convert('L')) > 20
    h, w = acc.shape; yy, xx = np.mgrid[:h, :w]; src = m.copy(); rng = np.random.default_rng(7)
    band = np.zeros((h, w), bool)
    r, b = m[..., 0], m[..., 2]; L = m[..., :3] @ np.array([.3, .59, .11], np.float32)
    ice = (b - r > 9) & (b > 42) & (m[..., 3] > 60); new = []
    k_ = np.hypot(*np.mgrid[-3:4, -3:4]) <= 3.2; thick = ndi.binary_opening(ice, structure=k_); gone = np.zeros((h, w), bool)
    for line, sl, lit in EAVES[key]:
        px, py = np.array(line, float).T; ey = np.interp(xx[0], px, py); col = (xx[0] >= px[0]) & (xx[0] <= px[-1])
        below = (yy > ey[None] - 1) & (yy < ey[None] + 44) & col[None]; band |= (yy > ey[None] - BAND) & (yy < ey[None] + 44) & col[None]
        lab, _ = ndi.label(ice & below); top = np.unique(lab[(yy < ey[None] + 5) & (lab > 0)]); old = np.isin(lab, top) & (lab > 0) & ~acc
        if key != 'ABAN02_A0': old &= ~ndi.binary_dilation(thick, iterations=1)   # keep the snow itself, only the thin icicles are replaced
        src0 = m.copy(); dep = np.where(old, yy - ey[None], 0).max(0); z = ndi.binary_dilation(old, iterations=3) & below & ~acc
        # fill from the same wall, along the boards; nearest clean pixel first
        todo = z.copy(); bad = ice | ndi.binary_dilation(acc, iterations=3) | (m[..., 3] < 250) | z
        if sl == 'v':   # upright boards: continue them straight down from the first clean wall pixel below
            for dy in range(1, 70):
                sy = np.clip(yy + dy, 0, h - 1); ok = todo & ~bad[sy, xx]; m[ok] = src[sy[ok], xx[ok]]; todo &= ~ok
            sl = 0
        for dx in sorted(range(-46, 47), key=abs):
            if not dx: continue
            sx = np.clip(xx + dx, 0, w - 1); sy = np.clip(np.round(yy + (ey[sx] - ey[xx] if sl == 0 else sl * dx)).astype(int), 0, h - 1)
            ok = todo & ~bad[sy, sx] & (sx >= px[0]) & (sx <= px[-1]) & (sy > ey[sx] + 1); m[ok] = src[sy[ok], sx[ok]]; todo &= ~ok
        for it in range(40):
            if not todo.any(): break
            k = ndi.uniform_filter((~todo).astype(np.float32), 3); q = todo & (k > 0)
            for c in range(3): m[..., c] = np.where(q, ndi.uniform_filter(np.where(todo, 0, m[..., c]), 3) / np.maximum(k, .01), m[..., c])
            todo &= ~q
        # soft seam along the eave
        s_ = ndi.gaussian_filter(z.astype(np.float32), .7)[..., None]; s_ = np.where(yy[..., None] > ey[None, :, None] + 3, np.maximum(s_, z[..., None]), s_); m = src0 * (1 - s_) + m * s_; gone |= z & (yy > ey[None] + 2)
        # hang points: local maxima of the old depth, never two closer than 5 px; a few short ones between
        last = []
        for x in np.argsort(-dep):
            if dep[x] < 5: break
            if all(abs(x - q) >= 5 + 2 * (dep[x] > 14) for q in last): last.append(x); new.append((x + rng.uniform(-.8, .8), ey[x] - 1.5, min(dep[x], 34) * rng.uniform(.82, 1.08), lit))
        for x in last[:]:
            s = x + rng.choice([-1, 1]) * rng.uniform(3.2, 4.6)
            if rng.random() < .45 and px[0] < s < px[-1] and all(abs(s - q) > 2.8 for q in last): last.append(s); new.append((s, np.interp(s, px, py) - 1.5, rng.uniform(4, 9), lit))
    # frost: the same shape and light, without lilac
    fr = ndi.gaussian_filter((ndi.binary_dilation(ice, iterations=2) & (m[..., 2] - m[..., 0] > 3) & ~acc & ((yy < FROST_Y) if key == 'ABAN02_A0' else band)).astype(np.float32), .8)[..., None]
    Lm = (m[..., :3] @ np.array([.3, .59, .11], np.float32))[..., None]; m[..., :3] = m[..., :3] * (1 - .8 * fr) + .8 * fr * Lm * np.array([.95, 1.0, 1.08])
    # draw: a slim cone with slight swellings; clear body, bright left edge, darker core, thin dark right edge
    for x, y, ln, lit in new:
        wd = np.clip(1.7 + ln * .075, 1.9, 4.0); x0, y0 = int(x) - 6, int(y) - 2; H, W = int(ln) + 8, 13
        if x0 < 0 or y0 < 0 or y0 + H >= h or x0 + W >= w: continue
        v, u = np.mgrid[:H * SS, :W * SS] / SS + .5 / SS; t = (v - (y - y0)) / ln; ph = rng.uniform(0, 6.3)
        hw = wd / 2 * (1 - np.clip(t, 0, 1)) ** .72 * (1 + .10 * np.sin(t * ln * .75 + ph)) + .22; hw = np.where(t < .12, hw * (1 + (.12 - t).clip(0, .12) * 5), hw)
        q = (u - (x - x0) - .25 * np.sin(t * 2.2 + ph)) / hw; ins = (np.abs(q) < 1) & (t >= 0) & (t <= 1)
        val = 150 + 90 * np.exp(-((q + .5) / .3) ** 2) - 38 * np.exp(-((q - .15) / .35) ** 2) + 26 * np.exp(-((q - .72) / .2) ** 2) + 30 * (t > .86)
        al = (.50 + .38 * np.abs(q) ** 1.5 + .2 * np.exp(-((q + .5) / .3) ** 2)).clip(0, .95) * ins
        pool = lambda a: a.reshape(H, SS, W, SS).mean((1, 3)); A = pool(al); V = pool(al * val) / np.maximum(A, 1e-4) * lit
        t_ = m[y0:y0 + H, x0:x0 + W]; keep = ~acc[y0:y0 + H, x0:x0 + W] | True
        A = (A * keep)[..., None]; t_[..., :3] = t_[..., :3] * (1 - A) + A * V[..., None] * np.array([.94, 1., 1.06]); t_[..., 3] = np.maximum(t_[..., 3], A[..., 0] * 255)
    os.makedirs(out, exist_ok=True); Image.fromarray(m.clip(0, 255).astype(np.uint8)).save(out + '/master4x.png')
    for f in ('accent4x.png', 'fit.json'): open(out + '/' + f, 'wb').write(open(d + '/' + f, 'rb').read())
    print(key, len(new), 'icicles; pixels changed %.1f %%' % (100 * (np.abs(m - src).sum(-1) > 6).mean()))


if __name__ == '__main__': main(*sys.argv[1:4])
