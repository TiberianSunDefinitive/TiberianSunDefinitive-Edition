"""Shared code for the infantry sheet pipeline (make_inputs, cut_sheet, complete_frames, preview).

Paths use forward slashes. Nothing here writes into the game folder.
"""
import json
import os
import re
import struct
import sys
import zlib
from collections import deque

import numpy as np
from PIL import Image

ROOT = "C:/Westwood/SUN"
MOD = ROOT + "/modernization"
TOOL = MOD + "/tools/graphics/infantry_sheet"
OUT = os.environ.get("INFANTRY_SHEET_OUT", TOOL + "/out").replace("\\", "/")  # override for dry runs
GFX = MOD + "/graphics"
UNITTEM = GFX + "/palettes/UNITTEM.PAL"
CAMEO_PAL = GFX + "/palettes/CAMEO.PAL"
ARTFS = MOD + "/tools/batch12/raw/ARTFS.INI"  # extracted from the MIX; there is no loose ARTFS.INI
E1_GDI_4X = MOD + "/assets/gdi_light_infantry/integrated/truecolour_complete/frames4x"
E1_NOD_4X = MOD + "/assets/nod_light_infantry/frames4x"
E1_KEYS_4X = MOD + "/assets/gdi_light_infantry/integrated/truecolour/unzipped/frames4x"
HD_CAMEOS = ROOT + "/Cameos"

sys.path.insert(0, MOD + "/tools/batch11")
from tslib import read_shp, write_shp, load_pal  # noqa: E402

# Flat background of the E1 reference sheet (build_shp.py extract()).
BG = (62, 60, 71)
SCALE = 4

# Facing order of the SHP files: 0 = up (12:00), then counter-clockwise in 45 degree steps
# (complete_e1_frames.py: 0 UP, 1 UP-LEFT, 2 LEFT, 3 DOWN-LEFT, 4 DOWN, 5 DOWN-RIGHT, 6 RIGHT, 7 UP-RIGHT).
FACING_NAMES = ["up (12:00)", "up-left (10:30)", "left (9:00)", "down-left (7:30)",
                "down (6:00)", "down-right (4:30)", "right (3:00)", "up-right (1:30)"]
MIRROR_FACING = [0, 7, 6, 5, 4, 3, 2, 1]
COMPASS_FACING = {"N": 0, "NW": 1, "W": 2, "SW": 3, "S": 4, "SE": 5, "E": 6, "NE": 7}


# ---------------------------------------------------------------- pixel classes (E1 rules)
def is_accent(r, g, b):
    return (r > 115) & (r > g + 40) & (b > g + 20)


def is_flash(r, g, b):
    return (r > 180) & (g > 100) & (b < 150) & (r > b + 80)


def is_visor(r, g, b):
    return (g > r + 30) & (b > r + 30)


def classes(arr):
    """arr HxWx4 uint8 -> (opaque, accent, flash) bool masks."""
    r, g, b = (arr[..., i].astype(int) for i in range(3))
    op = arr[..., 3] > 0
    return op, op & is_accent(r, g, b), op & is_flash(r, g, b)


# ---------------------------------------------------------------- INI
def parse_ini(path, into=None):
    d = into if into is not None else {}
    cur = None
    for line in open(path, encoding="latin-1"):
        line = line.split(";")[0].strip()
        if not line:
            continue
        m = re.match(r"^\[(.+)\]$", line)
        if m:
            cur = m.group(1).strip()
            d.setdefault(cur, {})
            continue
        if cur and "=" in line:
            k, v = line.split("=", 1)
            d[cur][k.strip()] = v.strip()
    return d


_RULES = None
_ART = None


def rules():
    global _RULES
    if _RULES is None:
        r = parse_ini(ROOT + "/rules.ini")
        fs = parse_ini(ROOT + "/firestrm.ini")
        order = list(r.get("InfantryTypes", {}).values())
        for t in fs.get("InfantryTypes", {}).values():
            if t not in order:
                order.append(t)
        for sec, kv in fs.items():
            if sec == "InfantryTypes":
                continue
            r.setdefault(sec, {}).update(kv)
        r["__infantry_order__"] = order
        _RULES = r
    return _RULES


