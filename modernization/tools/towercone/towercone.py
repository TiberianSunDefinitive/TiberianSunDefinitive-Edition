"""Offline check of the light tower's three-dimensional beam (b44-tower-light-buildings).

Renders a made-up isometric scene (ground, a light tower, a building in the beam, one beside it,
one behind the tower, a round tank narrower than its footprint) the way the GPU light pass sees it
and applies the cone test of fs_worldlight.sc (DISC branch, body path) to it:

  * each pixel's true surface point is found by casting the view ray against the scene;
  * the depth key is made as the engine makes it: ground pixels hold their ground row, upright
    pixels the 90 degree gradient (ground row of their base plus a third of their height in rows);
  * the shader's reconstruction is then run from what the pass has: the screen column and row, the
    key, and the building records (footprint, base height, art height);
  * the old rule (plain ground distance to the pool and the foot cut) and the new rule are applied.

Writes evidence images and prints the reconstruction error.  Run: py -I towercone.py <out dir>
"""
import math
import os
import sys

import numpy as np
from PIL import Image

ZPX = 15.0 / 104.0          # Screen rows per lepton of height (Z_Lepton_To_Pixel of one level).
R2 = 0.70710678
UP_C, UP_S = 0.8660254, 0.5  # The voxel view's up axis (30 degrees), the fixed isometric basis.

# Light pass values (gpulight.h GpuLightLook TOWER_*).
BODY_GAIN = 1.0   # TOWER_FACE_GAIN
BODY_FLAT = 0.35  # TOWER_FLAT_SHARE
NEAR_MAX = 1.6
BOX_GAP = 640.0
WEDGE = "--wedge" in sys.argv  # Building keys from the shared z-shape instead of the ideal wall gradient.

W, H = 460, 270
TAC_X, TAC_Y = -260.0, 140.0  # Screen origin: sx = (X - Y) * 24/256 - TAC_X, row = (X + Y) * 12/256 - TAC_Y - Z * ZPX.


def cell(c):
    return c * 256.0


# Scene: boxes (x0, y0, w cells, h cells, art height, colour, round).
LAMP = np.array([cell(10.5), cell(14.5), 0.0 + 430.0])
POOL = np.array([LAMP[0] + 1000.0 * 0.50, LAMP[1] - 1000.0 * 0.866, 0.0])
REACH = 302.0
INNER = 0.45
CLEAR = 0.5 * math.sqrt(2.0) * 256.0 + 64.0

TOWER = dict(name="tower", x0=cell(10), y0=cell(14), w=1, h=1, art=600.0, col=(0.42, 0.40, 0.38), round=False)
IN_BEAM = dict(name="in beam", x0=cell(11.5), y0=cell(9), w=3, h=2, art=400.0, col=(0.40, 0.36, 0.42), round=False)
SCENES = {
    # A building whose face stands just behind the pool, one beside the beam, one behind the tower.
    "a_beam": [TOWER, IN_BEAM,
               dict(name="beside", x0=cell(15.5), y0=cell(11), w=2, h=2, art=300.0, col=(0.36, 0.40, 0.44), round=False),
               dict(name="behind tower", x0=cell(7), y0=cell(15.5), w=2, h=2, art=300.0, col=(0.40, 0.42, 0.36), round=False)],
    # A round tank (narrower than its footprint box) between the lamp and the pool: lit on the side facing the lamp, shades the pool.
    "b_occluder": [TOWER, IN_BEAM,
                   dict(name="tank", x0=cell(10.5), y0=cell(11.8), w=2, h=2, art=260.0, col=(0.44, 0.40, 0.34), round=True)],
    # A building in the pool whose visible faces turn away from the lamp.
    "c_facing_away": [TOWER,
                      dict(name="side on", x0=cell(10.8), y0=cell(10.2), w=1, h=2, art=300.0, col=(0.38, 0.38, 0.40), round=False)],
}
BOXES = SCENES["a_beam"]


