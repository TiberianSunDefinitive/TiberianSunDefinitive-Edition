"""Bake the inferred material maps (tools/graphics infer_normals.py, infer_light_maps.py: the maps the
user reviewed) into packs the engine loads: C:\\Westwood\\SUN\\MatMaps\\*.MATP.

Every frame of every building SHP (all theatre variants, damaged and make-up frames, the building
animations named in art.ini), infantry SHP (body frames, not shadows), terrain object (TEM / SNO)
and the world overlays that are structures or props (walls, bridges, crates). Stage 1 of the
light-map work (docs/gpu_material_maps.md section 12) adds three classes, each in a pack of its own so
the earlier packs stay byte for byte as the user approved them: SHP units (UNITS.MATP, material 6),
smudges (SMUDGE.MATP, material 7, normals in ground axes) and Tiberium crystals (TIBERIUM.MATP,
material 4, emissive zero). Veins stay unbaked (the effect shader moves, scales and fades them).
Optionally terrain tiles (--tiles, per tile cell; the engine does not use them, see
docs/gpu_material_maps.md). Voxels: nothing (they have real normals).

The inference functions are imported unchanged, with the exact parameters of the review sheets,
on the same image the sheet used (buildings and terrain objects: the frame cropped to its
opaque box; infantry: the whole canvas), so the values equal what was reviewed. Two filters are
added after it (documented): emissive keeps small hot spots only and never house-colour pixels;
frames that are a single flat colour (shadow frames) carry no data.

usage: python matbake.py [--out DIR] [--only buildings,infantry,objects,overlays,anims,units,smudges,tiberium]
                         [--limit N] [--workers K] [--tiles] [--tile-limit N] [--verify]
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV, GAME as _SUN_GAME
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
    _SUN_GAME = _sun_os.environ.get("SUN_GAME_DIR", "C:/Westwood/SUN")
import argparse
import json
import os
import re
import struct
import sys
import time
from multiprocessing import Pool

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
import ntcompress  # noqa: E402
from matlook import MAT_STRUCTURE, MAT_INFANTRY, MAT_OBJECT, MAT_UNIT, MAT_SMUDGE  # noqa: E402

ROOT = _SUN_GAME.replace("/", "\\")                 # The installed game: the packs' folder.
MOD = os.path.join(_SUN_DEV.replace("/", "\\"), "modernization")
GFX = os.path.join(MOD, "graphics")
OUT_DEFAULT = os.path.join(ROOT, "MatMaps")


def art_ini_paths():
    """The art rules: the project's art.ini (game-src, or loose in the game folder) and the stock files of the MIX export."""
    paths = [os.path.join(_SUN_DEV.replace("/", "\\"), "game-src", "SUNFIRST", "art.ini"), os.path.join(ROOT, "art.ini")]
    inidir = os.path.join(MOD, "tools", "mix", "ini")
    if os.path.isdir(inidir):
        paths += [os.path.join(inidir, f) for f in os.listdir(inidir) if "ART" in f.upper()]
    return paths
MAGIC = b"MATP"
VERSION = 1
NAME_LEN = 32
ENTRY_FMT = "<32sIIIHHHBBI"     # name, offset, comp size, raw size, canvas w, h, frames, category, codec, flags
ENTRY_SIZE = struct.calcsize(ENTRY_FMT)
HEADER_FMT = "<4sIII"           # magic, version, count, index offset
CAT_TILE = 7                    # Terrain tile pack entries (frame = tile cell); not used by the engine.