def art():
    global _ART
    if _ART is None:
        a = parse_ini(ROOT + "/art.ini")
        if os.path.exists(ARTFS):
            fs = parse_ini(ARTFS)
            for sec, kv in fs.items():
                a.setdefault(sec, {}).update(kv)
        _ART = a
    return _ART


def infantry_types():
    return rules()["__infantry_order__"]


def parse_sequence(name):
    """Sequence section -> {entry: (start, count, jump, facing or None)} with entries that have frames."""
    sec = art().get(name, {})
    out = {}
    for k, v in sec.items():
        parts = [p.strip() for p in v.split(",")]
        if len(parts) < 3 or not parts[0].lstrip("-").isdigit():
            continue
        start, count, jump = int(parts[0]), int(parts[1]), int(parts[2])
        facing = parts[3] if len(parts) > 3 else None
        out[k] = (start, count, jump, facing)
    return out


def side_of(owner):
    o = [s.strip().upper() for s in owner.split(",") if s.strip()]
    if o == ["GDI"]:
        return "gdi"
    if o == ["NOD"]:
        return "nod"
    return "both" if o else "none"


def find_sprite(image):
    loose = ROOT + "/" + image + ".SHP"
    if os.path.exists(loose):
        return loose, "loose file in the game folder"
    ext = GFX + "/infantry/%s/%s.SHP/%s.SHP.SHP" % (image, image, image)
    if os.path.exists(ext):
        return ext, "TIBSUN.MIX (extracted copy)"
    return None, "not found"


def find_cameo(name):
    """-> (path, kind) best source for a cameo: HD install > extracted MIX SHP > loose SHP."""
    if not name:
        return None, "none"
    man = HD_CAMEOS + "/manifest.json"
    if os.path.exists(man):
        m = json.load(open(man))
        if name in m:
            src = m[name].get("source")
            if src and os.path.exists(src):
                return src, "HD (installed %s; full-size source)" % m[name].get("installed", "?")
            p = HD_CAMEOS + "/" + name + ".PNG"
            if os.path.exists(p):
                return p, "HD (installed copy)"
    ext = GFX + "/cameos/%s/%s.SHP/%s.SHP.SHP" % (name, name, name)
    if os.path.exists(ext):
        return ext, "original (TIBSUN.MIX extracted copy)"
    # Loose cameo SHPs in the game folder (WEATICON, UMAGICON and others, 3104 bytes each, 2026-11-06)
    # show only a red grid with CAMEO.PAL, so the MIX copy comes first.
    loose = ROOT + "/" + name + ".SHP"
    if os.path.exists(loose):
        return loose, "original (loose SHP in the game folder)"
    return None, "missing"


def unit_info(unit):
    """Resolve a type name (E3) or image name (CIV1) to everything the tools need."""
    R = rules()
    A = art()
    unit = unit.upper()
    types = infantry_types()
    if unit in types:
        tname = unit
    else:
        tname = next((t for t in types if R.get(t, {}).get("Image", t).upper() == unit), None)
        if tname is None:
            raise SystemExit("unknown infantry type or image: " + unit)
    sec = R.get(tname, {})
    image = sec.get("Image", tname).upper()
    users = [t for t in types if R.get(t, {}).get("Image", t).upper() == image]
    arts = A.get(image, {})
    seqname = arts.get("Sequence") or A.get(tname, {}).get("Sequence")
    cameo = arts.get("Cameo") or A.get(tname, {}).get("Cameo")
    sprite, sprite_src = find_sprite(image)
    info = dict(type=tname, image=image, users=users, name=sec.get("Name", tname),
                owner=sec.get("Owner", ""), side=side_of(sec.get("Owner", "")),
                primary=sec.get("Primary", "none"), secondary=sec.get("Secondary", ""),
                sequence_name=seqname, sequence=parse_sequence(seqname) if seqname else {},
                cameo=cameo, sprite=sprite, sprite_source=sprite_src)
    if sprite:
        W, H, fr = read_shp(sprite)
        info.update(canvas=(W, H), frame_count=len(fr))
    cpath, ckind = find_cameo(cameo)
    info.update(cameo_path=cpath, cameo_kind=ckind)
    return info