def screen(X, Y, Z):
    return (X - Y) * 24.0 / 256.0 - TAC_X, (X + Y) * 12.0 / 256.0 - TAC_Y - Z * ZPX


def ray_z(s, row):
    """Height of the view ray of a pixel row at s = X + Y."""
    return (s * 12.0 / 256.0 - TAC_Y - 0.5 - row) / ZPX


def ray_s(z, row):
    return (row + 0.5 + TAC_Y + z * ZPX) * 256.0 / 12.0


def box_hit(bx, b, row):
    """The shader's box intersection: nearest s on the footprint box, its normal (ground axes)."""
    x0, y0 = bx["x0"], bx["y0"]
    x1, y1 = x0 + 256.0 * bx["w"], y0 + 256.0 * bx["h"]
    lo = max(2 * x0 - b, 2 * y0 + b, ray_s(0.0, row))
    s_top = ray_s(bx["art"], row)
    hx, hy = 2 * x1 - b, 2 * y1 + b
    hi = min(hx, hy, s_top)
    if hi < lo:
        return None
    if s_top <= min(hx, hy):
        n = (0.0, 0.0, 1.0)
    elif hx < hy:
        n = (R2, R2, 0.0)     # +X face.
    else:
        n = (-R2, R2, 0.0)    # +Y face.
    return hi, n


def true_hit(bx, b, row):
    """Ground truth: boxes as boxes, the tank as an upright cylinder inscribed in its footprint."""
    if not bx["round"]:
        return box_hit(bx, b, row)
    cx = bx["x0"] + 128.0 * bx["w"]
    cy = bx["y0"] + 128.0 * bx["h"]
    rad = 128.0 * min(bx["w"], bx["h"]) * 0.9
    if abs(b - (cx - cy)) > rad * 1.4142:
        return None
    s_top = ray_s(bx["art"], row)
    best = None
    # From the nearest point the ray can meet the cylinder (or its top plane) away from the viewer.
    s = min(cx + cy + rad * 1.4142, s_top)
    lo = max(ray_s(0.0, row), cx + cy - rad * 1.4142)
    step = 2.0
    while s >= lo:
        X, Y = (s + b) * 0.5, (s - b) * 0.5
        if (X - cx) ** 2 + (Y - cy) ** 2 <= rad * rad:
            z = ray_z(s, row)
            if z <= bx["art"] + 1e-3:
                if abs(s - s_top) < step and z >= bx["art"] - 2.0:
                    n = (0.0, 0.0, 1.0)
                else:
                    dx, dy = X - cx, Y - cy
                    ln = math.hypot(dx, dy)
                    n = ((dx - dy) * R2 / ln, (dx + dy) * R2 / ln, 0.0)
                best = (s, n)
            break
        s -= step
    return best


def cone_weight(p, ground):
    """Disc profile of the lamp's cone at p and the near factor (k = plane distance / distance)."""
    lz, pz = LAMP[2], POOL[2]
    if p[2] > lz - 16.0 or p[2] < pz - 2.0 * (lz - pz):
        return 0.0, 1.0
    k = (lz - pz) / max(lz - p[2], 1.0)
    g = LAMP[:2] + (p[:2] - LAMP[:2]) * k - POOL[:2]
    dd = math.hypot(*g) / REACH
    if dd >= 1.0:
        return 0.0, k
    r = 1.0 if dd <= INNER else 1.0 - (dd - INNER) / (1.0 - INNER)
    return r * r * (3.0 - 2.0 * r), k


def old_weight(wp, ground):
    if ground:
        return cone_weight(wp, True)[0]
    g = wp[:2] - POOL[:2]
    dd = math.hypot(*g) / REACH
    if dd >= 1.0:
        return 0.0
    r = 1.0 if dd <= INNER else 1.0 - (dd - INNER) / (1.0 - INNER)
    w = r * r * (3.0 - 2.0 * r)
    t = min(max((wp[2] - POOL[2] - 16.0) / 40.0, 0.0), 1.0)
    return w * (1.0 - t * t * (3.0 - 2.0 * t))