# Review parameters (infer_normals.py / infer_light_maps.py process_* functions).
PARAMS = {
    "buildings": dict(mat=MAT_STRUCTURE, crop=True, n=dict(strength=3.0, dome_weight=0.40, lum_weight=0.60), up=0.25),
    "anims": dict(mat=MAT_STRUCTURE, crop=True, n=dict(strength=3.0, dome_weight=0.40, lum_weight=0.60), up=0.25),
    "overlays": dict(mat=MAT_OBJECT, crop=True, n=dict(strength=3.0, dome_weight=0.40, lum_weight=0.60), up=0.25),
    "infantry": dict(mat=MAT_INFANTRY, crop=False, n=dict(strength=3.5), up=0.25),
    "objects": dict(mat=MAT_OBJECT, crop=True, n=dict(strength=3.0), up=0.20),
    # Stage 1 classes. Units: like buildings, no emissive (the per-object light never reads it), house
    # colour excluded. Smudges: luminance relief only (a crater is a dent, not a dome), converted to
    # ground axes, no spec. Tiberium: as overlays, emissive zero (it glows on its own).
    "units": dict(mat=MAT_UNIT, crop=True, n=dict(strength=3.0, dome_weight=0.40, lum_weight=0.60), up=0.25, no_emissive=True, house=True),
    "smudges": dict(mat=MAT_SMUDGE, crop=True, n=dict(strength=3.0, dome_weight=0.0, lum_weight=1.0), up=0.0, no_emissive=True, ground=True),
    "tiberium": dict(mat=MAT_OBJECT, crop=True, n=dict(strength=3.0, dome_weight=0.40, lum_weight=0.60), up=0.25, no_emissive=True),
}
FLORA_OFF = os.environ.get("MATBAKE_NO_FLORA") == "1"   # Bake the objects as before the flora pass.
EM_SPOT_LO, EM_SPOT_HI = 0.35, 0.70   # Emissive kept where its 7 x 7 mean is below LO, none above HI.
# Stage 2 (b26-matmaps-glow) emissive rule, structures and building animations only. Windows and lamps are
# bright against their surroundings, saturated paint is not: on a frame of more than EM_SMALL_PX opaque
# pixels the emissive value is scaled by how far the pixel's luminance stands above its neighbourhood
# (EM_CONTRAST_LO .. HI) and at most EM_FRAME_CAP of the frame's opaque pixels keep any (the strongest).
# A frame of EM_SMALL_PX pixels or fewer is a lamp sprite itself (blinking lights) and is left alone.
# Ruins, wrecks, make-up (construction) frames and fences never glow.
EM_SMALL_PX = 400
EM_CONTRAST_LO, EM_CONTRAST_HI = 0.06, 0.20
EM_FRAME_CAP = 0.05
EM_NEVER = re.compile(r"^(ABAN|CACRSH|CTCRSH)|MK$|FNCE|WALL", re.I)
# Building animations were extracted in ANIM.PAL, but the game draws them with the building's house drawer
# (the unit palette, house colour at indices 16-31; building.cpp sets AlternativeDrawer for every anim with
# ShouldUseCellDrawer, the default). Their emissive is inferred from the frame recoloured to UNIT_PAL and is
# never kept on house colour. Normal, AO and spec keep the values baked from the extracted colours.
ANIM_PAL, UNIT_PAL = "ANIM.PAL", "UNITTEM.PAL"
_PAL_CACHE = {}


def _palette(name):
    if name not in _PAL_CACHE:
        raw = open(os.path.join(GFX, "palettes", name), "rb").read()[:768]
        _PAL_CACHE[name] = np.frombuffer(raw, np.uint8).reshape(256, 3).astype(np.int32) * 255 // 63
    return _PAL_CACHE[name]


def own_palette_anims():
    """Animations that keep their own palette (art.ini ShouldUseCellDrawer=no), cached."""
    if "own" not in _PAL_CACHE:
        names, sec = set(), None
        for p in art_ini_paths():
            try:
                for line in open(p, encoding="latin-1"):
                    s = line.split(";")[0].strip()
                    m = re.match(r"\[(.+)\]", s)
                    if m:
                        sec = m.group(1).strip().upper()
                    elif sec and re.match(r"ShouldUseCellDrawer\s*=\s*(no|false|0)", s, re.I):
                        names.add(sec)
            except OSError:
                pass
        _PAL_CACHE["own"] = names
    return _PAL_CACHE["own"]


