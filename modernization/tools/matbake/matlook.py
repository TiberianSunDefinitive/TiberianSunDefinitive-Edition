"""The material look values and the sprite lighting maths, mirrored from the engine
(code/gpumaterial.h namespace GpuMaterialLook, code/shaders/fs_worldlight.sc Mat_Factor) so the
offline preview uses the same numbers as the shader. Keep the two in step.

Texel (MATP pack and G-buffer, RGBA8):
  R normal x  (screen right),        byte = 128 + 127 n   (128 = 0)
  G normal y  (screen up),           same
  B AO (high nibble) | spec (low nibble), 0..15 each
  A material id (top 3 bits) | emissive (low 5 bits, 0..31)
Material ids: 0 none, 1 ground, 2 structure, 3 infantry, 4 terrain object / other world sprite,
5 vehicle (voxel vehicles lit per pixel, written by the engine), 6 SHP unit, 7 smudge (a ground decal: the normal
is in ground axes).
"""
import numpy as np

MAT_NONE, MAT_GROUND, MAT_STRUCTURE, MAT_INFANTRY, MAT_OBJECT, MAT_VEHICLE, MAT_UNIT, MAT_SMUDGE = 0, 1, 2, 3, 4, 5, 6, 7

# Per material: normal strength, AO strength, spec strength, emissive strength.
STRENGTH = {
    MAT_STRUCTURE: (0.60, 0.50, 0.35, 0.80),
    MAT_INFANTRY: (0.30, 0.20, 0.20, 0.00),
    MAT_OBJECT: (0.45, 0.40, 0.25, 0.60),
    MAT_UNIT: (0.40, 0.25, 0.00, 0.00),
}
WRAP = 0.5          # Soft wrap of N.L (faces turned away keep some light).
N_GAIN = 1.0        # Gain on the difference from the flat (facing the viewer) response.
N_FLOOR = 0.60      # Least share of a light's added weight a pixel keeps (never black).
N_PEAK = 1.50       # Most.
SPEC_POW = 24.0     # Highlight sharpness.
SPEC_MAX = 0.60     # Most added weight from the highlight.
EM_NIGHT_ON = 0.15  # Night level (0..1) from which emissive starts to hold its art colour ...
EM_NIGHT_FULL = 0.60  # ... and where it holds it fully.
VIEW = np.array([0.0, 0.70710678, 0.70710678], dtype=np.float32)   # Surface to eye, ground axes.
B_RIGHT = np.array([1.0, 0.0, 0.0], dtype=np.float32)
B_UP = np.array([0.0, -0.70710678, 0.70710678], dtype=np.float32)   # Screen up on an upright sprite.


def decode(texel):
    """texel: HxWx4 uint8 -> dict of float planes."""
    t = texel.astype(np.float32)
    nx = (t[..., 0] - 128.0) / 127.0
    ny = (t[..., 1] - 128.0) / 127.0
    nz = np.sqrt(np.clip(1.0 - nx * nx - ny * ny, 0.0, 1.0))
    b = texel[..., 2].astype(np.int32)
    a = texel[..., 3].astype(np.int32)
    return {
        "nx": nx, "ny": ny, "nz": nz,
        "ao": (b >> 4).astype(np.float32) / 15.0,
        "spec": (b & 15).astype(np.float32) / 15.0,
        "mat": a >> 5,
        "em": (a & 31).astype(np.float32) / 31.0,
    }


def wrap(x):
    return np.clip((x + WRAP) / (1.0 + WRAP), 0.0, 1.0)


def mat_factor(d, l):
    """Share of a light's added weight per pixel (1 = unchanged), light direction l (ground axes,
    unit, from the surface to the light). Exactly 1 where there is no material data or the
    normal faces the viewer with AO 15/15 and spec 0."""
    mat = d["mat"]
    out = np.ones(mat.shape, dtype=np.float32)
    for m, (sn, sao, ssp, _) in STRENGTH.items():
        sel = mat == m
        if not np.any(sel):
            continue
        n = (d["nx"][..., None] * B_RIGHT + d["ny"][..., None] * B_UP + d["nz"][..., None] * VIEW)
        ndl = n @ l
        vdl = float(VIEW @ l)
        f = np.clip(1.0 + sn * N_GAIN * (wrap(ndl) - wrap(vdl)), N_FLOOR, N_PEAK)
        f *= 1.0 - sao * (1.0 - d["ao"])
        h = l + VIEW
        h = h / max(np.linalg.norm(h), 1e-6)
        sp = ssp * d["spec"] * np.power(np.clip(n @ h, 0.0, 1.0), SPEC_POW) * (ndl > 0.0)
        f = f + np.minimum(sp, SPEC_MAX)
        out = np.where(sel, f, out)
    return out


def light_pixels(rgb, d, l, colour, weight):
    """The light pass's screen blend of one light: rgb + a (1 - rgb), a = colour x weight x factor."""
    f = mat_factor(d, l)
    a = np.clip(np.asarray(colour, np.float32)[None, None, :] * (weight * f)[..., None], 0.0, 1.0)
    return rgb + a * (1.0 - rgb)


def emissive_hold(rgb_day, rgb_night, d, night):
    """Sprite shader at night: an emissive pixel keeps up to its art's day colour (level scale held
    at least at emissive x strength), from EM_NIGHT_ON to EM_NIGHT_FULL of the night level."""
    g = np.clip((night - EM_NIGHT_ON) / (EM_NIGHT_FULL - EM_NIGHT_ON), 0.0, 1.0)
    g = g * g * (3.0 - 2.0 * g)
    e = np.zeros(d["mat"].shape, dtype=np.float32)
    for m, (_, _, _, sem) in STRENGTH.items():
        e = np.where(d["mat"] == m, d["em"] * sem * g, e)
    return np.maximum(rgb_night, rgb_day * e[..., None])
