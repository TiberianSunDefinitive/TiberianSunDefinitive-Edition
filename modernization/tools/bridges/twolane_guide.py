"""Shape guide and piece map for the two-cell (2-lane) wooden low bridge (NLOBRDG).

Three east-west 2-lane spans on one 384 x 216 (exact 16:9) canvas (game pixels),
drawn at K times that size without stair steps:
  row 0 intact  21 01 02 03 04 19
  row 1 damaged 22 06 07 05 20
  row 2 broken  21 09 27 08 19
Same cell projection as gen_narrow_lowbridge.py and the engine: sx = 24 (x - y), sy = 12 (x + y) - z.
IDs encode both slot and lane so height-aware extraction splits cleanly at w = +0.50:
  Lane 0 (w <= 0.50): 2 * n + 1
  Lane 1 (w >= 0.50): 2 * n + 2
"""
import os
import random
import numpy as np
from PIL import Image, ImageDraw

W, H, K, KEY = 384, 216, 8, (40, 96, 208)
ROWS = [(21, 1, 2, 3, 4, 19), (22, 6, 7, 5, 20), (21, 9, 27, 8, 19)]
ORIGIN = [(220, 46), (144, 82), (68, 118)]   # exact 16:9, ~22px L/R, ~25px T/B, 74px perp spacing
DECK, W0, W_MID, W1, RAIL0, RAIL1 = 5.0, -0.36, 0.50, 1.36, -0.40, 1.40
SLOTS = [(r, i, p) for r, ps in enumerate(ROWS) for i, p in enumerate(ps)]


def centre(r, i):
    return ORIGIN[r][0] + 24 * i, ORIGIN[r][1] + 12 * i


def height(p, s):
    c = lambda v: min(1.0, max(0.0, v))
    if p in (19, 20):
        return max(0.2, DECK * (1.0 - c((s + 0.20) / 0.58)))
    if p in (21, 22):
        return max(0.2, DECK * c((s + 0.38) / 0.58))
    if p == 5:
        return DECK - 2.2 * c((-0.05 - s) / 0.45) ** 2
    if p == 6:
        return DECK - 2.2 * c((s - 0.05) / 0.45) ** 2
    if p == 7:
        return DECK - 2.2
    return DECK


COL = dict(
    a=(150, 112, 70),
    b=(136, 100, 62),
    c=(124, 92, 58),
    worn=(114, 86, 56),
    gap=(50, 34, 20),
    side=(72, 50, 30),
    beam=(60, 42, 27),
    center=(88, 64, 38),
    curb=(162, 126, 84),
    rail=(174, 138, 94),
    rside=(92, 66, 38),
    post=(80, 56, 32),
    stone=(146, 139, 126),
    dirt=(112, 90, 62),
    burnt=(58, 46, 36),
    pile=(66, 48, 30),
)