def anim_as_unit_palette(src):
    """src (RGBA, ANIM.PAL colours) -> (the same frame in UNIT_PAL colours, palette index per pixel; -1 unknown)."""
    a = np.asarray(src).copy()
    key = (a[..., 0].astype(np.int32) << 16) | (a[..., 1].astype(np.int32) << 8) | a[..., 2].astype(np.int32)
    pal = _palette(ANIM_PAL)
    pkey = (pal[:, 0] << 16) | (pal[:, 1] << 8) | pal[:, 2]
    lut = {}
    for i in range(255, -1, -1):
        lut[int(pkey[i])] = i                 # Duplicate colours resolve to the lowest index.
    idx = np.vectorize(lambda k: lut.get(int(k), -1), otypes=[np.int32])(key)
    unit = _palette(UNIT_PAL)
    idx = np.where(a[..., 3] > 0, idx, -1)
    ok = idx >= 0
    a[..., :3][ok] = unit[idx[ok]].astype(np.uint8)
    return Image.fromarray(a, "RGBA"), idx


def _infer():
    from infer_normals import infer_normal_rgba, box_blur_2d
    from infer_light_maps import infer_all_maps
    return infer_normal_rgba, infer_all_maps, box_blur_2d


def art_anims():
    """Animation images that belong to buildings (art.ini *Anim* keys of building sections)."""
    names = set()
    paths = art_ini_paths()
    key = re.compile(r"^(Active|Production|PreProduction|Special|Deploying|Door|UnderDoor|Idle)Anim\w*\s*=\s*([A-Za-z0-9_\-]+)", re.I)
    for p in paths:
        try:
            for line in open(p, encoding="latin-1"):
                m = key.match(line.strip())
                if m and not m.group(0).split("=")[0].strip().upper().endswith("ZADJUST"):
                    names.add(m.group(2).upper())
        except OSError:
            pass
    return names


def collect(only):
    """(category, sdir, meta) for every SHP folder to bake."""
    jobs = []
    def walk(cat_dir, cat, keep=None, ext_ok=None):
        base = os.path.join(GFX, cat_dir)
        if not os.path.isdir(base):
            return
        for group in sorted(os.listdir(base)):
            if keep is not None and not keep(group):
                continue
            gdir = os.path.join(base, group)
            if not os.path.isdir(gdir):
                continue
            for sub in sorted(os.listdir(gdir)):
                sdir = os.path.join(gdir, sub)
                mp = os.path.join(sdir, "meta.json")
                if not os.path.exists(mp):
                    continue
                meta = json.load(open(mp))
                name = meta.get("name") or sub
                if ext_ok is not None and not ext_ok(name):
                    continue
                if meta.get("kind", "SHP") != "SHP":
                    continue
                jobs.append((cat, sdir, meta))
    if "buildings" in only:
        walk("buildings", "buildings")
    if "infantry" in only:
        walk("infantry", "infantry")
    if "objects" in only:
        walk("terrain_objects", "objects")
    if "overlays" in only:
        walk("overlays", "overlays", keep=lambda g: "TIB" not in g.upper() and "VEIN" not in g.upper())
    if "anims" in only:
        owned = art_anims()
        walk("anims", "anims", keep=lambda g: g.upper() in owned)
    if "units" in only:
        walk("units", "units")
    if "smudges" in only:
        walk("smudges", "smudges")
    if "tiberium" in only:
        walk("overlays", "tiberium", keep=lambda g: "TIB" in g.upper())
    return jobs


def frame_rgba(sdir, fr, W, H):
    p = os.path.join(sdir, "frame_%04d.png" % fr["i"])
    if fr.get("empty") or not os.path.exists(p) or fr.get("w", 0) <= 0 or fr.get("h", 0) <= 0:
        return None, None
    im = Image.open(p).convert("RGBA")
    mp = p[:-4] + "_mask.png"
    mask = np.asarray(Image.open(mp).convert("L")) if os.path.exists(mp) else None
    return im, mask