def base_side(info):
    """Which finished light infantry set a unit is built from: Nod when every user of the sprite that
    belongs to one side is Nod (SLAV is shared by Slavick and the Nod Elite Cadre), GDI otherwise."""
    R = rules()
    sides = {side_of(R.get(t, {}).get("Owner", "")) for t in info["users"]} - {"both", "none"}
    return "nod" if sides == {"nod"} else "gdi"


# ---------------------------------------------------------------- palettes and SHP rendering
_PAL = {}


def palette(path=UNITTEM):
    if path not in _PAL:
        _PAL[path] = np.array(load_pal(path), dtype=np.uint8)
    return _PAL[path]


def grey_ramp():
    """House colour shown neutral grey in the original-sprite sheet (index 16 lightest)."""
    return np.array([[200 - 9 * k] * 3 for k in range(16)], dtype=np.uint8)


def pink_ramp():
    """The light infantry's accent ramp (E1_design_ramp.txt, index 16 lightest)."""
    rows = [(246, 107, 198), (237, 101, 188), (231, 93, 178), (225, 90, 170), (215, 81, 160),
            (206, 79, 145), (194, 77, 134), (184, 71, 131), (176, 64, 122), (169, 59, 115),
            (160, 53, 108), (145, 51, 98), (134, 47, 90), (130, 40, 84), (125, 33, 80), (119, 27, 75)]
    return np.array(rows, dtype=np.uint8)


def shp_frame_rgba(W, H, f, pal=None, remap=None, shadow=False):
    """One SHP frame on its full canvas as RGBA uint8 (H x W x 4)."""
    pal = palette() if pal is None else pal
    out = np.zeros((H, W, 4), np.uint8)
    if not f["w"] or not f["h"]:
        return out
    idx = np.frombuffer(bytes(f["pix"]), np.uint8).reshape(f["h"], f["w"])
    col = pal[idx].copy()
    if remap is not None:
        m = (idx >= 16) & (idx <= 31)
        col[m] = remap[idx[m] - 16]
    if shadow:
        col[:] = 0
    a = np.where(idx > 0, 255 if not shadow else 128, 0).astype(np.uint8)
    x0, y0 = f["x"], f["y"]
    xs0, ys0 = max(0, -x0), max(0, -y0)
    xs1, ys1 = min(f["w"], W - x0), min(f["h"], H - y0)
    if xs1 <= xs0 or ys1 <= ys0:
        return out
    out[y0 + ys0:y0 + ys1, x0 + xs0:x0 + xs1, :3] = col[ys0:ys1, xs0:xs1]
    out[y0 + ys0:y0 + ys1, x0 + xs0:x0 + xs1, 3] = a[ys0:ys1, xs0:xs1]
    return out


def cameo_image(path):
    """Cameo as RGB PIL image (SHP decoded with CAMEO.PAL, PNG/JPG loaded)."""
    if path.upper().endswith(".SHP"):
        W, H, fr = read_shp(path)
        arr = shp_frame_rgba(W, H, fr[0], pal=palette(CAMEO_PAL))
        return Image.fromarray(arr[..., :3], "RGB")
    return Image.open(path).convert("RGB")


# ---------------------------------------------------------------- geometry
def bbox(alpha):
    ys, xs = np.nonzero(alpha)
    if len(ys) == 0:
        return None
    return int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1