def make():
    im = Image.new("RGB", (W * K, H * K), KEY)
    ids = Image.new("L", (W * K, H * K), 0)
    d, di = ImageDraw.Draw(im), ImageDraw.Draw(ids)
    rnd = random.Random(4602)

    for n, (r, i, p) in enumerate(SLOTS):
        ox, oy = centre(r, i)

        def pt(s, w, z):
            return ((ox + 24 * (s - w)) * K, (oy + 12 * (s + w) - z) * K)

        def poly(pts, col, lane):
            q = [pt(*a) for a in pts]
            d.polygon(q, fill=COL[col] if isinstance(col, str) else col)
            di.polygon(q, fill=2 * n + 1 + lane)

        def h(s):
            return height(p, s)

        def wall(s0, s1, w, z0, z1, col, lane):
            poly([(s0, w, z0(s0)), (s1, w, z0(s1)), (s1, w, z1(s1)), (s0, w, z1(s0))], col, lane)

        def top(s0, s1, wa, wb, z, col):
            # Split cross-bridge top polygons cleanly at w = W_MID (0.50) so lane IDs match.
            if wa < W_MID < wb:
                poly([(s0, wa, z(s0)), (s1, wa, z(s1)), (s1, W_MID, z(s1)), (s0, W_MID, z(s0))], col, 0)
                poly([(s0, W_MID, z(s0)), (s1, W_MID, z(s1)), (s1, wb, z(s1)), (s0, wb, z(s0))], col, 1)
            else:
                ln = 0 if (wa + wb) * 0.5 < W_MID else 1
                poly([(s0, wa, z(s0)), (s1, wa, z(s1)), (s1, wb, z(s1)), (s0, wb, z(s0))], col, ln)

        def post(s, w, z0, z1, lane, col="post", rr=0.036, cap="rail"):
            poly([(s - rr, w + rr, z0), (s + rr, w + rr, z0), (s + rr, w + rr, z1), (s - rr, w + rr, z1)], col, lane)
            poly([(s + rr, w + rr, z0), (s + rr, w - rr, z0), (s + rr, w - rr, z1), (s + rr, w + rr, z1)], COL["beam"], lane)
            poly([(s - rr, w - rr, z1), (s + rr, w - rr, z1), (s + rr, w + rr, z1), (s - rr, w - rr, z1)], cap, lane)

        dam = p in (20, 22, 5, 6, 7)
        if p == 27:
            # Destroyed span: splintered pier pilings + drifting broken planks on both lanes
            for s, w, z, ln in (
                (-0.22, -0.30, 3.6, 0),
                (0.20, -0.28, 2.5, 0),
                (-0.08, 0.28, 2.2, 0),
                (-0.18, 0.72, 2.0, 1),
                (-0.18, 1.28, 2.7, 1),
                (0.24, 1.30, 3.7, 1),
            ):
                post(s, w, 0.0, z, ln, "pile", 0.052, "c")
            poly([(-0.16, -0.02, 0.6), (0.20, 0.12, 0.6), (0.19, 0.19, 0.6), (-0.17, 0.05, 0.6)], "beam", 0)
            poly([(-0.14, 0.86, 0.6), (0.22, 0.98, 0.6), (0.21, 1.05, 0.6), (-0.15, 0.93, 0.6)], "beam", 1)
            continue

        lo, hi = -0.5, 0.5
        if p == 9:
            hi = 0.10
        if p == 8:
            lo = -0.10
        if p in (19, 20):
            hi = 0.38
        if p in (21, 22):
            lo = -0.38
        ramp = p in (19, 20, 21, 22)

        # Shore dirt/gravel apron
        if p in (19, 20):
            top(0.30, 0.50, W0, W1, lambda s: 0.0, "dirt")
        if p in (21, 22):
            top(-0.50, -0.30, W0, W1, lambda s: 0.0, "dirt")

        # Broken stringers extending into the gap
        if p in (8, 9):
            for w, length, ln in (
                (-0.24, 0.22, 0),
                (0.12, 0.28, 0),
                (0.50, 0.32, 0),
                (0.88, 0.24, 1),
                (1.24, 0.20, 1),
            ):
                a, b = (hi - 0.03, hi + length) if p == 9 else (lo + 0.03, lo - length)
                poly([(a, w - 0.035, 4.0), (b, w - 0.035, 1.3), (b, w + 0.035, 1.3), (a, w + 0.035, 4.0)], "burnt", ln)

        # Guardrail helper
        def rail(w, front, lane):
            a, b = lo, hi
            if p in (19, 20):
                b = 0.30
            if p in (21, 22):
                a = -0.30
            if p == 9:
                b = 0.02
            if p == 8:
                a = -0.02
            wall(a, b, w, h, lambda s: h(s) + 1.4, "rside", lane)
            top(a, b, w - 0.035, w + 0.035, lambda s: h(s) + 1.4, "curb")
            for s in (-0.30, 0.20):
                if a < s < b:
                    post(s, w, h(s), h(s) + (5.0 if not (dam and s > 0) else 3.2), lane)
            runs = [(a, b)]
            if p == 7:
                runs = [(a, -0.20), (0.24, b)] if front else [(a, 0.08)]
            if p in (20, 22):
                runs = [(a, -0.02)] if front else [(a, b)]
            for x, y in runs:
                wall(x, y, w, lambda s: h(s) + 3.6, lambda s: h(s) + 4.9, "rside", lane)
                top(x, y, w - 0.028, w + 0.028, lambda s: h(s) + 4.9, "rail")

        # Far guardrail (Lane 0)
        rail(RAIL0, False, 0)

        # Timber pier pilings along outer near edge & centerline under deck
        if not ramp:
            for s in ((-0.25,) if p == 9 else (0.25,) if p == 8 else (0.0,)):
                post(s, W1 - 0.02, -1.5, h(s) - 0.5, 1, "pile", 0.055)
                post(s, W_MID, -1.5, h(s) - 0.8, 1, "pile", 0.048)

        # Outer near edge beam (Lane 1)
        wall(lo, hi, W1 + 0.02, lambda s: max(0.0, h(s) - 4.4) if not ramp else 0.0, h, "side", 1)

        # Deck planks: 5 cross planks per cell, with worn twin tracks and centerline divider strip
        for k in range(5):
            a, b = -0.5 + k * 0.2, -0.3 + k * 0.2
            if b <= lo + 0.001 or a >= hi - 0.001:
                continue
            a, b = max(a, lo), min(b, hi)
            stone = (p in (19, 20) and k == 4) or (p in (21, 22) and k == 0)
            g = 0.012
            if p == 7 and k in (1, 3):
                # Blown plank holes in opposing lanes
                top(a, b, W0, W1, lambda s: h(s) - 1.5, "gap")
                if k == 1:
                    top(a + g, b - g, 0.28, W1, h, "burnt")
                else:
                    top(a + g, b - g, W0, 0.72, h, "burnt")
                continue
            if (p == 9 and b > hi - 0.01) or (p == 8 and a < lo + 0.01):
                for j in range(10):
                    wa = W0 + (W1 - W0) * j / 10.0
                    wb = W0 + (W1 - W0) * (j + 1) / 10.0
                    e = rnd.uniform(0.0, 0.14)
                    top(a if p == 9 else a - e, b + e if p == 9 else b, wa, wb, h, "burnt")
                continue
            tone = "abcab"[(k + i * 2) % 5]
            base_col = "stone" if stone else ("burnt" if p == 7 else tone)
            top(a, b, W0, W1, h, "gap")
            top(a + g, b - g, W0, W1, h, base_col)
            if not stone and p != 7:
                # Subtle worn wheel tracks in Lane 0 (around w=0.08) and Lane 1 (around w=0.92)
                top(a + g, b - g, -0.10, 0.26, h, "worn")
                top(a + g, b - g, 0.74, 1.10, h, "worn")
            # Heavy longitudinal center timber joint at w = 0.50
            top(a, b, W_MID - 0.032, W_MID + 0.032, lambda s: h(s) + 0.12, "center")

        # Near guardrail (Lane 1)
        rail(RAIL1, True, 1)

    return im, np.array(ids), SLOTS


if __name__ == "__main__":
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    out = os.path.join(root, "graphics", "twolane_bridge", "inputs")
    os.makedirs(out, exist_ok=True)
    im, ids, sl = make()
    im4 = im.resize((W * K // 2, H * K // 2), Image.LANCZOS).resize((W * K, H * K), Image.LANCZOS)
    guide_path = os.path.join(out, "guide.png")
    im4.save(guide_path)
    # Check bounding box margins
    nz_y, nz_x = np.where(ids > 0)
    print(
        f"Wrote {guide_path} size={im4.size} "
        f"bbox=({nz_x.min()/K:.1f},{nz_y.min()/K:.1f})..({nz_x.max()/K:.1f},{nz_y.max()/K:.1f}) "
        f"of ({W},{H})"
    )
    print("Unique IDs:", len(np.unique(ids)) - 1, "expected:", len(sl) * 2)
