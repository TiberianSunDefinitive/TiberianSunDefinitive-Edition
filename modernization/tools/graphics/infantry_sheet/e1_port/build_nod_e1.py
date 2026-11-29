"""Port of modernization/assets/nod_light_infantry/build_nod_e1.py (this machine).

usage: py -I build_nod_e1.py [--gdi <GDI frames root with frames4x/>] [--gdi-shp <E1GDI.SHP>] [--out <output root>]

Changes from the original: paths are arguments; the default output is
infantry_sheet/out/_e1_port/nod instead of the asset folder. The pixel rules are unchanged.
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
import shutil
from PIL import Image

GDI_COMPLETE = (_SUN_DEV + '/modernization/assets/gdi_light_infantry/integrated/truecolour_complete')
GDI_SHP = (_SUN_DEV + '/modernization/assets/gdi_light_infantry/integrated/E1GDI.SHP')
NOD_ROOT = (_SUN_DEV + '/modernization/tools/graphics/infantry_sheet/out/_e1_port/nod')
NOD_FRAMES_1X = os.path.join(NOD_ROOT, "frames")
NOD_FRAMES_4X = os.path.join(NOD_ROOT, "frames4x")

W1, H1 = 61, 61
W4, H4 = 244, 244


def is_accent(r, g, b):
    return r > 115 and r > g + 40 and b > g + 20


def is_visor(r, g, b):
    return g > r + 25 and b > r + 25


def is_flash(r, g, b):
    return r > 180 and g > 100 and b < 150 and r > b + 80


def is_blood(r, g, b):
    return r > 110 and r > g * 2 + 20 and r > b * 2 + 20


def paint_px(px, x: int, y: int, col):
    if 0 <= x < W4 and 0 <= y < H4:
        px[x, y] = col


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


def transform_to_nod(im4: Image.Image, slot: int) -> Image.Image:
    out = im4.copy()
    px = out.load()
    bbox = out.getbbox()
    if not bbox:
        return out
    x0, y0, x1, y1 = bbox
    h = y1 - y0
    is_die = (134 <= slot <= 163)
    is_prone = (86 <= slot <= 133) or (212 <= slot <= 259) or (532 <= slot <= 771)

    visor_pts = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            if is_visor(r, g, b):
                visor_pts.append((x, y))
                # Temporary dark mask base; sculpted into recessed T-visor below (Die keeps simple amber)
                px[x, y] = (46, 38, 38, 255) if not is_die else (245, 130, 22, 255)
            elif is_accent(r, g, b) or is_flash(r, g, b) or is_blood(r, g, b):
                continue
            else:
                # Warm gunmetal/charcoal armor from concept art
                if r < 35 and g < 35 and b < 35:
                    px[x, y] = (max(0, r - 4), max(0, g - 4), max(0, b - 4), 255)
                else:
                    nr = int(min(255, r * 0.58 + 10))
                    ng = int(min(255, g * 0.48 + 6))
                    nb = int(min(255, b * 0.54 + 8))
                    px[x, y] = (nr, ng, nb, 255)

    if is_die:
        return out

    # Facing hint within 8-dir cycle if applicable (helps shape side vs front jaw/profile)
    # Facing order: 0=UP, 1=UL, 2=LEFT, 3=DL, 4=DOWN, 5=DR, 6=RIGHT, 7=UR
    facing = None
    if 0 <= slot <= 7:
        facing = slot
    elif 8 <= slot <= 55:
        facing = (slot - 8) // 6
    elif 56 <= slot <= 70:
        facing = 2
    elif 71 <= slot <= 84:
        facing = 6
    elif 86 <= slot <= 133:
        facing = (slot - 86) // 6
    elif 164 <= slot <= 211:
        facing = (slot - 164) // 6
    elif 212 <= slot <= 259:
        facing = (slot - 212) // 6
    elif 260 <= slot <= 275:
        facing = (slot - 260) // 2
    elif 276 <= slot <= 291:
        facing = (slot - 276) // 2
    elif 292 <= slot <= 531:
        facing = (slot - 292) // 30
    elif 532 <= slot <= 771:
        facing = (slot - 532) // 30

    # Locate exact helmet crown (ignoring thin 3px rifle barrels or top muzzle flashes!)
    body_cx = (x0 + x1) // 2
    head_top = None
    head_cx = body_cx
    if not is_prone:
        for y in range(y0, min(y1, y0 + 60)):
            xs = [x for x in range(x0, x1) if px[x, y][3] > 0 and not is_flash(*px[x, y][:3]) and not is_accent(*px[x, y][:3])]
            if not xs:
                continue
            runs = []
            s = e = xs[0]
            for x in xs[1:]:
                if x <= e + 1:
                    e = x
                else:
                    runs.append((s, e))
                    s = e = x
            runs.append((s, e))
            valid = [(rs, re) for rs, re in runs if (re - rs + 1) >= 11 and abs((rs + re) // 2 - body_cx) <= 18]
            if valid:
                best = max(valid, key=lambda r: r[1] - r[0])
                head_top = y
                head_cx = (best[0] + best[1]) // 2
                break
    elif visor_pts:
        head_cx = (min(x for x, _ in visor_pts) + max(x for x, _ in visor_pts)) // 2
        head_top = max(y0, min(y for _, y in visor_pts) - 8)

    # Standing/crouching away-facings (0, 1, 7) never render a front visor; prone f=1,7 keep side profile slit if visible
    hide_visor = (facing == 0) or (not is_prone and facing in (1, 7))
    if visor_pts and not hide_visor:
        vx0 = min(x for x, _ in visor_pts)
        vx1 = max(x for x, _ in visor_pts)
        vy0 = min(y for _, y in visor_pts)
        vy1 = max(y for _, y in visor_pts)
        vcx = (vx0 + vx1) // 2
        vw = vx1 - vx0 + 1
        vh = vy1 - vy0 + 1
        visor_set = set(visor_pts)
        if head_top is not None:
            head_cx = vcx if facing in (3, 4, 5) else head_cx

        # 1. Sculpt recessed dark mandible jaw mask below & around the former GDI oval visor
        jaw_top = max(y0 + 3, vy0)
        jaw_bot = min(y1 - 2, vy1 + 5)
        for y in range(jaw_top, jaw_bot + 1):
            t_y = (y - jaw_top) / max(1, jaw_bot - jaw_top)
            half_w = max(2, int(round((vw * 0.56) * (1.0 - 0.52 * max(0.0, t_y - 0.45)))))
            shift_x = -1 if facing in (2, 3) else (1 if facing in (5, 6) else 0)
            for x in range(vcx + shift_x - half_w, vcx + shift_x + half_w + 1):
                if 0 <= x < W4 and px[x, y][3] > 0 and not is_accent(*px[x, y][:3]):
                    if y == jaw_bot or abs(x - (vcx + shift_x)) == half_w:
                        px[x, y] = (16, 13, 13, 255)
                    elif t_y >= 0.80 and abs(x - (vcx + shift_x)) <= 1:
                        px[x, y] = (72, 64, 62, 255)
                    elif t_y > 0.52 and abs(x - (vcx + shift_x)) >= 2:
                        px[x, y] = (58, 49, 47, 255)
                    else:
                        px[x, y] = (32, 26, 26, 255)

        # 2. Carve glowing amber-orange T/Y visor + twin cheek vent slits
        is_side = (facing in (2, 6)) or (vw <= 7)
        if is_side:
            dir_s = -1 if facing in (1, 2) else 1
            eye_y = vy0 + max(1, vh // 3)
            for dx in range(-2, 4):
                ex = vcx + dx * dir_s
                ey = eye_y + (1 if dx <= 0 else 0)
                if 0 <= ex < W4 and 0 <= ey < H4 and px[ex, ey][3] > 0:
                    px[ex, ey] = (255, 208, 56, 255) if 0 <= dx <= 2 else (235, 102, 18, 255)
                    if ey + 1 < H4 and dx >= 0 and px[ex, ey + 1][3] > 0:
                        px[ex, ey + 1] = (240, 122, 20, 255)
            vx_side = vcx - dir_s
            paint_px(px, vx_side, eye_y + 3, (220, 74, 18, 255))
        else:
            stem_cx = vcx + (-1 if facing == 3 else (1 if facing == 5 else 0))
            eye_top = vy0 + 1
            wing_half = max(3, vw // 2)
            for x in range(vx0, vx1 + 1):
                dist = abs(x - stem_cx)
                local_top = eye_top + (1 if dist <= 1 else 0)
                local_bot = local_top + (2 if dist >= 2 else 1)
                for y in range(local_top, min(vy1 + 1, local_bot + 1)):
                    if (x, y) in visor_set or (abs(x - stem_cx) <= wing_half and px[x, y][3] > 0):
                        is_core = (y == local_top) or (dist in (2, 3))
                        px[x, y] = (255, 215, 64, 255) if is_core else (238, 106, 18, 255)
            stem_bot = min(y1 - 3, vy1 + 3)
            for y in range(eye_top + 1, stem_bot + 1):
                for dx in ((-1, 0, 1) if y < vy1 else (0,)):
                    nx = stem_cx + dx
                    if 0 <= nx < W4 and px[nx, y][3] > 0:
                        px[nx, y] = (255, 200, 52, 255) if dx == 0 else (228, 92, 16, 255)
            if facing == 4:
                for sx in (stem_cx - 4, stem_cx + 4):
                    for dy in (0, 1):
                        if 0 <= sx < W4 and vy1 + 1 + dy < H4 and px[sx, vy1 + 1 + dy][3] > 0:
                            px[sx, vy1 + 1 + dy] = (222, 78, 18, 255)
            elif facing in (3, 5):
                sx = stem_cx + (3 if facing == 3 else -3)
                for dy in (0, 1):
                    if 0 <= sx < W4 and vy1 + 1 + dy < H4 and px[sx, vy1 + 1 + dy][3] > 0:
                        px[sx, vy1 + 1 + dy] = (222, 78, 18, 255)

        # 3. Overhanging dark brow ridge bar + upper crease highlight right above faceplate
        brow_ridge_y = max(y0 + 1, vy0 - 2)
        for x in range(max(x0, vx0 - 2), min(x1, vx1 + 3)):
            if px[x, brow_ridge_y][3] > 0 and not is_accent(*px[x, brow_ridge_y][:3]):
                px[x, brow_ridge_y] = (96, 84, 80, 255)
            if brow_ridge_y + 1 < H4 and px[x, brow_ridge_y + 1][3] > 0 and not is_accent(*px[x, brow_ridge_y + 1][:3]):
                px[x, brow_ridge_y + 1] = (20, 16, 16, 255)
        if facing in (3, 4, 5):
            for x in range(vcx - 1, vcx + 2):
                paint_px(px, x, brow_ridge_y + 2, (22, 17, 17, 255))

        brim_y0 = max(y0 + 2, vy0 - 1)
        brim_y1 = min(y1 - 1, vy1 + 3)
    elif head_top is not None:
        # Back-facing or away-facing frames (f=0, f=1, f=7): zero visor + flare ONLY on true head dome!
        for y in range(head_top, head_top + 24):
            for x in range(x0, x1):
                if (x, y) in set(visor_pts):
                    px[x, y] = (54, 46, 44, 255)
        brim_y0 = head_top + 8
        brim_y1 = head_top + 17
    else:
        brim_y0, brim_y1 = 0, -1

    # 4. Smooth curved Stahlhelm skirt flare (ONLY around head_cx contiguous dome, never rifle barrels!)
    if brim_y1 >= brim_y0 and head_top is not None:
        span = max(1, brim_y1 - brim_y0)
        mid_row = brim_y0 + span // 2
        for y in range(brim_y0, brim_y1 + 1):
            # Find contiguous opaque run covering head_cx within +-13px
            xs = [x for x in range(max(0, head_cx - 13), min(W4, head_cx + 14))
                  if px[x, y][3] > 0 and not is_flash(*px[x, y][:3])]
            if not xs:
                continue
            runs = []
            s = e = xs[0]
            for x in xs[1:]:
                if x <= e + 1:
                    e = x
                else:
                    runs.append((s, e))
                    s = e = x
            runs.append((s, e))
            head_runs = [(rs, re) for rs, re in runs if rs <= head_cx <= re and (re - rs + 1) >= 10]
            if not head_runs:
                continue
            lx, rx = head_runs[0]
            flare = 2 if (brim_y0 + 1 <= y <= brim_y1 - 1) else 1
            for k in range(1, flare + 1):
                if y == brim_y1 or k == flare:
                    col = (16, 13, 13, 255)
                else:
                    col = (72, 60, 58, 255) if y <= mid_row else (52, 44, 42, 255)
                if 0 <= lx - k < W4 and px[lx - k, y][3] == 0:
                    px[lx - k, y] = col
                if 0 <= rx + k < W4 and px[rx + k, y][3] == 0:
                    px[rx + k, y] = col
        # Side helmet crimson-orange ear stud rivet on front/3-4/side views
        if facing in (2, 3, 5, 6):
            riv_y = brim_y1 - 2
            xs = [x for x in range(max(0, head_cx - 14), min(W4, head_cx + 15)) if px[x, riv_y][3] > 0]
            if xs:
                rx_edge = max(xs) - 2 if facing in (2, 3) else min(xs) + 2
                paint_px(px, rx_edge, riv_y, (220, 60, 24, 255))
                paint_px(px, rx_edge, riv_y + 1, (168, 38, 18, 255))
        if hide_visor:
            nape_y = brim_y1 + 1
            xs = [x for x in range(max(0, head_cx - 12), min(W4, head_cx + 13)) if px[x, nape_y][3] > 0]
            for x in xs[1:-1]:
                if not is_accent(*px[x, nape_y][:3]):
                    px[x, nape_y] = (22, 17, 17, 255)

    # 5. Clean shin greave house-colour accent plates (front/side/3-4 standing shins only)
    if not is_prone and h >= 40 and facing not in (0, 1, 7):
        shin_y0 = y0 + int(h * 0.73)
        shin_y1 = y0 + int(h * 0.85)
        for y in range(shin_y0, shin_y1):
            xs = [x for x in range(x0, x1) if px[x, y][3] > 0 and px[x, y][0] > 38 and not is_accent(*px[x, y][:3])]
            if not xs:
                continue
            runs = []
            s = e = xs[0]
            for x in xs[1:]:
                if x <= e + 2:
                    e = x
                else:
                    runs.append((s, e))
                    s = e = x
            runs.append((s, e))
            for rs, re in runs:
                if re - rs >= 5:
                    mx = (rs + re) // 2
                    for px_x in (mx, mx + 1):
                        if px[px_x, y][3] > 0 and not is_accent(*px[px_x, y][:3]):
                            px[px_x, y] = (196, 46, 138, 255) if (y - shin_y0) < (shin_y1 - shin_y0) // 2 else (158, 34, 112, 255)

    return out


def main():
    src_4x = os.path.join(GDI_COMPLETE, "frames4x")
    for slot in range(772):
        im4 = Image.open(os.path.join(src_4x, f"E1_{slot:03d}_4x.png")).convert("RGBA")
        nod4 = transform_to_nod(im4, slot)
        nod1 = downsample_4x_to_1x(nod4)
        nod4.save(os.path.join(NOD_FRAMES_4X, f"E1_{slot:03d}_4x.png"))
        nod1.save(os.path.join(NOD_FRAMES_1X, f"E1_{slot:03d}.png"))

    shutil.copy2(GDI_SHP, os.path.join(NOD_ROOT, "E1NOD.SHP"))
    print("Generated 772 Nod E1 frames (1x & 4x) and E1NOD.SHP (1544 frames)")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--gdi", default=GDI_COMPLETE)
    ap.add_argument("--gdi-shp", default=GDI_SHP)
    ap.add_argument("--out", default=NOD_ROOT)
    a = ap.parse_args()
    GDI_COMPLETE, GDI_SHP, NOD_ROOT = a.gdi, a.gdi_shp, a.out
    NOD_FRAMES_1X = os.path.join(NOD_ROOT, "frames")
    NOD_FRAMES_4X = os.path.join(NOD_ROOT, "frames4x")
    os.makedirs(NOD_FRAMES_1X, exist_ok=True)
    os.makedirs(NOD_FRAMES_4X, exist_ok=True)
    main()
