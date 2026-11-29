"""post -- the one finishing pass every cameo goes through (voxel, sprite, original cut-out), so the three methods look like one family.

finish(img, alpha):  img uint8 (H,W,3) already composited on its backdrop, alpha float (H,W) coverage of the subject (0..1).
  1. a 1-px dark outline around the subject at 35 percent (darkens the backdrop just outside the silhouette)
  2. an unsharp mask (radius 1.2, amount 0.6) restricted to the subject and a 3-px halo around it, so the backdrop stays smooth
defringe(rgb, a): replace the colour of semi-transparent edge pixels by the colour of the solid interior (kills the pale / red
  halo that bilinear scaling of sprites leaves when the neighbouring transparent pixels carry another colour).
Also holds the shared GDI / Nod remap ramps used for voxels and sprites alike.
"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vox_render as vr

# one house ramp each, sampled by eye from the original cameos (GDI: hue 40, calmer saturation, darker mid tones; Nod: dark red)
GDI_HSV = (29, 178, 232)       # engine hue units (0-255): about 41 degrees, ochre gold
NOD_HSV = (0, 225, 175)


def apply_house_ramps():
    vr.vc.HOUSES['GDI'] = GDI_HSV
    vr.vc.HOUSES['Nod'] = NOD_HSV


def _min3(a):
    p = np.pad(a, 1, mode='edge')
    return np.min([p[dy:dy + a.shape[0], dx:dx + a.shape[1]] for dy in range(3) for dx in range(3)], axis=0)


def _max3(a):
    p = np.pad(a, 1, mode='edge')
    return np.max([p[dy:dy + a.shape[0], dx:dx + a.shape[1]] for dy in range(3) for dx in range(3)], axis=0)


def defringe(rgb, a, strength=0.75):
    """rgb (H,W,3) un-premultiplied float 0..1, a (H,W). Returns (rgb', a') with edge colours pulled from the interior and alpha eroded half a pixel."""
    solid = (a > 0.92).astype(np.float32)
    num = vr.blur(rgb * solid[..., None], 1.6); den = vr.blur(solid, 1.6)
    inner = num / np.maximum(den[..., None], 1e-4)
    edge = (a < 0.92) & (a > 0.0)
    w = (strength * edge)[..., None]
    ok = (den > 0.02)[..., None]
    rgb2 = np.where(ok, rgb * (1 - w) + inner * w, rgb)
    a2 = 0.5 * a + 0.5 * _min3(a)
    return rgb2, a2


def finish(img, alpha, outline=0.35, amount=0.6, radius=1.2, halo=3):
    f = img.astype(np.float32)
    a = np.clip(alpha, 0, 1).astype(np.float32)
    # outline: the ring one pixel outside the silhouette
    ring = np.clip(_max3(a) - a, 0, 1)
    ring = ring * (a < 0.5)
    f = f * (1 - outline * ring[..., None])
    # unsharp on subject + halo
    zone = a.copy()
    for _ in range(halo):
        zone = _max3(zone)
    zone = vr.blur(zone, 1.0)
    blur = vr.blur(f, radius)
    sharp = f + amount * (f - blur)
    f = f * (1 - zone[..., None]) + sharp * zone[..., None]
    return np.clip(f, 0, 255).astype(np.uint8)