def occ_height(x, y):
    """Occluder map: per cell the top of a box standing on it (bilinear between cell centres)."""
    def at(cx, cy):
        top = 0.0
        for bx in BOXES:
            if bx["x0"] / 256 <= cx < bx["x0"] / 256 + bx["w"] and bx["y0"] / 256 <= cy < bx["y0"] / 256 + bx["h"]:
                top = max(top, bx["art"])
        return top
    fx, fy = x / 256.0 - 0.5, y / 256.0 - 0.5
    ix, iy = math.floor(fx), math.floor(fy)
    tx, ty = fx - ix, fy - iy
    a = at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx
    c = at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx
    return a * (1 - ty) + c * ty


def shadow(p, src, clear):
    """fs_worldlight.sc Shadow with the GpuLightLook SHADOW_* values."""
    d = src[:2] - p[:2]
    ln = max(math.hypot(*d), 1.0)
    start, stop = 96.0, ln - clear
    if stop <= start:
        return 1.0
    steps = min(max(math.ceil((stop - start) / 160.0), 1), 12)
    lit = 1.0
    for k in range(steps):
        s = start + (stop - start) * (k + 0.5) / steps
        zr = p[2] + (src[2] - p[2]) * s / ln
        h = occ_height(p[0] + d[0] / ln * s, p[1] + d[1] / ln * s) - zr
        soft = 96.0 + 0.25 * s
        t = min(max((h - 72.0) / soft, 0.0), 1.0)
        lit = min(lit, 1.0 - t * t * (3 - 2 * t))
    return lit


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else "."
    os.makedirs(out, exist_ok=True)
    global BOXES
    for name, boxes in SCENES.items():
        BOXES = boxes
        print("scene", name)
        render(out, name + ("_wedge" if WEDGE else ""))