def emissive_stage2(ems, art, m, name, box_blur_2d):
    """Hot spots only: see EM_* above. ems is 0..1 per pixel, art the frame's RGB (0..255), m its opaque mask."""
    if EM_NEVER.search(os.path.splitext(name)[0]):
        return np.zeros_like(ems)
    n_opaque = int(m.sum())
    if n_opaque <= EM_SMALL_PX:
        return ems
    lum = (0.299 * art[..., 0] + 0.587 * art[..., 1] + 0.114 * art[..., 2]) / 255.0
    w = m.astype(np.float32)
    num, den = lum * w, w
    for _ in range(3):
        num, den = box_blur_2d(num, 2), box_blur_2d(den, 2)
    ctx = np.where(den > 1.0e-3, num / np.maximum(den, 1.0e-3), lum)
    contrast = np.clip((lum - ctx - EM_CONTRAST_LO) / (EM_CONTRAST_HI - EM_CONTRAST_LO), 0.0, 1.0)
    ems = ems * contrast
    cap = int(EM_FRAME_CAP * n_opaque)
    live = np.flatnonzero(ems > 0.0)
    if live.size > cap:
        keep = np.argpartition(ems.ravel()[live], live.size - cap)[live.size - cap:] if cap > 0 else np.array([], dtype=np.int64)
        flat = np.zeros(ems.size, dtype=ems.dtype)
        flat[live[keep]] = ems.ravel()[live[keep]]
        ems = flat.reshape(ems.shape)
    return ems


FLORA_NAME = re.compile(r"^(TREE|TIBTRE|FONA|BIGBLUE)", re.I)
FLORA_CROWN_BLEND = 0.60     # Share of the crown's ellipsoid normal mixed over the art-derived normal.
FLORA_TRUNK_BEND = 0.85      # Sideways tilt of a trunk's cylinder normal at its edge.
FLORA_SPARSE_FLAT = 0.70     # How far a sparse pixel (a twig, the rim of a gap) is flattened toward facing the viewer.
FLORA_CROWN_AO = 0.30        # Darkening of the lower crown interior.
FLORA_TRUNK_AO = 0.25        # Darkening at the trunk's foot.


def flora_adjust(nx, ny, ao, m, box_blur_2d):
    """Trees and other plants (docs/gpu_flora_structure.md): the dome from the blurred silhouette made every plant one
    pillow. The trunk gets a cylinder normal, the crown an ellipsoid over its own spread, and sparse pixels (branches,
    the rim of a gap) lose the rim tilt. Structure from florastruct.analyse, the engine's own rule."""
    import florastruct
    st = florastruct.analyse(m)
    if not st["valid"]:
        return nx, ny, ao
    h, w = m.shape
    highest, lowest = st["rows"]
    crown_row = h - 1 - st["crown"]
    axis, th, ch = st["axis"], st["trunk_half"], st["crown_half"]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dens = box_blur_2d(m.astype(np.float32), 3)
    sparse = np.clip((0.55 - dens) / 0.35, 0.0, 1.0)
    cy = 0.5 * (highest + crown_row)
    rx, ry = max(ch, 2) + 1.5, max(0.5 * (crown_row - highest), 2.0) + 1.5
    ex = np.clip((xx - axis) / rx, -1.0, 1.0)
    ey = np.clip(-(yy - cy) / ry, -0.6, 1.0)
    cnx, cny = 0.8 * ex, 0.8 * ey
    in_crown = yy <= crown_row
    in_trunk = (yy > crown_row) & (np.abs(xx - axis) <= th + 2)
    wt = np.where(in_trunk, np.clip((yy - crown_row) / 5.0, 0.0, 1.0), 0.0)     # Eased in over five rows: no seam at the crown's foot.
    tnx = np.clip((xx - axis) / (th + 0.5), -1.0, 1.0) * FLORA_TRUNK_BEND
    wc = FLORA_CROWN_BLEND * np.clip(1.0 - (yy - crown_row) / 6.0, 0.0, 1.0)     # Fades out below the crown's foot: no seam.
    nx2 = nx + (cnx - nx) * wc
    ny2 = ny + (cny - ny) * wc
    nx2 = nx2 + (tnx - nx2) * wt
    ny2 = ny2 * (1.0 - wt)
    keep = 1.0 - FLORA_SPARSE_FLAT * sparse
    nx2, ny2 = nx2 * keep, ny2 * keep
    ao2 = ao * (1.0 - FLORA_CROWN_AO * np.clip(-ey, 0.0, 1.0) * dens * np.clip(1.0 - (yy - crown_row) / 6.0, 0.0, 1.0))
    trunk_len = max(float(crown_row - highest), 1.0)
    foot = np.clip((yy - crown_row) / max(lowest - crown_row, 1.0), 0.0, 1.0)
    ao2 = ao2 * (1.0 - FLORA_TRUNK_AO * foot * wt)
    ao2 = ao2 + (1.0 - ao2) * sparse
    return nx2.astype(np.float32), ny2.astype(np.float32), np.clip(ao2, 0.0, 1.0).astype(np.float32)


