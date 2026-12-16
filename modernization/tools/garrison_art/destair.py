"""destair.py: take the 1999 pixel grid out of a sprite before it is used as drawing guidance.

The outline alone is not enough: inside the sprite every 2:1 line is a staircase and every tone a dither, and an image
model draws both as real teeth and mottling. Here each point is averaged ALONG the edge that runs through it
(16 directions, the one with the least change wins), never across it, so steps melt into straight lines.

destair(rgb, mask, scale)  -> float RGB at scale x (colour carried past the outline)
teeth(rgba4)               -> how much of the 1x staircase is left in a 4x picture (1 = none)
"""
import numpy as np
from PIL import Image
from scipy import ndimage as ndi


def destair(rgb, mask, scale, reach=2.0, S=6):
    inds = ndi.distance_transform_edt(~mask, return_indices=True)[1]
    full = rgb[inds[0], inds[1]]
    h, w = mask.shape
    up = np.asarray(Image.fromarray(full).resize((w * S, h * S), Image.BICUBIC), np.float32)
    up = ndi.gaussian_filter(up, (S * .30, S * .30, 0))
    ang = [np.arctan2(dy, dx) for dx, dy in ((1, 0), (4, 1), (2, 1), (4, 3), (1, 1), (3, 4), (1, 2), (1, 4), (0, 1),
                                             (-1, 4), (-1, 2), (-3, 4), (-1, 1), (-4, 3), (-2, 1), (-4, 1))]
    iso = {0, 2, 8, 14}                       # level, 2:1 both ways, upright: what these buildings are made of
    n = int(round(reach * S))
    ts = np.linspace(-reach * S, reach * S, 2 * n // 2 + 1)
    wt = np.exp(-.5 * (ts / (reach * S * .55)) ** 2); wt /= wt.sum()
    means, cost = [], []
    for i, a in enumerate(ang):
        m = np.zeros_like(up); q = np.zeros(up.shape[:2], np.float32)
        for t, k in zip(ts, wt):
            s = np.stack([ndi.shift(up[..., c], (-t * np.sin(a), -t * np.cos(a)), order=1, mode='nearest') for c in range(3)], -1)
            m += k * s; q += k * (s ** 2).sum(-1)
        v = np.clip(q - (m ** 2).sum(-1), 0, None)
        means.append(m); cost.append(ndi.gaussian_filter(v, S * .45) * (1. if i in iso else 1.35))
    cost = np.stack(cost); lo = cost.min(0)
    wts = np.exp(-(cost - lo) / (lo * .25 + 12)); wts /= wts.sum(0)
    out = sum(m * k[..., None] for m, k in zip(means, wts))
    # no clear edge: dither goes to one flat tone (or the model paints swirls), small real detail stays as it is
    iso_m = ndi.gaussian_filter(up, (S * 1.1, S * 1.1, 0))
    iso_v = np.clip(ndi.gaussian_filter((up ** 2).sum(-1), S * 1.1) - (iso_m ** 2).sum(-1), 0, None)
    coh = 1 - lo / np.maximum(cost.mean(0), 1)                       # 1 = a line runs here
    coh = np.clip((ndi.gaussian_filter(coh, S * .4) - .35) / .3, 0, 1)
    flat = np.clip((1500 - iso_v) / 900, 0, 1)
    soft = flat[..., None] * iso_m + (1 - flat[..., None]) * (.5 * up + .5 * out)
    keep = np.maximum(coh * np.clip((iso_v - 250) / 400, 0, 1), 0)[..., None]
    out = keep * out + (1 - keep) * soft
    out = out + .6 * (out - ndi.gaussian_filter(out, (S * .6, S * .6, 0)))      # crisp across the edge again
    H, W = round(h * scale), round(w * scale)
    return np.asarray(Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).resize((W, H), Image.LANCZOS), np.float32)


def teeth(rgba):
    """Along both 2:1 directions: strength of the 8-texel beat (one stair of the 1x sprite) over its neighbours."""
    f = rgba.astype(np.float32)
    y = f[..., 0] * .299 + f[..., 1] * .587 + f[..., 2] * .114
    al = f[..., 3] > 200; H, W = y.shape; r = []
    N = 64
    for sg in (.5, -.5):
        P = []
        for x0 in range(0, W - N, 16):
            xs = np.arange(x0, x0 + N)
            for y0 in range(0, H, 2):
                ys = y0 + sg * (xs - x0)
                if ys.min() < 0 or ys.max() > H - 2: continue
                yi = np.floor(ys).astype(int); fr = ys - yi
                if not al[yi, xs].all(): continue
                P.append(y[yi, xs] * (1 - fr) + y[yi + 1, xs] * fr)
        if len(P) < 20: continue
        P = np.array(P); P = P - P.mean(1, keepdims=True)
        F = np.abs(np.fft.rfft(P * np.hanning(N), axis=1)) ** 2
        s = F.mean(0); r.append(s[8] / np.sqrt(np.mean(s[5:7]) * np.mean(s[10:12])))
    return float(max(r)) if r else 0.