def foot_anchor(arr, scale=1, exclude_flash=True, main_only=True):
    """Foot point (x, y) of a figure, the E1 way: lowest opaque row, mean x of the bottom band
    (1.5 game pixels high); y is the row just below the lowest pixel.

    Flash pixels (with their hot core, anything they enclose and a 3-pixel rim) are left out, and main_only drops pieces
    smaller than 2% of the largest, so a detached blood drop or a muzzle flash does not move the anchor."""
    op, _, fl = classes(arr)
    if exclude_flash:
        r, g = arr[..., 0].astype(int), arr[..., 1].astype(int)
        hot = op & (r > 200) & (g > 180)  # the white-yellow core of a flash
        fz = fl | hot
        m = op & ~dilate(fill_holes(fz), 3) if fz.any() else op
    else:
        m = op
    if not m.any():
        m = op
    if main_only and m.any():
        lab, n = label(m)
        if n > 1:
            sizes = np.bincount(lab.ravel())
            sizes[0] = 0
            m = np.isin(lab, np.nonzero(sizes >= 0.02 * sizes.max())[0])
    ys, xs = np.nonzero(m)
    if len(ys) == 0:
        return None
    y1 = ys.max()
    band = xs[ys >= y1 - max(1, int(round(1.5 * scale))) + 1]
    return float(band.mean()) + 0.5, float(y1 + 1)