def bake_frame(cat, im, mask, fr, W, H, fns, name="", pal_name="", flora=False):
    """One frame -> (w, h, texels uint8 h x w x 4) in the frame's own rectangle, or None."""
    infer_normal_rgba, infer_all_maps, box_blur_2d = fns
    P = PARAMS[cat]
    x, y, w, h = fr["x"], fr["y"], fr["w"], fr["h"]
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    canvas.alpha_composite(im, (x, y))
    house = np.zeros((H, W), dtype=bool)
    if mask is not None and mask.shape == (h, w):
        house[y:y + h, x:x + w] = mask > 0
    a = np.asarray(canvas)[..., 3]
    opaque = a > 16
    if not np.any(opaque):
        return None
    rgb = np.asarray(canvas)[..., :3][opaque]
    ucols = np.unique(rgb.view([("", rgb.dtype)] * 3))
    # Skip flat shadow silhouettes ([170,0,170] / [255,255,255]) or larger <=2-colour flat silhouettes,
    # while keeping tiny sprites (e.g. GTAIRS_B runway lights, CRYSTAL1..4 shards, <= 24 opaque px).
    is_shadow = len(ucols) == 1 and tuple(int(c) for c in rgb[0]) in ((170, 0, 170), (255, 255, 255))
    if len(ucols) <= 2 and (is_shadow or int(opaque.sum()) > 24):
        return None                         # A shadow or flat silhouette frame: nothing to infer.
    if P["crop"]:
        bx0, by0, bx1, by1 = canvas.getbbox()
        src = canvas.crop((bx0, by0, bx1, by1))
    else:
        bx0, by0, bx1, by1 = 0, 0, W, H
        src = canvas
    nrm = np.asarray(infer_normal_rgba(src, **P["n"]))
    hm = Image.fromarray((house[by0:by1, bx0:bx1] * 255).astype(np.uint8), "L") if (cat == "infantry" or P.get("house")) else None
    # lanczos_factor=1: the maps as at the first bake (infer_light_maps.py gained a 2x prepass later, which would change every value).
    ao, sp, _ht, em = infer_all_maps(src, upright_bias=P["up"], house_mask=hm, lanczos_factor=1)
    ao = np.asarray(ao)[..., 0].astype(np.float32) / 255.0
    sp = np.asarray(sp)[..., 0].astype(np.float32) / 255.0
    em = np.asarray(em)[..., :3].astype(np.float32)
    art = np.asarray(src)[..., :3].astype(np.float32)
    house_crop = house[by0:by1, bx0:bx1]
    if cat == "anims" and (pal_name or "").upper() == ANIM_PAL and os.path.splitext(name)[0].upper() not in own_palette_anims():
        em_src, idx = anim_as_unit_palette(src)
        _ao, _sp, _ht, em = infer_all_maps(em_src, upright_bias=P["up"], house_mask=None, lanczos_factor=1)
        em = np.asarray(em)[..., :3].astype(np.float32)
        art = np.asarray(em_src)[..., :3].astype(np.float32)
        house_crop = house_crop | ((idx >= 16) & (idx <= 31))
    ems = np.where(art.max(axis=2) > 0.5, em.max(axis=2) / np.maximum(art.max(axis=2), 1.0), 0.0)
    m = np.asarray(src)[..., 3] > 16
    # Added filters: small hot spots only, never house colour, never on infantry (red clothing).
    spot = box_blur_2d(np.where(m, ems, 0.0).astype(np.float32), 3)
    ems = ems * (1.0 - np.clip((spot - EM_SPOT_LO) / (EM_SPOT_HI - EM_SPOT_LO), 0.0, 1.0))
    ems = np.where(house_crop, 0.0, ems)
    if cat in ("buildings", "anims"):
        ems = emissive_stage2(ems, art, m, name, box_blur_2d)
    if P["mat"] == MAT_INFANTRY or P.get("no_emissive"):
        ems[:] = 0.0
    nx = nrm[..., 0].astype(np.float32) / 255.0 * 2.0 - 1.0
    ny = nrm[..., 1].astype(np.float32) / 255.0 * 2.0 - 1.0
    if flora:
        nx, ny, ao = flora_adjust(nx, ny, ao, m, box_blur_2d)
    if P.get("ground"):
        # A decal lies on the ground: the sprite-space tilt (x right, y up) as ground axes (x right, y toward the
        # viewer; a screen row is half a ground unit), so the light pass reads it as a ground normal.
        nz = np.sqrt(np.clip(1.0 - nx * nx - ny * ny, 1.0e-4, 1.0))
        gx, gy = nx, -0.5 * ny
        inv = 1.0 / np.sqrt(gx * gx + gy * gy + nz * nz)
        nx, ny = gx * inv, gy * inv
        sp = np.zeros_like(sp)
    tex = np.zeros(m.shape + (4,), dtype=np.uint8)
    tex[..., 0] = np.clip(np.rint(128.0 + 127.0 * nx), 1, 255).astype(np.uint8)
    tex[..., 1] = np.clip(np.rint(128.0 + 127.0 * ny), 1, 255).astype(np.uint8)
    tex[..., 2] = ((np.rint(np.clip(ao, 0, 1) * 15.0).astype(np.uint8) << 4) | np.rint(np.clip(sp, 0, 1) * 15.0).astype(np.uint8))
    tex[..., 3] = (P["mat"] << 5) | np.rint(np.clip(ems, 0, 1) * 31.0).astype(np.uint8)
    tex[~m] = 0
    out = np.zeros((h, w, 4), dtype=np.uint8)
    # Paste the crop back into the frame rectangle (canvas coordinates bx0.., frame at x, y).
    cx0, cy0 = max(bx0, x), max(by0, y)
    cx1, cy1 = min(bx1, x + w), min(by1, y + h)
    if cx1 > cx0 and cy1 > cy0:
        out[cy0 - y:cy1 - y, cx0 - x:cx1 - x] = tex[cy0 - by0:cy1 - by0, cx0 - bx0:cx1 - bx0]
    out[np.asarray(im)[..., 3] <= 16] = 0
    return out


