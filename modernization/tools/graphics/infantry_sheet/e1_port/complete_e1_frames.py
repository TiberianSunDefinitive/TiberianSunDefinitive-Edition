"""Port of modernization/assets/gdi_light_infantry/integrated/complete_e1_frames.py (this machine).

usage: py -I complete_e1_frames.py [--src <key frames root>] [--out <output root>] [--shp-out <E1GDI.SHP path>]

Changes from the original: paths are arguments with the original locations as inputs and an
output folder under infantry_sheet/out/_e1_port as the default target (the original wrote into the
asset folder), and importing the module creates no folders, so complete_frames.py can reuse the
helpers. The frame logic is unchanged.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import argparse
import os
import sys
import math
from PIL import Image

sys.path.insert(0, (_SUN_DEV + '/modernization/tools/batch11'))
from tslib import read_shp, load_pal, write_shp

SRC_ROOT = (_SUN_DEV + '/modernization/assets/gdi_light_infantry/integrated/truecolour/unzipped')
OUT_ROOT = (_SUN_DEV + '/modernization/tools/graphics/infantry_sheet/out/_e1_port/gdi')
ORIG_SHP = (_SUN_DEV + '/modernization/assets/gdi_light_infantry/E1.SHP')
PAL_PATH = (_SUN_DEV + '/modernization/graphics/palettes/UNITTEM.PAL')
SHP_OUT = OUT_ROOT + "/E1GDI.SHP"

FRAMES_1X = os.path.join(OUT_ROOT, "frames")
FRAMES_4X = os.path.join(OUT_ROOT, "frames4x")


def set_roots(src=None, out=None, shp_out=None):
    global SRC_ROOT, OUT_ROOT, FRAMES_1X, FRAMES_4X, SHP_OUT
    if src:
        SRC_ROOT = src
    if out:
        OUT_ROOT = out
        SHP_OUT = OUT_ROOT + "/E1GDI.SHP"
    if shp_out:
        SHP_OUT = shp_out
    FRAMES_1X = os.path.join(OUT_ROOT, "frames")
    FRAMES_4X = os.path.join(OUT_ROOT, "frames4x")
    os.makedirs(FRAMES_1X, exist_ok=True)
    os.makedirs(FRAMES_4X, exist_ok=True)


W1, H1 = 61, 61
W4, H4 = 244, 244


def is_flash(r, g, b):
    return r > 180 and g > 100 and b < 150 and r > b + 80


def is_flash_halo(r, g, b):
    return r > 145 and g > 85 and b < 125 and r > b + 50 and g > b + 20


def strip_flash(im4: Image.Image) -> Image.Image:
    out = im4.copy()
    px = out.load()
    w, h = out.size
    flash_pts = set()
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a > 0 and is_flash(r, g, b):
                flash_pts.add((x, y))
    if not flash_pts:
        return out
    to_clear = set(flash_pts)
    frontier = list(flash_pts)
    for _ in range(6):
        next_f = []
        for cx, cy in frontier:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    nx, ny = cx + dx, cy + dy
                    if 0 <= nx < w and 0 <= ny < h and (nx, ny) not in to_clear:
                        r, g, b, a = px[nx, ny]
                        if a > 0 and (is_flash_halo(r, g, b) or (r > b + 25 and r > 80 and not (r > 115 and b > g + 20))):
                            to_clear.add((nx, ny))
                            next_f.append((nx, ny))
        frontier = next_f
    for x, y in to_clear:
        px[x, y] = (0, 0, 0, 0)

    visited = set()
    for y in range(h):
        for x in range(w):
            if px[x, y][3] > 0 and (x, y) not in visited:
                comp = []
                stack = [(x, y)]
                visited.add((x, y))
                while stack:
                    cx, cy = stack.pop()
                    comp.append((cx, cy))
                    for dx in (-1, 0, 1):
                        for dy in (-1, 0, 1):
                            nx, ny = cx + dx, cy + dy
                            if 0 <= nx < w and 0 <= ny < h and (nx, ny) not in visited and px[nx, ny][3] > 0:
                                visited.add((nx, ny))
                                stack.append((nx, ny))
                if len(comp) < 120:
                    for cx, cy in comp:
                        px[cx, cy] = (0, 0, 0, 0)
    return out


def downsample_4x_to_1x(im4: Image.Image) -> Image.Image:
    px4 = im4.load()
    im1 = Image.new("RGBA", (W1, H1), (0, 0, 0, 0))
    px1 = im1.load()
    for y in range(H1):
        for x in range(W1):
            rs = gs = bs = cnt = 0
            for sy in range(4):
                yy = y * 4 + sy
                for sx in range(4):
                    xx = x * 4 + sx
                    r, g, b, a = px4[xx, yy]
                    if a >= 128:
                        rs += r
                        gs += g
                        bs += b
                        cnt += 1
            if cnt >= 6:
                px1[x, y] = (rs // cnt, gs // cnt, bs // cnt, 255)
    return im1


def save_slot(slot: int, im4: Image.Image, im1: Image.Image = None):
    p4 = os.path.join(FRAMES_4X, f"E1_{slot:03d}_4x.png")
    p1 = os.path.join(FRAMES_1X, f"E1_{slot:03d}.png")
    im4.save(p4)
    if im1 is None:
        im1 = downsample_4x_to_1x(im4)
    im1.save(p1)


def load_4x(slot: int) -> Image.Image:
    return Image.open(os.path.join(SRC_ROOT, "frames4x", f"E1_{slot:03d}_4x.png")).convert("RGBA")


def load_1x(slot: int) -> Image.Image:
    return Image.open(os.path.join(SRC_ROOT, "frames", f"E1_{slot:03d}.png")).convert("RGBA")


def sprite_centroid_x(im: Image.Image, y0: int, y1: int) -> int:
    px = im.load()
    xs = [x for y in range(y0, y1) for x in range(W4) if px[x, y][3] > 0]
    return int(round(sum(xs) / len(xs))) if xs else W4 // 2


def rotate_band_nearest(im: Image.Image, y_top: int, y_bot: int, cx: int, cy: int, angle_deg: float) -> Image.Image:
    """Rotate a horizontal band [y_top, y_bot) around (cx, cy) using NEAREST to keep hard pixel edges & accent colors."""
    band = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    band.alpha_composite(im.crop((0, y_top, W4, y_bot)), (0, y_top))
    if abs(angle_deg) < 0.1:
        return band
    return band.rotate(angle_deg, resample=Image.NEAREST, center=(cx, cy))


def make_walk_cycle(walk0: Image.Image) -> list:
    """
    Build a smooth 6-frame walk cycle (k0..k5) strictly anchored to walk0's own pose & foot position,
    with alternating leg strides and arm/gun swing around the shoulder/chest pivot.
    Returns [k1, k2, k3, k4, k5] (k0 is kept untouched).
    """
    bbox = walk0.getbbox()
    if not bbox:
        return [walk0.copy() for _ in range(5)]
    x0, y0, x1, y1 = bbox
    h = y1 - y0
    neck_y = y0 + int(h * 0.33)
    hip_y = y0 + int(h * 0.64)
    shoulder_y = y0 + int(h * 0.44)
    chest_cx = sprite_centroid_x(walk0, neck_y, hip_y)

    # Opposite stride legs: mirror only the leg pixels (hip_y..y1) around the legs' own centroid X
    lower_raw = walk0.crop((0, hip_y, W4, y1))
    lb = lower_raw.getbbox()
    leg_cx = sprite_centroid_x(walk0, hip_y, y1)

    legs_a = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    legs_a.alpha_composite(lower_raw, (0, hip_y))

    legs_b = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    legs_pass = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    if lb:
        lx0, _, lx1, _ = lb
        lw = lx1 - lx0
        lh = y1 - hip_y
        lower_flipped = lower_raw.crop((lx0, 0, lx1, lh)).transpose(Image.FLIP_LEFT_RIGHT)
        legs_b.alpha_composite(lower_flipped, (leg_cx - lw // 2, hip_y))

        narrow_w = max(4, int(round(lw * 0.78)))
        lower_narrow = lower_raw.crop((lx0, 0, lx1, lh)).resize((narrow_w, lh), Image.NEAREST)
        legs_pass.alpha_composite(lower_narrow, (leg_cx - narrow_w // 2, hip_y))

    head = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    head.alpha_composite(walk0.crop((0, 0, W4, neck_y)), (0, 0))

    # 6-frame cycle: (legs, arm_angle_deg, upper_dy)
    specs = [
        (legs_pass,  4.5, -3),  # k1: passing A
        (legs_b,     6.0, -1),  # k2: stride B
        (legs_b,     2.0,  0),  # k3: stride B settle
        (legs_pass, -4.5, -3),  # k4: passing B
        (legs_a,    -5.5, -1),  # k5: returning to stride A
    ]
    out_frames = []
    for legs, ang, dy in specs:
        fr = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
        fr.alpha_composite(legs, (0, 0))
        arms = rotate_band_nearest(walk0, neck_y, hip_y, chest_cx, shoulder_y, ang)
        fr.alpha_composite(arms, (0, dy))
        fr.alpha_composite(head, (0, dy))
        out_frames.append(fr)
    return out_frames


def shift_image(im: Image.Image, dx: int, dy: int) -> Image.Image:
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    out.alpha_composite(im, (dx, dy))
    return out


def recenter_bbox_x(im: Image.Image, target_cx: int = W4 // 2, target_y1: int = None) -> Image.Image:
    bbox = im.getbbox()
    if not bbox:
        return im.copy()
    x0, y0, x1, y1 = bbox
    dx = target_cx - (x0 + x1) // 2
    dy = (target_y1 - y1) if target_y1 is not None else 0
    return shift_image(im, dx, dy)


def make_up_ready(ready_down_raw: Image.Image, prone_up_raw: Image.Image) -> Image.Image:
    """
    Build a true back-facing 12:00 UP standing soldier:
    - Rounded olive-tan helmet back (zero visor/teal pixels)
    - Clean centered tactical backpack between symmetrical shoulder pads (preserving side silhouette)
    - Shaded back-of-legs & boots + vertical 12:00 rifle barrel behind right shoulder.
    """
    base = recenter_bbox_x(ready_down_raw, target_cx=122, target_y1=128)
    out = base.copy()
    px = out.load()

    # 1. Convert ALL cyan/teal visor & inner face pixels (y=28..54) into contoured olive-tan helmet back
    for y in range(24, 56):
        for x in range(104, 141):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            is_cy_or_teal = (b > r + 4 and g > r + 4)
            is_inner_face = (37 <= y <= 50 and 113 <= x <= 131 and r < 95 and not (r > 110 and b > g + 20))
            if is_cy_or_teal or is_inner_face:
                if y <= 38:
                    px[x, y] = (128, 116, 84, 255)
                elif y <= 44:
                    px[x, y] = (104, 94, 68, 255)
                elif y <= 48:
                    px[x, y] = (78, 70, 50, 255)
                else:
                    px[x, y] = (50, 45, 34, 255)

    # Clear front diagonal gun pixels across thighs/waist
    for y in range(60, 102):
        for x in range(102, 142):
            r, g, b, a = px[x, y]
            if a > 0 and y < 90 and 114 <= x <= 132 and r < 65 and g < 65 and b < 68:
                px[x, y] = (74, 68, 50, 255) if y < 74 else (84, 76, 54, 255)

    # 2. Paint a crisp 16px-wide olive-tan tactical backpack squarely centered on upper back (x=114..130, y=49..73)
    for y in range(49, 74):
        for x in range(114, 131):
            is_border = (y in (49, 73) or x in (114, 130))
            is_seam = (y in (57, 65) or x == 122)
            if is_border:
                px[x, y] = (14, 14, 12, 255)
            elif is_seam:
                px[x, y] = (46, 42, 30, 255)
            elif y < 57:
                # Top flap lit highlight
                px[x, y] = (126, 114, 82, 255) if y < 53 else (104, 94, 68, 255)
            elif y < 65:
                px[x, y] = (98, 88, 64, 255)
            else:
                px[x, y] = (78, 70, 50, 255)

    # 3. Draw vertical 12:00 rifle barrel rising behind right shoulder (x=130..133, y=14..46)
    for y in range(14, 47):
        for dx, col in [(-1, (14, 14, 12, 255)), (0, (58, 60, 64, 255)), (1, (86, 88, 92, 255)), (2, (14, 14, 12, 255))]:
            if y == 14 and dx in (0, 1):
                col = (14, 14, 12, 255)
            if 130 + dx >= 129 and (px[130 + dx, y][3] == 0 or y >= 37):
                px[130 + dx, y] = col

    # 4. Subtle back-of-leg darkening so heels/calves clearly face away
    for y in range(78, 125):
        for x in range(100, 145):
            r, g, b, a = px[x, y]
            if a > 0 and r > 35 and not (r > 110 and b > g + 20):
                px[x, y] = (max(20, int(r * 0.85)), max(18, int(g * 0.85)), max(16, int(b * 0.85)), 255)

    return out


def strip_visor_to_helmet_back(im: Image.Image) -> Image.Image:
    """Replace any cyan/teal edge visor pixels on away-facing frames with olive-tan helmet armor."""
    out = im.copy()
    px = out.load()
    w, h = out.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a > 0 and b > r + 5 and g > r + 5:
                px[x, y] = (86, 78, 56, 255) if y < 44 else (58, 52, 38, 255)
    return out


def make_ul_ready(ready_up: Image.Image) -> Image.Image:
    """
    Build Ready[1] (10:30 UP-LEFT) directly as a variant of Ready[0]:
    - Turn shoulders/backpack ~30 deg toward UL (backpack nudged slightly right, left shoulder & leg ahead-left)
    - Zero visible visor (still back-facing away-left like OG Ready 1)
    - Rifle barrel raised diagonally UP-LEFT at ~10:30.
    """
    out = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    # Lower legs: keep back stance, nudge left leg (-2, -2) ahead toward UL
    out.alpha_composite(ready_up.crop((0, 74, 122, H4)), (-2, 72))
    out.alpha_composite(ready_up.crop((122, 74, W4, H4)), (122, 74))

    # Upper body without the vertical 12:00 rifle tip above shoulder
    upper_src = ready_up.crop((0, 0, W4, 75)).copy()
    upx = upper_src.load()
    for y in range(0, 48):
        for x in range(128, 138):
            r, g, b, a = upx[x, y]
            if a > 0 and y < 45 and not (r > 110 and b > g + 20) and max(r, g, b) < 95:
                upx[x, y] = (0, 0, 0, 0)
    # Slight leftward turn of upper torso (-1px)
    out.alpha_composite(upper_src, (-1, 0))

    # Paint crisp 10:30 UP-LEFT rifle barrel from left shoulder/forearm (x=107, y=47 -> x=90, y=30)
    px = out.load()
    for t in range(19):
        bx = 107 - t
        by = 47 - int(round(t * 0.90))
        if 0 <= bx < W4 and 0 <= by < H4:
            for dy, col in [(-1, (14, 14, 12, 255)), (0, (60, 62, 66, 255)), (1, (88, 90, 94, 255)), (2, (14, 14, 12, 255))]:
                if 0 <= by + dy < H4 and (px[bx, by + dy][3] == 0 or t >= 3):
                    px[bx, by + dy] = col
    return out


def find_leg_split_x(im: Image.Image, hip_y: int, y1: int) -> int:
    """Find the vertical gap column between left and right legs near centroid so legs split cleanly."""
    px = im.load()
    leg_cx = sprite_centroid_x(im, hip_y, y1)
    y_lo = hip_y + max(2, (y1 - hip_y) // 4)
    best_x, best_cnt = leg_cx, 10**9
    for x in range(max(1, leg_cx - 8), min(W4 - 1, leg_cx + 9)):
        cnt = sum(1 for y in range(y_lo, y1) if px[x, y][3] > 0)
        score = cnt * 100 + abs(x - leg_cx)
        if score < best_cnt:
            best_cnt = score
            best_x = x
    return best_x


def leg_centroid_x(leg_band: Image.Image, y_lo: int, y_hi: int) -> float:
    px = leg_band.load()
    sx = 0
    cnt = 0
    for y in range(max(0, y_lo), min(H4, y_hi + 1)):
        for x in range(W4):
            if px[x, y][3] > 0:
                sx += x
                cnt += 1
    return (sx / cnt) if cnt else W4 * 0.5


def render_articulated_leg(leg_band: Image.Image, hip_y: int, y1: int,
                           hip_dx: float,
                           knee_dx: float, knee_dy: float,
                           shin_dx: float, shin_dy: float) -> Image.Image:
    """
    Two-segment (thigh + shin/boot) hip-anchored leg renderer.
    - Smoothly anchors [hip_y - 3 .. knee_y] from (0 -> hip_dx -> hip_dx + knee_dx)
    - Pivots [knee_y .. y1] from knee to ankle (hip_dx + knee_dx + shin_dx, knee_dy + shin_dy)
      keeping row heights strictly monotonic (clamped monotonic progression + 2D Bresenham bridge)
      so calves/boots stay thick and connected without notches, seams, or crunched silhouettes.
    """
    out = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    src = leg_band.load()
    dst = out.load()
    top_y = max(0, hip_y - 3)
    knee_y = hip_y + max(8, int(round((y1 - hip_y) * 0.46)))
    thigh_h = max(1, knee_y - hip_y)
    shin_h = max(1, y1 - knee_y)

    # Smooth C1 weighting near knee so thigh->shin bends cleanly instead of a sharp corner notch
    disp = {}
    for y in range(top_y, y1 + 1):
        if y < hip_y:
            u = (y - top_y) / float(max(1, hip_y - top_y))
            u = u * u * (3.0 - 2.0 * u)
            disp[y] = (hip_dx * u, 0.0)
        elif y <= knee_y:
            t = (y - hip_y) / float(thigh_h)
            ts = 0.7 * t + 0.3 * (t * t * (3.0 - 2.0 * t))
            disp[y] = (hip_dx + knee_dx * ts, knee_dy * ts)
        else:
            t = (y - knee_y) / float(shin_h)
            ts = 0.65 * t + 0.35 * (t * t * (3.0 - 2.0 * t))
            # Prevent severe upward folding (keep monotonic spacing >= 0.45 px per source row)
            raw_y = (y - knee_y) + knee_dy + shin_dy * ts
            min_y = (y - knee_y) * 0.42 + knee_dy
            dy = max(min_y, raw_y) - (y - knee_y)
            disp[y] = (hip_dx + knee_dx + shin_dx * ts, dy)

    prev_ix, prev_iy = int(round(disp[top_y][0])), int(round(disp[top_y][1]))
    for y in range(top_y, y1 + 1):
        ix = int(round(disp[y][0]))
        iy = int(round(disp[y][1]))
        steps = max(1, abs(ix - prev_ix), abs(iy - prev_iy))
        # Paint from source row top_y..y1, bridging integer deltas along (prev -> cur)
        for s in range(steps + 1):
            bx = int(round(prev_ix + (ix - prev_ix) * (s / float(steps))))
            by = int(round(prev_iy + (iy - prev_iy) * (s / float(steps))))
            for x in range(W4):
                c = src[x, y]
                if c[3] == 0:
                    continue
                tx, ty = x + bx, y + by
                if 0 <= tx < W4 and 0 <= ty < H4:
                    dst[tx, ty] = c
        prev_ix, prev_iy = ix, iy
    return out


def make_run_cycle_24(base_stand: Image.Image, dir_x: float, dir_y: float,
                      lean_deg: float, head_lead_x: float,
                      reach_x: float = 11.5, reach_y: float = 5.0,
                      heel_kick_y: float = 6.0, knee_lift_y: float = 5.0,
                      arm_swing_deg: float = 7.0, bounce_amp: float = 3.0,
                      n_frames: int = 24) -> list:
    """
    Generate an athletic n_frames (default 24) combat SPRINT / RUN cycle:
    - Forward combat torso lean (lean_deg) + active arm/rifle pumping around lean
    - Symmetrically centered hip origins + C1 two-joint leg kinematics (knee drive & kicked heel)
    - Double-frequency vertical flight bounce (low on strike, high on airborne cross).
    """
    bbox = base_stand.getbbox()
    if not bbox:
        return [base_stand.copy() for _ in range(n_frames)]
    x0, y0, x1, y1 = bbox
    h = y1 - y0
    neck_y = y0 + int(h * 0.33)
    shoulder_y = y0 + int(h * 0.45)
    hip_y = y0 + int(h * 0.60)
    chest_cx = sprite_centroid_x(base_stand, neck_y, hip_y)
    split_x = find_leg_split_x(base_stand, hip_y, y1)

    hip_top = max(0, hip_y - 3)
    leg_a = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    leg_a.alpha_composite(base_stand.crop((0, hip_top, split_x, y1)), (0, hip_top))
    leg_b = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    leg_b.alpha_composite(base_stand.crop((split_x, hip_top, W4, y1)), (split_x, hip_top))

    # Pull resting stance legs smoothly toward shared pelvis center during a sprint stride
    # so both half-cycles (A forward & B forward) stay symmetric with no crossover collapse
    ax = leg_centroid_x(leg_a, hip_y, hip_y + 10)
    bx = leg_centroid_x(leg_b, hip_y, hip_y + 10)
    pelvis_cx = 0.5 * (ax + bx)
    hip_pull_a = (pelvis_cx - ax) * 0.70
    hip_pull_b = (pelvis_cx - bx) * 0.70

    head = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    head.alpha_composite(base_stand.crop((0, 0, W4, neck_y + 1)), (0, 0))

    def leg_kinematics(phi: float, base_pull: float):
        c = math.cos(phi)
        s = math.sin(phi)
        drive = max(0.0, -s)        # high-knee recovery (3pi/2)
        kick  = max(0.0, s)         # push-off heel lift (pi/2..pi)
        rear  = max(0.0, -c)        # full rear extension (pi)
        fwd   = max(0.0, c)         # full forward reach (0)

        # Slight hip stride advance/recoil along facing
        hip_dx = base_pull + dir_x * (1.8 * c)
        # Knee joint relative to hip
        k_prog = 0.54 * c + 0.14 * drive
        knee_dx = dir_x * (reach_x * k_prog)
        knee_dy = dir_y * (reach_y * k_prog) - knee_lift_y * drive + 1.0 * fwd - 0.5 * rear

        # Shin + boot relative to knee (bent back sharply behind knee on rear/recovery)
        s_prog = 0.42 * fwd - 0.62 * rear - 0.34 * drive
        shin_dx = dir_x * (reach_x * s_prog)
        shin_dy = dir_y * (reach_y * s_prog) - heel_kick_y * (0.78 * rear + 0.35 * kick * (1.0 - fwd)) - (knee_lift_y * 0.32) * drive + 1.2 * fwd
        return hip_dx, knee_dx, knee_dy, shin_dx, shin_dy, c

    out = []
    for k in range(n_frames):
        theta = 2.0 * math.pi * k / float(n_frames)
        bounce_y = int(round(-bounce_amp + bounce_amp * math.cos(2.0 * theta)))
        lean_now = lean_deg + arm_swing_deg * math.sin(theta)
        gun_shift_x = int(round(dir_x * 2.5 * math.cos(theta)))
        hip_bounce_y = bounce_y // 2

        ka = leg_kinematics(theta, hip_pull_a)
        kb = leg_kinematics(theta + math.pi, hip_pull_b)

        fr = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
        a_img = render_articulated_leg(leg_a, hip_y, y1, ka[0], ka[1], ka[2], ka[3], ka[4])
        b_img = render_articulated_leg(leg_b, hip_y, y1, kb[0], kb[1], kb[2], kb[3], kb[4])
        if ka[5] >= kb[5]:
            fr.alpha_composite(b_img, (0, hip_bounce_y))
            fr.alpha_composite(a_img, (0, hip_bounce_y))
        else:
            fr.alpha_composite(a_img, (0, hip_bounce_y))
            fr.alpha_composite(b_img, (0, hip_bounce_y))

        torso = rotate_band_nearest(base_stand, neck_y, hip_y + 5, chest_cx, hip_y, lean_now)
        fr.alpha_composite(torso, (gun_shift_x, bounce_y))
        head_tilted = head.rotate(lean_deg * 0.48, resample=Image.NEAREST, center=(chest_cx, neck_y))
        fr.alpha_composite(head_tilted, (int(round(head_lead_x)) + gun_shift_x // 2, bounce_y))
        out.append(fr)
    return out


def make_vertical_run_cycle_24(base_stand: Image.Image, facing_up: bool, n_frames: int = 24) -> list:
    """
    Generate an athletic n_frames vertical sprint cycle for 12:00 UP or 6:00 DOWN:
    - Alternating high-knee drive vs kicked-up rear sole/boot behind thigh
    - Strong vertical flight bounce + dynamic shoulder/backpack/rifle pump.
    """
    bbox = base_stand.getbbox()
    if not bbox:
        return [base_stand.copy() for _ in range(n_frames)]
    x0, y0, x1, y1 = bbox
    h = y1 - y0
    cx = (x0 + x1) // 2
    neck_y = y0 + int(h * 0.34)
    shoulder_y = y0 + int(h * 0.45)
    hip_y = y0 + int(h * 0.61)
    hip_top = max(0, hip_y - 3)

    leg_l = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    leg_l.alpha_composite(base_stand.crop((0, hip_top, cx, y1)), (0, hip_top))
    leg_r = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    leg_r.alpha_composite(base_stand.crop((cx, hip_top, W4, y1)), (cx, hip_top))
    head = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    head.alpha_composite(base_stand.crop((0, 0, W4, neck_y + 1)), (0, 0))

    def vert_leg(phi: float, side_sign: float):
        c = math.cos(phi)
        s = math.sin(phi)
        rear = max(0.0, -c)
        drive = max(0.0, -s)
        fwd = max(0.0, c)
        if facing_up:
            knee_dy = -3.0 * drive + 1.5 * fwd - 1.0 * rear
            shin_dy = -6.5 * rear - 3.5 * drive + 2.0 * fwd
            knee_dx = side_sign * (1.5 * rear)
            shin_dx = side_sign * (2.5 * rear)
        else:
            knee_dy = -4.5 * drive + 1.5 * fwd - 0.5 * rear
            shin_dy = -5.5 * rear - 3.0 * drive + 2.0 * fwd
            knee_dx = side_sign * (2.0 * fwd)
            shin_dx = side_sign * (1.0 * rear)
        return 0.0, knee_dx, knee_dy, shin_dx, shin_dy

    out = []
    for k in range(n_frames):
        theta = 2.0 * math.pi * k / float(n_frames)
        bounce_y = int(round(-3.0 + 3.0 * math.cos(2.0 * theta)))
        hip_bounce_y = bounce_y // 2
        rock_deg = 7.0 * math.sin(theta)
        sway_x = int(round(2.0 * math.sin(theta)))

        kl = vert_leg(theta, -1.0)
        kr = vert_leg(theta + math.pi, +1.0)

        fr = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
        fr.alpha_composite(render_articulated_leg(leg_l, hip_y, y1, *kl), (sway_x, hip_bounce_y))
        fr.alpha_composite(render_articulated_leg(leg_r, hip_y, y1, *kr), (sway_x, hip_bounce_y))
        torso = rotate_band_nearest(base_stand, neck_y, hip_y + 5, cx, shoulder_y, rock_deg)
        fr.alpha_composite(torso, (sway_x, bounce_y))
        fr.alpha_composite(head, (sway_x, bounce_y))
        out.append(fr)
    return out


def draw_clean_muzzle_flash(im: Image.Image, mx: int, my: int, dx_dir: float, dy_dir: float) -> Image.Image:
    """Paint a crisp, connected true-colour muzzle flash cone originating tightly at barrel tip (mx, my)."""
    out = im.copy()
    px = out.load()
    length = 22
    norm = math.hypot(dx_dir, dy_dir) or 1.0
    ux, uy = dx_dir / norm, dy_dir / norm
    vx, vy = -uy, ux  # perpendicular unit vector

    for s in range(0, length + 1):
        # Tapered teardrop flame width: broad luminous flare near s=5..10, sharp tip at s=length
        half_w = 6.2 * math.sin(min(1.0, (s + 2) / float(length + 2)) * math.pi) ** 0.72
        if s >= length - 3:
            half_w = max(0.7, half_w * 0.45)
        for p in range(-8, 9):
            if abs(p) > half_w + 1.1:
                continue
            rx = int(round(mx + ux * s + vx * p))
            ry = int(round(my + uy * s + vy * p))
            if not (0 <= rx < W4 and 0 <= ry < H4):
                continue
            r_norm = abs(p) / max(0.9, half_w)
            if abs(p) > half_w:
                if px[rx, ry][3] == 0 or s >= 2:
                    px[rx, ry] = (175, 58, 12, 255)
            elif r_norm < 0.45 and 1 <= s <= length * 0.58:
                px[rx, ry] = (255, 250, 175, 255)  # hot white-yellow core
            elif r_norm < 0.80 and s <= length * 0.82:
                px[rx, ry] = (255, 205, 55, 255)   # bright golden flame
            else:
                px[rx, ry] = (238, 118, 22, 255)   # fiery orange flame edge
    return out


def make_back_diagonal_fireup(ul_ready: Image.Image, flash_donor: Image.Image) -> Image.Image:
    """
    Build FireUp f=1 (10:30 UP-LEFT) upright (zero sideways lean, matching Ready[1]),
    with extended 10:30 aiming rifle barrel + connected diagonal muzzle flash.
    """
    out = ul_ready.copy()
    px = out.load()
    for t in range(18, 25):
        bx = 107 - t
        by = 47 - int(round(t * 0.90))
        for dy, col in [(-1, (14, 14, 12, 255)), (0, (62, 64, 68, 255)), (1, (88, 90, 94, 255)), (2, (14, 14, 12, 255))]:
            if 0 <= bx < W4 and 0 <= by + dy < H4:
                px[bx, by + dy] = col
    return draw_clean_muzzle_flash(out, 83, 25, -1.0, -0.90)


def make_up_fireup(up_ready: Image.Image, fire_up_raw: Image.Image) -> Image.Image:
    """Back-facing 12:00 UP firing pose: uses back-facing Ready[0] + tightly connected 12:00 muzzle flash."""
    return draw_clean_muzzle_flash(up_ready, 131, 18, 0.0, -1.0)


def make_vertical_walk_cycle(base_stand: Image.Image) -> list:
    """
    Build all 6 walk frames (k0..k5) for UP (0), UL (1), DOWN (4), UR (7) from an upright base.
    Produces unmistakable alternating left/right leg stride plus natural bob & shoulder rock.
    Returns [k0, k1, k2, k3, k4, k5].
    """
    bbox = base_stand.getbbox()
    if not bbox:
        return [base_stand.copy() for _ in range(6)]
    x0, y0, x1, y1 = bbox
    h = y1 - y0
    cx = (x0 + x1) // 2
    neck_y = y0 + int(h * 0.34)
    shoulder_y = y0 + int(h * 0.45)
    hip_y = y0 + int(h * 0.62)

    left_leg_src = base_stand.crop((0, hip_y, cx, y1))
    right_leg_src = base_stand.crop((cx, hip_y, W4, y1))

    lh = y1 - hip_y
    # Clear knee-lift compression vs planted extension so cardinal UP/DOWN stride reads distinctly
    l_raised = left_leg_src.resize((left_leg_src.width, max(6, int(round(lh * 0.72)))), Image.NEAREST)
    r_raised = right_leg_src.resize((right_leg_src.width, max(6, int(round(lh * 0.72)))), Image.NEAREST)
    l_mid = left_leg_src.resize((left_leg_src.width, max(6, int(round(lh * 0.86)))), Image.NEAREST)
    r_mid = right_leg_src.resize((right_leg_src.width, max(6, int(round(lh * 0.86)))), Image.NEAREST)

    # (left_leg_img, l_dy, right_leg_img, r_dy, upper_dy, torso_rot_deg)
    specs = [
        (l_raised, -2, right_leg_src, 2, -2,  4.5),  # k0: left knee clearly lifted, right planted low
        (l_mid,     0, r_mid,         0, -3,  2.0),  # k1: passing A
        (left_leg_src, 2, r_raised,  -2, -1, -3.5),  # k2: weight shifting to right lift
        (left_leg_src, 2, r_raised,  -2, -2, -4.5),  # k3: right knee clearly lifted, left planted low
        (l_mid,     0, r_mid,         0, -3, -2.0),  # k4: passing B
        (l_raised, -2, right_leg_src, 2, -1,  3.5),  # k5: weight shifting back to left lift
    ]
    out_frames = []
    head = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    head.alpha_composite(base_stand.crop((0, 0, W4, neck_y)), (0, 0))

    for l_img, l_dy, r_img, r_dy, u_dy, ang in specs:
        fr = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
        fr.alpha_composite(l_img, (0, hip_y + l_dy))
        fr.alpha_composite(r_img, (cx, hip_y + r_dy))
        torso_band = rotate_band_nearest(base_stand, neck_y, hip_y + 3, cx, shoulder_y, ang)
        fr.alpha_composite(torso_band, (0, u_dy))
        fr.alpha_composite(head, (0, u_dy))
        out_frames.append(fr)
    return out_frames


def make_idle_frame(base: Image.Image, head_dx: int, upper_dy: int) -> Image.Image:
    """Keep feet 100% planted; only shift upper torso/head subtly."""
    bbox = base.getbbox()
    if not bbox:
        return base.copy()
    _, y0, _, y1 = bbox
    split_y = y0 + int((y1 - y0) * 0.50)
    out = Image.new("RGBA", base.size, (0, 0, 0, 0))
    lower = base.crop((0, split_y, W4, H4))
    upper = base.crop((0, 0, W4, split_y))
    out.alpha_composite(lower, (0, split_y))
    out.alpha_composite(upper, (head_dx, upper_dy))
    return out


def make_crouch(ready4: Image.Image, crawl4: Image.Image, t: float) -> Image.Image:
    """
    Create a crouch transition frame interpolating anchor between Ready (t=0) and Crawl (t=1).
    t=0.35 -> high crouch, t=0.68 -> low crouch.
    """
    rb = ready4.getbbox()
    cb = crawl4.getbbox()
    if not rb:
        return ready4.copy()
    rx0, ry0, rx1, ry1 = rb
    rcx = (rx0 + rx1) // 2
    if cb:
        cx0, cy0, cx1, cy1 = cb
        ccx = (cx0 + cx1) // 2
        ccy = cy1
    else:
        ccx, ccy = rcx, ry1

    crop = ready4.crop(rb)
    cw, ch = crop.size
    squash = 1.0 - 0.52 * t
    new_h = max(8, int(round(ch * squash)))
    new_w = max(8, int(round(cw * (1.0 + 0.18 * t))))
    squashed = crop.resize((new_w, new_h), Image.NEAREST)

    ax = int(round(rcx * (1.0 - t) + ccx * t))
    ay = int(round(ry1 * (1.0 - t) + ccy * t))
    out = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
    out.alpha_composite(squashed, (ax - new_w // 2, ay - new_h))
    return out


def main():
    # 1. Copy all 56 existing truecolour frames untouched (Ready and Walk facings remapped below to match HumanShape[])
    existing = set()
    for fn in os.listdir(os.path.join(SRC_ROOT, "frames4x")):
        if fn.endswith("_4x.png"):
            slot = int(fn[3:6])
            existing.add(slot)
            save_slot(slot, load_4x(slot), load_1x(slot))
    print(f"Copied {len(existing)} existing frames")

    # 1b. Remap Ready (0..7) so f=0..7 match E1.SHP screen clock:
    # 0=12:00 UP, 1=10:30 UP-LEFT, 2=9:00 LEFT, 3=7:30 DOWN-LEFT, 4=6:00 DOWN, 5=4:30 DOWN-RIGHT, 6=3:00 RIGHT, 7=1:30 UP-RIGHT
    ready_down = recenter_bbox_x(load_4x(4), target_cx=122, target_y1=128)
    ready_up = make_up_ready(load_4x(4), load_4x(212))
    ready_ul = make_ul_ready(ready_up)
    ready_ur = ready_ul.transpose(Image.FLIP_LEFT_RIGHT)
    ready_left = recenter_bbox_x(load_4x(2), target_cx=122, target_y1=128)
    ready_right = ready_left.transpose(Image.FLIP_LEFT_RIGHT)
    ready_dr = recenter_bbox_x(load_4x(5), target_cx=122, target_y1=128)
    ready_dl = ready_dr.transpose(Image.FLIP_LEFT_RIGHT)
    ready_frames = [
        ready_up,     # 0: 12:00 UP (back of helmet + backpack, no visor)
        ready_ul,     # 1: 10:30 UP-LEFT (variant of 0, back-turned + gun angled UL)
        ready_left,   # 2:  9:00 LEFT
        ready_dl,     # 3:  7:30 DOWN-LEFT
        ready_down,   # 4:  6:00 DOWN (facing straight toward camera)
        ready_dr,     # 5:  4:30 DOWN-RIGHT
        ready_right,  # 6:  3:00 RIGHT
        ready_ur,     # 7:  1:30 UP-RIGHT (mirror of 1, back-turned + gun angled UR)
    ]
    for f, rim in enumerate(ready_frames):
        save_slot(f, rim)

    # 2. FireUp (164..211) and FireProne (212..259): keep feet 100% planted
    # f=0 (164): back-facing 12:00 UP + connected vertical muzzle flash
    fire_up0 = make_up_fireup(ready_up, load_4x(164))
    for s, im in [(164, fire_up0), (165, ready_up), (166, fire_up0), (167, ready_up), (168, fire_up0), (169, ready_up)]:
        save_slot(s, im)

    # f=1 (170) and f=7 (206): true back-3/4 away-facing angled 10:30 UL and 1:30 UR (variant of 164, no front face)
    fire_ul0 = make_back_diagonal_fireup(ready_ul, load_4x(170))
    fire_ur0 = fire_ul0.transpose(Image.FLIP_LEFT_RIGHT)
    for k, im in enumerate([fire_ul0, ready_ul, fire_ul0, ready_ul, fire_ul0, ready_ul]):
        save_slot(170 + k, im)
    for k, im in enumerate([fire_ur0, ready_ur, fire_ur0, ready_ur, fire_ur0, ready_ur]):
        save_slot(206 + k, im)

    for base in (164, 212):
        for f in range(8):
            if base == 164 and f in (0, 1, 7):
                continue
            k0_slot = base + f * 6
            k0 = load_4x(k0_slot)
            no_flash = strip_flash(k0)
            save_slot(k0_slot + 1, no_flash)
            save_slot(k0_slot + 2, k0)
            save_slot(k0_slot + 3, no_flash)
            save_slot(k0_slot + 4, k0)
            save_slot(k0_slot + 5, no_flash)

    # 3. Die1 (142..148) and Die2 (157..163)
    die1_end = load_4x(141)
    for s in range(142, 149):
        save_slot(s, die1_end)
    die2_end = load_4x(156)
    for s in range(157, 164):
        save_slot(s, die2_end)

    # 4. Unused slot 85
    save_slot(85, ready_down)

    # 5. Idle1 (56..70, facing W = Ready[2]) and Idle2 (71..84, facing E = Ready[6])
    idle1_base = ready_frames[2]
    for k in range(15):
        t = k / 15.0 * 2.0 * math.pi
        hdx = int(round(2 * math.sin(t)))
        udy = -1 if (3 <= k <= 10) else 0
        save_slot(56 + k, make_idle_frame(idle1_base, hdx, udy))

    idle2_base = ready_frames[6]
    for k in range(14):
        t = k / 14.0 * 2.0 * math.pi
        hdx = int(round(-2 * math.sin(t)))
        udy = -1 if (2 <= k <= 9) else 0
        save_slot(71 + k, make_idle_frame(idle2_base, hdx, udy))

    # 6. High-FPS Athletic Sprint / Run (30 frames x 8 facings -> slots 292..531; plus 6-keyframe Walk -> 8..55)
    # 0=12:00 UP, 1=10:30 UP-LEFT, 2=9:00 LEFT, 3=7:30 DOWN-LEFT, 4=6:00 DOWN, 5=4:30 DOWN-RIGHT, 6=3:00 RIGHT, 7=1:30 UP-RIGHT
    run_0 = make_vertical_run_cycle_24(ready_up, facing_up=True, n_frames=30)
    run_1 = make_run_cycle_24(ready_ul,   -1.0, -0.45, lean_deg=7.5,  head_lead_x=-2.5, reach_x=10.5, reach_y=5.5, heel_kick_y=5.5, knee_lift_y=4.5, arm_swing_deg=6.0, bounce_amp=2.8, n_frames=30)
    run_2 = make_run_cycle_24(ready_left, -1.0,  0.00, lean_deg=13.0, head_lead_x=-3.5, reach_x=14.5, reach_y=0.0, heel_kick_y=7.0, knee_lift_y=5.5, arm_swing_deg=7.5, bounce_amp=3.0, n_frames=30)
    run_5 = make_run_cycle_24(ready_dr,    0.88, 0.44, lean_deg=-8.5, head_lead_x=2.5,  reach_x=11.0, reach_y=5.0, heel_kick_y=5.5, knee_lift_y=5.0, arm_swing_deg=6.0, bounce_amp=2.8, n_frames=30)
    run_4 = make_vertical_run_cycle_24(ready_down, facing_up=False, n_frames=30)
    run_3 = [im.transpose(Image.FLIP_LEFT_RIGHT) for im in run_5]
    run_6 = [im.transpose(Image.FLIP_LEFT_RIGHT) for im in run_2]
    run_7 = [im.transpose(Image.FLIP_LEFT_RIGHT) for im in run_1]
    run_seqs = [run_0, run_1, run_2, run_3, run_4, run_5, run_6, run_7]

    for f, seq30 in enumerate(run_seqs):
        for k6 in range(6):
            save_slot(8 + f * 6 + k6, seq30[k6 * 5])
        for k30 in range(30):
            save_slot(292 + f * 30 + k30, seq30[k30])

    # 7. Crawl (86..133, 8 facings x 6 subframes) - clock-aligned to E1.SHP
    crawl_bases = [
        recenter_bbox_x(strip_flash(load_4x(212)), 122, target_y1=136),         # 0: 12:00 UP (prone back/backpack facing camera)
        recenter_bbox_x(load_4x(128).transpose(Image.FLIP_LEFT_RIGHT), 122),    # 1: 10:30 UP-LEFT
        recenter_bbox_x(load_4x(92), 122),                                      # 2:  9:00 LEFT
        recenter_bbox_x(load_4x(104), 122),                                     # 3:  7:30 DOWN-LEFT
        recenter_bbox_x(load_4x(110), 122),                                     # 4:  6:00 DOWN
        recenter_bbox_x(load_4x(104).transpose(Image.FLIP_LEFT_RIGHT), 122),    # 5:  4:30 DOWN-RIGHT
        recenter_bbox_x(load_4x(92).transpose(Image.FLIP_LEFT_RIGHT), 122),     # 6:  3:00 RIGHT
        recenter_bbox_x(load_4x(128), 122),                                     # 7:  1:30 UP-RIGHT
    ]
    for f, crawl0 in enumerate(crawl_bases):
        save_slot(86 + f * 6, crawl0)
        for k in range(1, 6):
            dy = -2 if k in (2, 3) else (-1 if k in (1, 4) else 0)
            im = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
            im.alpha_composite(crawl0, (0, dy))
            save_slot(86 + f * 6 + k, im)
        # 30-frame smooth crawl cycle (slots 532..771)
        for k30 in range(30):
            theta = 2.0 * math.pi * k30 / 30.0
            dy = int(round(-1.5 + 1.5 * math.cos(2.0 * theta)))
            dx = int(round(1.0 * math.sin(theta)))
            im = Image.new("RGBA", (W4, H4), (0, 0, 0, 0))
            im.alpha_composite(crawl0, (dx, dy))
            save_slot(532 + f * 30 + k30, im)

    # 8. Down (260..275) and Up (276..291)
    for f in range(8):
        ready = ready_frames[f]
        crawl0 = crawl_bases[f]
        crouch_hi = make_crouch(ready, crawl0, 0.35)
        crouch_lo = make_crouch(ready, crawl0, 0.68)
        save_slot(260 + f * 2 + 0, crouch_hi)
        save_slot(260 + f * 2 + 1, crouch_lo)
        save_slot(276 + f * 2 + 0, crouch_lo)
        save_slot(276 + f * 2 + 1, crouch_hi)

    n1 = len([fn for fn in os.listdir(FRAMES_1X) if fn.endswith(".png")])
    n4 = len([fn for fn in os.listdir(FRAMES_4X) if fn.endswith(".png")])
    print(f"Complete! 1x={n1}/772, 4x={n4}/772")
    build_gdi_shp()


def rgba_to_shp_frame(im1: Image.Image, pal, body_indices, remap_sorted, rgb_cache):
    px = im1.convert("RGBA").load()
    pts = []
    acc_lums = []
    for y in range(H1):
        for x in range(W1):
            r, g, b, a = px[x, y]
            if a > 0:
                is_acc = (r > 115) and (r > g + 40) and (b > g + 20)
                pts.append((x, y, r, g, b, is_acc))
                if is_acc:
                    acc_lums.append(0.299 * r + 0.587 * g + 0.114 * b)
    if not pts:
        return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray())
    x0 = min(p[0] for p in pts)
    x1 = max(p[0] for p in pts) + 1
    y0 = min(p[1] for p in pts)
    y1 = max(p[1] for p in pts) + 1
    w, h = x1 - x0, y1 - y0
    pix = bytearray(w * h)
    lo = min(acc_lums) if acc_lums else 0.0
    hi = max(acc_lums) if acc_lums else 1.0
    span = max(1.0, hi - lo)
    n_rem = len(remap_sorted) - 1

    for x, y, r, g, b, is_acc in pts:
        if is_acc:
            lum = 0.299 * r + 0.587 * g + 0.114 * b
            t = max(0.0, min(1.0, (lum - lo) / span))
            val = remap_sorted[int(round(t * n_rem))]
        else:
            key = (r, g, b)
            val = rgb_cache.get(key)
            if val is None:
                best_i = body_indices[0]
                best_d = 10**9
                for idx in body_indices:
                    pr, pg, pb = pal[idx]
                    d = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
                    if d < best_d:
                        best_d = d
                        best_i = idx
                val = best_i
                rgb_cache[key] = val
        pix[(y - y0) * w + (x - x0)] = val

    return dict(x=x0, y=y0, w=w, h=h, flags=1, color=(0, 0, 0, 0), res=0, pix=pix)


def make_shadow_shp_frame(im1: Image.Image):
    px = im1.convert("RGBA").load()
    pts = []
    foot = -1
    for y in range(H1):
        for x in range(W1):
            r, g, b, a = px[x, y]
            if a > 0 and not is_flash(r, g, b):
                pts.append((x, y))
                if y > foot:
                    foot = y
    if foot < 0:
        return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray())
    sh_pts = []
    for x, y in pts:
        off = int(math.floor(0.4 * (foot - y) + 0.5))
        sx = x + off + 1
        sy = foot + off - 1
        if 0 <= sx < W1 and 0 <= sy < H1:
            sh_pts.append((sx, sy))
    if not sh_pts:
        return dict(x=0, y=0, w=0, h=0, flags=0, color=(0, 0, 0, 0), res=0, pix=bytearray())
    x0 = min(p[0] for p in sh_pts)
    x1 = max(p[0] for p in sh_pts) + 1
    y0 = min(p[1] for p in sh_pts)
    y1 = max(p[1] for p in sh_pts) + 1
    w, h = x1 - x0, y1 - y0
    pix = bytearray(w * h)
    for sx, sy in sh_pts:
        pix[(sy - y0) * w + (sx - x0)] = 1
    return dict(x=x0, y=y0, w=w, h=h, flags=1, color=(0, 0, 0, 0), res=0, pix=pix)


def build_gdi_shp():
    orig_shp = ORIG_SHP
    pal_path = PAL_PATH
    out_shp = SHP_OUT

    W, H, orig_frames = read_shp(orig_shp)
    assert W == W1 and H == H1 and len(orig_frames) == 584, f"Unexpected E1.SHP shape {(W, H, len(orig_frames))}"
    pal = load_pal(pal_path)
    body_indices = [i for i in range(1, 240) if not (16 <= i <= 31)]
    remap_lums = [0.299 * pal[i][0] + 0.587 * pal[i][1] + 0.114 * pal[i][2] for i in range(16, 32)]
    remap_sorted = [i for _, i in sorted(zip(remap_lums, range(16, 32)))]
    rgb_cache = {}

    frames = []
    # 0..291: original body metadata (TC32 provides high-res pixels; update Walk 8..55 rects from 1x frames)
    for slot in range(292):
        if 8 <= slot <= 55:
            im1 = Image.open(os.path.join(FRAMES_1X, f"E1_{slot:03d}.png")).convert("RGBA")
            frames.append(rgba_to_shp_frame(im1, pal, body_indices, remap_sorted, rgb_cache))
        else:
            f_copy = dict(orig_frames[slot])
            f_copy["pix"] = bytearray(orig_frames[slot]["pix"])
            frames.append(f_copy)

    # 292..771: 30-frame run cycle (292..531) + 30-frame crawl cycle (532..771)
    ext1_imgs = []
    for slot in range(292, 772):
        im1 = Image.open(os.path.join(FRAMES_1X, f"E1_{slot:03d}.png")).convert("RGBA")
        ext1_imgs.append(im1)
        frames.append(rgba_to_shp_frame(im1, pal, body_indices, remap_sorted, rgb_cache))

    # 772..1063: shadows for slots 0..291
    for slot in range(292):
        if 8 <= slot <= 55:
            im1 = Image.open(os.path.join(FRAMES_1X, f"E1_{slot:03d}.png")).convert("RGBA")
            frames.append(make_shadow_shp_frame(im1))
        else:
            s_copy = dict(orig_frames[292 + slot])
            s_copy["pix"] = bytearray(orig_frames[292 + slot]["pix"])
            frames.append(s_copy)

    # 1064..1543: shadows for slots 292..771
    for im1 in ext1_imgs:
        frames.append(make_shadow_shp_frame(im1))

    write_shp(out_shp, W1, H1, frames)
    print(f"Wrote {out_shp} ({len(frames)} frames, {W1}x{H1})")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--src")
    ap.add_argument("--out")
    ap.add_argument("--shp-out")
    a = ap.parse_args()
    set_roots(a.src, a.out, a.shp_out)
    main()