def place_on_canvas(arr, W, H, dx=0, dy=0):
    """Paste arr (h x w x 4) onto an empty W x H canvas at offset (dx, dy), clipping."""
    out = np.zeros((H, W, 4), np.uint8)
    h, w = arr.shape[:2]
    x0, y0 = max(0, dx), max(0, dy)
    x1, y1 = min(W, dx + w), min(H, dy + h)
    if x1 > x0 and y1 > y0:
        out[y0:y1, x0:x1] = arr[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
    return out


def crop_canvas(arr, sx, sy, size, scale):
    H, W = arr.shape[:2]
    out = np.zeros((size * scale, size * scale, 4), np.uint8)
    X0, Y0 = sx * scale, sy * scale
    xa, ya = max(0, X0), max(0, Y0)
    xb, yb = min(W, X0 + size * scale), min(H, Y0 + size * scale)
    if xb > xa and yb > ya:
        out[ya - Y0:yb - Y0, xa - X0:xa - X0 + (xb - xa)] = arr[ya:yb, xa:xb]
    return out


def e1_canvas_offset(W, H, scale=1):
    """Offset that moves a 61x61 light infantry canvas onto a W x H canvas, centre on centre (SHAPE_CENTER)."""
    return (W // 2 - 61 // 2) * scale, (H // 2 - 61 // 2) * scale


def load_base4x(side, slot, W=61, H=61):
    d = E1_NOD_4X if side == "nod" else E1_GDI_4X
    arr = np.array(Image.open("%s/E1_%03d_4x.png" % (d, slot)).convert("RGBA"))
    if (W, H) == (61, 61):
        return arr
    dx, dy = e1_canvas_offset(W, H, SCALE)
    return place_on_canvas(arr, W * SCALE, H * SCALE, dx, dy)


def downsample_4x_to_1x(arr4):
    """E1 rule (complete_e1_frames.downsample_4x_to_1x): a 1x pixel is opaque when at least 6 of its
    16 sub-pixels have alpha >= 128, coloured by their integer mean."""
    H4, W4 = arr4.shape[:2]
    H1, W1 = H4 // 4, W4 // 4
    a = arr4[:H1 * 4, :W1 * 4]
    m = (a[..., 3] >= 128).reshape(H1, 4, W1, 4)
    cnt = m.sum(axis=(1, 3))
    out = np.zeros((H1, W1, 4), np.uint8)
    for c in range(3):
        ch = a[..., c].astype(np.int64).reshape(H1, 4, W1, 4)
        s = (ch * m).sum(axis=(1, 3))
        out[..., c] = np.where(cnt >= 6, s // np.maximum(cnt, 1), 0)
    out[..., 3] = np.where(cnt >= 6, 255, 0)
    return out


# ---------------------------------------------------------------- masks without scipy
def dilate(m, it=1):
    for _ in range(it):
        p = np.pad(m, 1)
        m = (p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]
             | p[:-2, :-2] | p[:-2, 2:] | p[2:, :-2] | p[2:, 2:])
    return m


def erode(m, it=1):
    return ~dilate(~m, it)


def closing(m, it=1):
    return erode(dilate(m, it), it)


def label(m):
    """8-connected components -> (labels int32, count)."""
    lab = np.zeros(m.shape, np.int32)
    H, W = m.shape
    n = 0
    ys, xs = np.nonzero(m)
    for y0, x0 in zip(ys, xs):
        if lab[y0, x0]:
            continue
        n += 1
        lab[y0, x0] = n
        q = deque([(y0, x0)])
        while q:
            y, x = q.popleft()
            for dy in (-1, 0, 1):
                yy = y + dy
                if yy < 0 or yy >= H:
                    continue
                for dx in (-1, 0, 1):
                    xx = x + dx
                    if 0 <= xx < W and m[yy, xx] and not lab[yy, xx]:
                        lab[yy, xx] = n
                        q.append((yy, xx))
    return lab, n


def fill_holes(m):
    """Fill enclosed background (4-connected flood from the border)."""
    H, W = m.shape
    outside = np.zeros_like(m)
    q = deque()
    for y in range(H):
        for x in (0, W - 1):
            if not m[y, x] and not outside[y, x]:
                outside[y, x] = True
                q.append((y, x))
    for x in range(W):
        for y in (0, H - 1):
            if not m[y, x] and not outside[y, x]:
                outside[y, x] = True
                q.append((y, x))
    while q:
        y, x = q.popleft()
        for yy, xx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
            if 0 <= yy < H and 0 <= xx < W and not m[yy, xx] and not outside[yy, xx]:
                outside[yy, xx] = True
                q.append((yy, xx))
    return ~outside


# ---------------------------------------------------------------- key rows (the slot map)
# Rows of the E1 reference sheet (build_shp.py ROWS): name -> E1 slot of column c.
E1_ROWS = {
    "ready": lambda c: c,
    "walk": lambda c: 8 + 6 * c,
    "fireup": lambda c: 164 + 6 * c,
    "fireprone": lambda c: 212 + 6 * c,
    "crawl": lambda c: 86 + 6 * c,
    "die1": lambda c: 134 + c,
    "die2": lambda c: 149 + c,
}

# Which sequence entry feeds which key row, and which E1 row stands in for the base art.
ENTRY_ROW = [
    # (sequence entry, row name, E1 stand-in row, note)
    ("Ready", "ready", "ready", ""),
    ("Walk", "walk", "walk", ""),
    ("FireUp", "fireup", "fireup", ""),
    ("FireProne", "fireprone", "fireprone", ""),
    ("Crawl", "crawl", "crawl", ""),
    ("Die1", "die1", "die1", ""),
    ("Die2", "die2", "die2", ""),
    ("Fly", "fly", "walk", "jumpjet flight: base is the walking soldier, pose from the original sprite"),
    ("Hover", "hover", "ready", "jumpjet hover: base is the standing soldier, pose from the original sprite"),
    ("FireFly", "firefly", "fireup", "jumpjet firing in flight: base is the standing fire pose"),
    ("Tumble", "tumble", "die1", "jumpjet tumbling fall: base is the first death"),
    ("Die5", "die5", "die2", "fire death: base is the second death"),
]


def key_rows(info):
    """The unit's key rows: one per distinct sequence block, 8 cells each.

    Facing blocks (jump > 0): cell c is the first frame of facing c.
    Facing-less blocks: die rows take the first 8 frames as E1 did; other blocks take 8 frames
    spread evenly (the medic's heal, the jumpjet tumble)."""
    seq = info["sequence"]
    nbody = info["frame_count"] // 2
    rows = []
    seen = set()
    for entry, row, standin, note in ENTRY_ROW:
        if entry not in seq:
            continue
        start, count, jump, facing = seq[entry]
        if count <= 0 or start >= nbody:
            continue
        if (start, count, jump) in seen:
            continue
        if entry == "Crawl" and start == seq.get("Walk", (None,))[0]:
            continue
        seen.add((start, count, jump))
        stand_note = note
        if jump > 0:
            slots = [start + c * jump for c in range(8)]
            kind = "facing"
        else:
            if row.startswith("die") or row == "tumble":
                slots = [start + min(c, count - 1) for c in range(8)]
            else:
                slots = [start + int(round(c * (count - 1) / 7.0)) for c in range(8)]
            kind = "frames"
        if entry == "FireUp" and jump == 0:
            row, standin, stand_note = "special", "ready", (
                "facing-less FireUp block (%d frames): base is the standing soldier facing down-left, "
                "pose from the original sprite" % count)
            kind = "frames"
        e1 = [E1_ROWS[standin](c) for c in range(8)]
        if row == "special":
            e1 = [3] * 8
        rows.append(dict(row=row, entry=entry, kind=kind, start=start, count=count, jump=jump,
                         slots=slots, e1_slots=e1, standin=standin, note=stand_note))
    return rows


NO_WEAPON = ("", "none")


def has_weapon(info):
    R = rules()
    return any(R.get(t, {}).get("Primary", "none").lower() not in NO_WEAPON for t in info["users"])


def silhouette_iou(a, b):
    opa, _, fa = classes(a)
    opb, _, fb = classes(b)
    ma, mb = opa & ~fa, opb & ~fb
    u = (ma | mb).sum()
    return float((ma & mb).sum()) / u if u else 1.0


def unit_rows(info, extra_key_iou=0.75):
    """key_rows plus the unit's own rules:
    - a unit none of whose users carries a weapon gets no fire rows (its fire slots copy Ready / Crawl);
    - a fire row whose original frames change shape a lot within the shot (silhouette overlap with
      the first frame below extra_key_iou, e.g. the disc throw) gets a second key row at the frame
      that differs most, so the throw or the recoil is drawn instead of only a muzzle flash."""
    rows = key_rows(info)
    armed = has_weapon(info)
    if not armed:
        rows = [r for r in rows if r["row"] not in ("fireup", "fireprone", "firefly")]
    W, H = info["canvas"]
    _, _, fr = read_shp(info["sprite"])
    extra = []
    for r in rows:
        if r["kind"] != "facing" or r["count"] < 3 or not r["row"].startswith("fire"):
            continue
        scores = np.zeros(r["count"])
        for c in range(8):
            a0 = shp_frame_rgba(W, H, fr[r["slots"][c]])
            for k in range(1, r["count"]):
                scores[k] += silhouette_iou(a0, shp_frame_rgba(W, H, fr[r["slots"][c] + k])) / 8.0
        scores[0] = 9
        k = int(scores.argmin())
        if scores[k] < extra_key_iou:
            extra.append(dict(r, row="%s_k%d" % (r["row"], k), slots=[s + k for s in r["slots"]],
                              key_offset=k, note="second key of the shot (frame %d of %d): pose from the "
                              "original sprite, base is the same fire pose" % (k + 1, r["count"]),
                              mean_iou=round(float(scores[k]), 3)))
    for e in extra:
        i = next(n for n, r in enumerate(rows) if r["row"] == e["row"].split("_k")[0])
        rows.insert(i + 1, e)
    for r in rows:
        r.setdefault("key_offset", 0)
    return rows, armed


def frames_root(unit):
    return OUT + "/" + unit_info(unit)["image"]


def save_png(arr, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray(arr, "RGBA" if arr.shape[2] == 4 else "RGB").save(path)
