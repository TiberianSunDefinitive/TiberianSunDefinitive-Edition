"""lighting -- models B (today, per object), C (per pixel conservative), D (C + AO + restrained specular).
All inputs are the unlit Base picture from scene.py. Light vectors are given as (right, away, up) leptons
relative to the object's sample point (centre + 40 leptons of height), the frame Gpu_Light_Object works in.
Screen frame (gpu_lighting.md 16.3): view = (right, away*0.5 + up*0.866, -away*0.866 + up*0.5)."""
import math
import numpy as np
from voxcore import get_vpl

LEP = 7.54                      # leptons per screen pixel (256 / 33.94)
S3 = 0.8660254
DIR_WRAP, DIR_FLOOR, DIR_PEAK, DIR_STRENGTH, OBJ_GAIN = 0.5, 0.55, 1.75, 1.0, 2.0
SPEC_EXP, SPEC_AMP = 20.0, 0.30
AO_WEIGHT = 1.0                 # AO scales the added light by section_ao (already 1 - 0.45*occlusion)
MASK_HOUSE = 0.45


class Light:
    def __init__(self, rel, color, strength, reach, kz=2.0):
        self.rel = np.array(rel, float)      # (right, away, up) leptons from the sample point
        self.color = np.array(color, float)
        self.strength = strength
        self.R = self.color * strength
        self.reach = reach
        self.kz = kz


def to_view(right, away, up):
    return np.stack([right, away * 0.5 + up * S3, -away * S3 + up * 0.5], -1)


def from_view(v):
    right = v[..., 0]
    up = v[..., 1] * S3 + v[..., 2] * 0.5
    away = v[..., 1] * 0.5 - v[..., 2] * S3
    return right, away, up


def unit(v):
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-9)


def falloff(right, away, up, reach, kz):
    q = (right ** 2 + away ** 2 + (up * kz) ** 2) / (reach * reach)
    return np.where(q < 1.0, (1.0 - np.minimum(q, 1.0)) ** 2, 0.0)


def dir_k(n, L, share=1.0):
    f = np.clip((np.sum(n * L, -1) + DIR_WRAP) / (1.0 + DIR_WRAP), 0.0, 1.0)
    return DIR_FLOOR + (DIR_PEAK - DIR_FLOOR) * f


def sample_point(base):
    """view-space sample point: centre of the drawn pixels' positions."""
    m = base.mask
    return base.pos[m].mean(0)


def ambient_rgb(base, amb):
    return base.rgb * np.array(amb)[None, None, :]


def model_B(base, lights, amb):
    """per-object light, exact formula of Gpu_Light_Object + fs_gpusprite.sc (decoded 225-level normal)."""
    keep = np.ones(3)
    wsum = 0.0
    dvec = np.zeros(3)
    for l in lights:
        w = float(falloff(l.rel[0], l.rel[1], l.rel[2], l.reach, l.kz))
        keep *= 1.0 - np.minimum(1.0, l.R * w)
        wt = max(l.R) * w
        d = to_view(*l.rel)
        d = d / max(np.linalg.norm(d), 1e-9)
        dvec += d * wt
        wsum += wt
    gain = OBJ_GAIN * (1.0 - keep)
    share = np.linalg.norm(dvec) / wsum if wsum > 1e-9 else 0.0
    Ldir = dvec / max(np.linalg.norm(dvec), 1e-9)
    k = dir_k(base.ndec, Ldir)                                  # H x W
    mix = 1.0 + (k - 1.0) * np.clip(share * DIR_STRENGTH, 0, 1)
    g = gain[None, None, :] * mix[..., None]
    lit = np.minimum(ambient_rgb(base, amb) * (1.0 + g), 255.0)
    return np.where(base.mask[..., None], lit, 0.0)


def _pixel_vectors(base, l, sp):
    """vector pixel -> light, in the (right, away, up) frame, leptons."""
    lv = to_view(*l.rel)[None, None, :]
    dpix = (base.pos - sp[None, None, :]) * LEP                 # pixel offset from the sample point, leptons
    v = lv - dpix
    return v