def bake_shp(job):
    cat, sdir, meta = job
    fns = _infer()
    W, H = meta["canvas"]
    frames = meta.get("frames", [])
    count = meta.get("frame_count", len(frames))
    half = count // 2 if meta.get("shadow_second_half") else count
    blob = bytearray()
    have = 0
    for i in range(count):
        fr = next((f for f in frames if f.get("i") == i), None)
        tex = None
        if fr is not None and i < half and not fr.get("shadow"):
            im, mask = frame_rgba(sdir, fr, W, H)
            if im is not None:
                nm = meta.get("name") or os.path.basename(sdir)
                tex = bake_frame(cat, im, mask, fr, W, H, fns, nm, meta.get("palette") or "",
                                 flora=(cat == "objects" and not FLORA_OFF and bool(FLORA_NAME.match(nm)) and i < count // 2))
        if tex is None:
            blob += struct.pack("<hhHH", 0, 0, 0, 0)
            continue
        h, w = tex.shape[:2]
        blob += struct.pack("<hhHH", fr["x"], fr["y"], w, h)
        blob += tex.tobytes()
        have += 1
    name = (meta.get("name") or os.path.basename(sdir)).upper()
    codec, comp = ntcompress.compress(bytes(blob))
    return dict(name=name, cat=PARAMS[cat]["mat"], W=W, H=H, frames=count, raw=len(blob), codec=codec, comp=comp, have=have, group=cat)


def write_pack(path, entries):
    entries = sorted(entries, key=lambda e: e["name"])
    with open(path, "wb") as f:
        f.write(struct.pack(HEADER_FMT, MAGIC, VERSION, len(entries), 0))
        offs = []
        for e in entries:
            offs.append(f.tell())
            f.write(e["comp"])
        index_at = f.tell()
        for e, o in zip(entries, offs):
            nm = e["name"].encode("ascii", "replace")[: NAME_LEN - 1]
            f.write(struct.pack(ENTRY_FMT, nm.ljust(NAME_LEN, b"\0"), o, len(e["comp"]), e["raw"], e["W"], e["H"],
                                e["frames"], e["cat"], e["codec"], 0))
        f.seek(0)
        f.write(struct.pack(HEADER_FMT, MAGIC, VERSION, len(entries), index_at))


def read_pack(path):
    """Reader used by --verify and the preview (same layout as gpumaterial.cpp)."""
    data = open(path, "rb").read()
    magic, ver, count, index_at = struct.unpack_from(HEADER_FMT, data, 0)
    assert magic == MAGIC and ver == VERSION
    out = {}
    for k in range(count):
        nm, off, csz, rsz, W, H, nf, cat, codec, _fl = struct.unpack_from(ENTRY_FMT, data, index_at + k * ENTRY_SIZE)
        raw = ntcompress.decompress(codec, data[off:off + csz], rsz)
        frames, p = [], 0
        for _ in range(nf):
            x, y, w, h = struct.unpack_from("<hhHH", raw, p)
            p += 8
            if w and h:
                frames.append((x, y, np.frombuffer(raw, np.uint8, w * h * 4, p).reshape(h, w, 4)))
                p += w * h * 4
            else:
                frames.append(None)
        out[nm.rstrip(b"\0").decode()] = dict(W=W, H=H, cat=cat, frames=frames)
    return out


def bake_tiles(out_dir, limit):
    """Terrain tiles, per tile cell (review parameters: dome 0.25 / lum 0.75, strength 2.6)."""
    from infer_normals import infer_normal_rgba
    from infer_light_maps import infer_all_maps
    tt = os.path.join(GFX, "terrain_tiles")
    entries = []
    for entry in sorted(os.listdir(tt)):
        for sub in sorted(os.listdir(os.path.join(tt, entry))):
            sdir = os.path.join(tt, entry, sub)
            mp = os.path.join(sdir, "meta.json")
            if not os.path.exists(mp):
                continue
            meta = json.load(open(mp))
            if meta.get("kind") != "TMP" or not meta.get("name"):
                continue
            blob = bytearray()
            for t in meta.get("tiles", []):
                p = os.path.join(sdir, "tile_%03d.png" % t["i"])
                if not os.path.exists(p):
                    blob += struct.pack("<hhHH", 0, 0, 0, 0)
                    continue
                im = Image.open(p).convert("RGBA")
                n = np.asarray(infer_normal_rgba(im, strength=2.6, dome_weight=0.25, lum_weight=0.75))
                ao, sp, _h, _e = infer_all_maps(im, upright_bias=0.0)
                tex = np.zeros(n.shape[:2] + (4,), np.uint8)
                tex[..., 0] = np.clip(np.rint(128 + 127 * (n[..., 0] / 255.0 * 2 - 1)), 1, 255)
                tex[..., 1] = np.clip(np.rint(128 + 127 * (n[..., 1] / 255.0 * 2 - 1)), 1, 255)
                tex[..., 2] = (np.rint(np.asarray(ao)[..., 0] / 255.0 * 15).astype(np.uint8) << 4) | np.rint(np.asarray(sp)[..., 0] / 255.0 * 15).astype(np.uint8)
                tex[..., 3] = 1 << 5
                tex[np.asarray(im)[..., 3] <= 16] = 0
                blob += struct.pack("<hhHH", 0, 0, tex.shape[1], tex.shape[0]) + tex.tobytes()
            codec, comp = ntcompress.compress(bytes(blob))
            entries.append(dict(name=meta["name"].upper(), cat=CAT_TILE, W=48, H=24, frames=len(meta.get("tiles", [])),
                                raw=len(blob), codec=codec, comp=comp))
            if limit and len(entries) >= limit:
                break
        if limit and len(entries) >= limit:
            break
    path = os.path.join(out_dir, "TILES.MATT")     # Not *.MATP: the engine does not load tiles.
    write_pack(path, entries)
    return path, entries


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=OUT_DEFAULT)
    ap.add_argument("--only", default="buildings,infantry,objects,overlays,anims,units,smudges,tiberium")
    ap.add_argument("--limit", type=int, default=0, help="at most this many SHPs per category (subset run)")
    ap.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    ap.add_argument("--tiles", action="store_true")
    ap.add_argument("--tile-limit", type=int, default=0)
    ap.add_argument("--verify", action="store_true")
    args = ap.parse_args()
    only = set(args.only.split(","))
    os.makedirs(args.out, exist_ok=True)
    t0 = time.time()
    jobs = collect(only)
    if args.limit:
        per, kept = {}, []
        for j in jobs:
            per[j[0]] = per.get(j[0], 0) + 1
            if per[j[0]] <= args.limit:
                kept.append(j)
        jobs = kept
    nframes = sum(j[2].get("frame_count", 0) for j in jobs)
    print("baking %d SHPs (%d frames) with %d workers" % (len(jobs), nframes, args.workers), flush=True)
    with Pool(args.workers) as pool:
        results = [r for r in pool.imap_unordered(bake_shp, jobs, chunksize=2)]
    groups = {"buildings": "STRUCT", "anims": "STRUCT", "infantry": "INFANTRY", "objects": "OBJECTS", "overlays": "OBJECTS",
              "units": "UNITS", "smudges": "SMUDGE", "tiberium": "TIBERIUM"}
    report = {}
    for pack in sorted(set(groups[r["group"]] for r in results)):
        ents = [r for r in results if groups[r["group"]] == pack]
        seen = {}
        for e in ents:
            seen.setdefault(e["name"], e)     # One entry per SHP name (first copy wins, as the MIX order did).
        ents = list(seen.values())
        path = os.path.join(args.out, pack + ".MATP")
        write_pack(path, ents)
        report[pack] = dict(entries=len(ents), frames_with_data=sum(e["have"] for e in ents),
                            raw=sum(e["raw"] for e in ents), packed=os.path.getsize(path))
        print("%s: %d SHPs, %d frames with data, raw %.1f MB, file %.1f MB" % (
            path, report[pack]["entries"], report[pack]["frames_with_data"], report[pack]["raw"] / 1048576.0,
            report[pack]["packed"] / 1048576.0), flush=True)
    if args.tiles:
        path, ents = bake_tiles(args.out, args.tile_limit)
        print("%s: %d tile sets, file %.1f MB" % (path, len(ents), os.path.getsize(path) / 1048576.0), flush=True)
    print("done in %.1f s" % (time.time() - t0), flush=True)
    if args.verify:
        for pack in report:
            p = os.path.join(args.out, pack + ".MATP")
            d = read_pack(p)
            print("verified %s: %d entries decode" % (p, len(d)), flush=True)
    # Keep the earlier packs' entries when only some groups were baked this run.
    rp = os.path.join(args.out, "bake_report.json")
    merged = {}
    try:
        merged = json.load(open(rp)).get("report", {})
    except (OSError, ValueError):
        pass
    merged.update(report)
    json.dump(dict(report=merged, seconds=time.time() - t0, args=vars(args)), open(rp, "w"), indent=1)


if __name__ == "__main__":
    main()
