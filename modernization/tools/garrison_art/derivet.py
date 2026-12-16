"""Takes the rivets out of CA0002's frame: plain square steel bars (owner, 2026-12-16: neither riveted nor tubular).
Each bar is resampled along/across its own axis and bumps are removed with a median along it, so its cross-section stays.
`py derivet.py` reads trial/CA0002_T0_paint (rivets), writes trial/CA0002_T0_steel."""
import os, shutil
import numpy as np
from PIL import Image
from scipy.ndimage import map_coordinates, median_filter, gaussian_filter as gf
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/trial/'
# x0,y0,x1,y1, half width of the strip
BARS = [(246,62,290,62,3),(190,98,242,64,3),(246,109.6,322,109.6,2.2),(246,113.8,322,113.8,2.2),(350,109.6,378,109.6,2.2),(346,113.8,458,113.8,2.4),
        (192,141.5,241,115.5,2.6),(191,146.8,236,152.2,2.4),(236,152.3,251.5,152.3,2.2),(262,152.3,271,152.3,2),(251,103.8,277,103.8,2),(385,117.5,416,117.5,1.5),(306,152.3,313,152.3,2.2),(389,152.3,434,152.3,2.2),(434,152.3,478,147,2.4),
        (460,113,477,142,2.8),(234.5,155,247,182,3),(431,156,421,182,3),(192,152,209,164,2.8),(475,152.5,466,158.5,2.6)]
# single bolt heads on the hull panels beside the frame and on the blue plate: x, y, radius
DOTS = [(x,y,2.1) for x in (384.5,413,423,455.5) for y in (67.5,85.8,89.8)]+[(x,y,2.1) for x in (336,374.8) for y in (67.5,)]+[(374.8,85.8,2.1),(374.8,89.8,2.1),(384.5,107,2),(413,107,2),(423,107,2)]
DOTS += [(252.5,y,1.7) for y in (73.7,79.5,85.6,91.5,97.5)]+[(275.3,y,1.7) for y in (79.5,85.6,91.5,97.5)]+[(x,y,1.5) for x in (260,267.5) for y in (73.9,)]+[(259.2,99.5,1.3)]
DOTS += [(234.2,y,1.5) for y in (130.5,138.3,146)]+[(237.5,145,1.6),(412.8,145,1.8),(422.5,145,1.8),(475,95,1.6),(463.5,140.5,1.6),(434.5,145,1.6),(281,178.5,1.8),(250.3,178.5,1.6),(326.3,67.5,1.8),(432.5,177.6,2.2)]

def main():
    m = np.asarray(Image.open(G+'CA0002_T0_paint/master4x.png').convert('RGBA'), np.float32).copy(); C = m[..., :3]; al = m[..., 3]
    H, W = al.shape; yy, xx = np.mgrid[:H, :W].astype(np.float32)
    for x0, y0, x1, y1, hw in BARS:
        L = float(np.hypot(x1-x0, y1-y0)); ux, uy = (x1-x0)/L, (y1-y0)/L; K = 3
        t = np.arange(0, L+1e-6, 1/K); s = np.arange(-hw-2, hw+2+1e-6, 1/K); X = x0+t[None]*ux-s[:, None]*uy; Y = y0+t[None]*uy+s[:, None]*ux
        tp = (xx-x0)*ux+(yy-y0)*uy; sp = -(xx-x0)*uy+(yy-y0)*ux
        inside = (tp > -.5) & (tp < L+.5) & (np.abs(sp) < hw+1) & (al > 200)
        n = min(int(17*K)|1, len(t)|1); P = [map_coordinates(C[..., c], [Y, X], order=1, mode='nearest') for c in range(3)]; lum = sum(P)/3
        M = median_filter(lum, size=(1, n), mode='nearest')                       # cross-section without the heads
        d = np.abs(lum-M); hit = gf((d > 7).astype(np.float32), 1.6*K/2)
        w = ((hit-.10)/.25).clip(0, 1)
        for c in range(3):
            D = (median_filter(P[c], size=(1, n), mode='nearest')-P[c])*w
            v = map_coordinates(D, [(sp+hw+2)*K, tp*K], order=1, mode='nearest')
            C[..., c] = np.where(inside, C[..., c]+v*((hw+1-np.abs(sp))/.8).clip(0, 1), C[..., c])
    rng = np.random.default_rng(2)
    for x, y, r in DOTS:
        R = np.hypot(xx-x, yy-y); w = ((r+1.1-R)/1.).clip(0, 1); ring = (R > r+1) & (R < r+3)
        # plane through the ring's middle tones, so shading carries across
        A = np.c_[xx[ring]-x, yy[ring]-y, np.ones(ring.sum())]; z = C[ring]; keep = np.abs(z.mean(1)-np.median(z.mean(1))) < 14
        if keep.sum() < 8: keep[:] = True
        q, *_ = np.linalg.lstsq(A[keep], z[keep], rcond=None); b = w > 0
        f = np.c_[xx[b]-x, yy[b]-y, np.ones(b.sum())]@q+rng.normal(0, 1.6, (b.sum(), 1))
        C[b] = C[b]*(1-w[b][:, None])+f*w[b][:, None]
    t = G+'CA0002_T0_steel'; os.makedirs(t, exist_ok=True)
    for f in ('fit.json', 'accent4x.png'): shutil.copy(G+'CA0002_T0_paint/'+f, t)
    Image.fromarray(m.clip(0, 255).round().astype(np.uint8)).save(t+'/master4x.png')
main()