def model_C(base, lights, amb, gC=1.0, normals='exact', D=False):
    n = base.nview if normals == 'exact' else base.ndec
    n = unit(n)
    sp = sample_point(base)
    keep = np.ones(base.rgb.shape)
    spec = np.zeros(base.rgb.shape)
    for l in lights:
        v = _pixel_vectors(base, l, sp)
        r, a, u = from_view(v)
        w = falloff(r, a, u, l.reach, l.kz)
        L = unit(v)
        k = dir_k(n, L)
        keep *= 1.0 - np.minimum(1.0, l.R[None, None, :] * (w * k * gC)[..., None])
        if D:
            ndl = np.sum(n * L, -1)
            H = unit(L + np.array([0.0, 0.0, 1.0]))
            sp_t = np.maximum(np.sum(n * H, -1), 0.0) ** SPEC_EXP
            sp_t = np.where(ndl > 0, sp_t, 0.0)
            spec += (SPEC_AMP * w * sp_t)[..., None] * l.R[None, None, :]
    add = OBJ_GAIN * (1.0 - keep)
    ambc = ambient_rgb(base, amb)
    if D:
        add = add * base_ao(base)[..., None]
        ms = spec_mask(base)[..., None] * base_ao(base)[..., None]
        lit = ambc * (1.0 + add) + 255.0 * spec * ms
    else:
        lit = ambc * (1.0 + add)
    lit = np.minimum(lit, 255.0)
    return np.where(base.mask[..., None], lit, 0.0)


def base_ao(base):
    return base.ao ** AO_WEIGHT


_MASKLUT = None


def spec_mask(base):
    """material mask per palette index: remap ramp 0.45, indices whose shading does not change (emissive) 0, else 1."""
    global _MASKLUT
    if _MASKLUT is None:
        lut = get_vpl().lut
        m = np.ones(256)
        for c in range(256):
            if c == 0 or (lut[0, c] == lut[16, c] == lut[31, c]):
                m[c] = 0.0
        m[16:32] = MASK_HOUSE
        _MASKLUT = m
    return _MASKLUT[base.palidx] * base.mask


def model_D(base, lights, amb, gC=1.0, normals='exact'):
    return model_C(base, lights, amb, gC, normals, D=True)


# ---------------------------------------------------------------- scenes
DAY = (1.0, 1.0, 1.0)
DUSK = (0.55, 0.58, 0.66)
NIGHT = (0.30, 0.34, 0.48)
WHITE = (1.0, 1.0, 1.0)
WARM = (1.0, 0.75, 0.45)
LAMP = (1.0, 0.93, 0.72)


def away_right(world_dx, world_dy):
    return (world_dx - world_dy) * 0.70710678, -(world_dx + world_dy) * 0.70710678


def scenes(body_f):
    """returns ordered list of (key, label, amb, lights or None)."""
    th = 2 * math.pi * body_f
    fx, fy = math.sin(th), -math.cos(th)                     # world direction the hull faces (0 = north)
    S = []
    S.append(('A_day', 'A unlit day', DAY, None))
    S.append(('left', 'light from left', DUSK, [Light((-330, 0, 60), WHITE, 0.5, 620)]))
    S.append(('right', 'light from right', DUSK, [Light((330, 0, 60), WHITE, 0.5, 620)]))
    S.append(('behind', 'light behind/above', DUSK, [Light((0, 230, 230), WHITE, 0.5, 620)]))
    S.append(('flash', 'day flash', DAY, [Light((0, 40, 100), WHITE, 0.70, 302, kz=1.0)]))
    S.append(('A_night', 'A unlit night', NIGHT, None))
    for i, ang in enumerate((-60, 0, 60)):
        a = math.radians(ang)
        wx = fx * math.cos(a) - fy * math.sin(a)
        wy = fx * math.sin(a) + fy * math.cos(a)
        r, aw = away_right(wx * 150, wy * 150)
        S.append(('hl%d' % (i + 1), 'headlight %+d deg' % ang, NIGHT,
                  [Light((r, aw, 20), LAMP, 0.60, 330)]))
    S.append(('night', 'night: warm + 2nd', NIGHT,
              [Light((300, 80, 140), WARM, 0.46, 560), Light((-380, -60, 100), (0.9, 0.5, 0.3), 0.25, 560)]))
    return S