def render(out, scene):
    base = np.zeros((H, W, 3))
    old = np.zeros((H, W))
    new = np.zeros((H, W))
    err_img = np.zeros((H, W))
    errs = {bx["name"]: [] for bx in BOXES}
    errs_inv = {bx["name"]: [] for bx in BOXES}
    lit_top = {bx["name"]: 0.0 for bx in BOXES}
    for row in range(H):
        for sx in range(W):
            b = (sx + 0.5 + TAC_X) * 256.0 / 24.0
            # Nearest surface along the view ray.
            best_s, best_n, best_bx = ray_s(0.0, row), (0.0, 0.0, 1.0), None
            for bx in BOXES:
                hit = true_hit(bx, b, row)
                if hit and hit[0] > best_s:
                    best_s, best_n, best_bx = hit[0], hit[1], bx
            s = best_s
            tp = np.array([(s + b) * 0.5, (s - b) * 0.5, ray_z(s, row)])
            ground = best_bx is None
            # The depth key: ground row for the ground, the 90 degree gradient for upright art.
            h_rows = tp[2] * ZPX
            r0 = s * 12.0 / 256.0 - TAC_Y        # Ground row of the point's base at height 0.
            key_row = r0 if ground else r0 + h_rows / 3.0
            if not ground and WEDGE:
                # BUILDNGZ.SHP: its depth falls 1/3 row per pixel away from the front corner where a
                # true wall falls 2/3, so off the corner the key stands nearer than the wall.
                fx, _ = screen(best_bx["x0"] + 256.0 * best_bx["w"], best_bx["y0"] + 256.0 * best_bx["h"], 0.0)
                key_row += abs(sx + 0.5 - fx) / 3.0
            # The pass's decode (wp) and the inversion of the 90 degree gradient.
            a = (key_row + 0.5 + TAC_Y) * 256.0 / 12.0
            wp = np.array([(a + b) * 0.5, (a - b) * 0.5, (key_row - row) / ZPX])
            hr = key_row - row
            ai = (key_row - 0.25 * hr + 0.5 + TAC_Y) * 256.0 / 12.0
            inv = np.array([(ai + b) * 0.5, (ai - b) * 0.5, 0.75 * hr / ZPX])
            # Colour: flat albedo with a weak fixed sun so the faces read.
            col = np.array(best_bx["col"] if best_bx else (0.30, 0.27, 0.22))
            sun = np.array([-0.707, 0.612, 0.354])
            base[row, sx] = col * (0.75 + 0.35 * max(np.dot(best_n, sun), 0.0))
            old[row, sx] = old_weight(wp, ground)
            if ground:
                new[row, sx] = cone_weight(wp, True)[0]
                continue
            # Shader body path: of the footprint boxes the pixel's ray meets, the hit nearest (in X + Y)
            # to the point the depth key gives, within BOX_GAP; no hit: the inverted point.
            p, n, best_err = inv, None, BOX_GAP
            for bx in BOXES:
                hit = box_hit(bx, b, row)
                if hit and abs(hit[0] - ai) < best_err:
                    best_err = abs(hit[0] - ai)
                    p = np.array([(hit[0] + b) * 0.5, (hit[0] - b) * 0.5, ray_z(hit[0], row)])
                    n = hit[1]
            errs[best_bx["name"]].append(np.linalg.norm(p - tp))
            errs_inv[best_bx["name"]].append(np.linalg.norm(inv - tp))
            err_img[row, sx] = np.linalg.norm(p - tp)
            if math.hypot(*(p[:2] - LAMP[:2])) < CLEAR:
                new[row, sx] = old_weight(wp, False)    # Its own tower: the earlier rule.
                continue
            w, k = cone_weight(p, False)
            if w <= 0.0:
                continue
            dl = LAMP - p
            lg = np.array([(dl[0] - dl[1]) * R2, (dl[0] + dl[1]) * R2, dl[2]])
            lg /= np.linalg.norm(lg)
            f = BODY_FLAT if n is None else BODY_GAIN * max(np.dot(n, lg), 0.0)
            w *= min(k * k, NEAR_MAX) * f
            w *= shadow(p, LAMP, CLEAR)
            new[row, sx] = w
            if w > 0.05:
                lit_top[best_bx["name"]] = max(lit_top[best_bx["name"]], tp[2])

    def lit(wmap):
        a = 0.46 * 0.9 * wmap[..., None] * np.array([1.0, 0.97, 0.89])
        img = base * (1.0 + 1.8 * a)
        return np.clip(img, 0, 1)

    def save(arr, name):
        Image.fromarray((np.clip(arr, 0, 1) * 255).astype(np.uint8)).resize((W * 2, H * 2), Image.NEAREST).save(os.path.join(out, name))

    # Mark the lamp.
    lx, ly = screen(*LAMP)
    a_old, a_new = lit(old), lit(new)
    for img in (a_old, a_new):
        img[int(ly) - 2:int(ly) + 3, int(lx) - 2:int(lx) + 3] = (1.0, 1.0, 0.6)
    save(np.concatenate([a_old, a_new], axis=1), scene + "_old_vs_new.png")
    save(np.repeat((err_img / 200.0)[..., None], 3, axis=2), scene + "_position_error.png")
    for name, e in errs.items():
        if e:
            e = np.array(e)
            ei = np.array(errs_inv[name])
            print("%-13s pixels %6d  error median %6.1f  p90 %6.1f  max %6.1f leptons  (depth inversion alone: median %6.1f  p90 %6.1f)"
                  % (name, len(e), np.median(e), np.percentile(e, 90), e.max(), np.median(ei), np.percentile(ei, 90)))
    print("highest lit point (w > 0.05), leptons: " + ", ".join("%s %.0f" % kv for kv in lit_top.items()))
    print("lit pixels (w > 0.05): old %d, new %d" % ((old > 0.05).sum(), (new > 0.05).sum()))


if __name__ == "__main__":
    main()
