"""Cut a generated sheet back into 4x key frames.

usage: py -I cut_sheet.py <UNIT> <generated image> [part] [--anchor base|original] [--no-accent-snap]
  part defaults to the number in the file name (..part3..). Reads inputs/<IMAGE>/grid.json and writes
  out/<IMAGE>/keys/<slot>_4x.png (RGBA, canvas x 4, hard alpha), <slot>_accent.png (the house-colour mask)
  and keys.json (per cell: where it came from, the foot shift, warnings).

Per cell: the background is keyed out against the colour measured on the cell's border, holes are
filled, pieces whose centre lies outside the cell are dropped (no bleeding from neighbours), and the
figure is re-registered by its foot anchor (lowest row, mean x of the bottom 1.5 game pixels) onto
the foot of the base frame in that cell (or of the unit's original frame with --anchor original),
then box-filtered to 4x the native frame size, as build_shp.py did at 1x. Upright rows (ready, walk,
fireup, special, fly, hover, firefly) use each figure's own foot. Lying and falling rows (crawl,
fireprone, deaths, tumble) use the sheet's shift instead, the median foot shift of the part's upright
cells, because the lowest point of a lying body is not stable; their own foot shift is kept in
keys.json and a warning names a cell where it differs from the sheet's by more than 2.5 game pixels.
"""
import argparse
import json
import os
import re
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import infantry_lib as L  # noqa: E402

MAX_SHIFT = 2.5  # game pixels; a larger foot difference is taken as a pose change, not a misplaced figure
ACCENT_HUE = 322.0  # hue of the light infantry's accent ramp, degrees


def snap_accent(arr):
    """Pull magenta-ish pixels that miss the importer's strict accent rule onto the pink ramp."""
    rgb = arr[..., :3].astype(float) / 255.0
    mx, mn = rgb.max(2), rgb.min(2)
    v = mx
    s = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    d = np.maximum(mx - mn, 1e-6)
    h = np.where(mx == r, ((g - b) / d) % 6, np.where(mx == g, (b - r) / d + 2, (r - g) / d + 4)) * 60.0
    near = (np.abs(((h - ACCENT_HUE) + 180) % 360 - 180) < 28) & (s > 0.35) & (v > 0.38) & (arr[..., 3] > 0)
    _, acc, _ = L.classes(arr)
    fix = near & ~acc
    if fix.any():
        ramp = L.pink_ramp().astype(float)
        rl = (0.299 * ramp[:, 0] + 0.587 * ramp[:, 1] + 0.114 * ramp[:, 2])
        lum = 0.299 * arr[..., 0] + 0.587 * arr[..., 1] + 0.114 * arr[..., 2]
        idx = np.abs(lum[fix][:, None] - rl[None, :]).argmin(1)
        arr[fix, :3] = ramp[idx].astype(np.uint8)
    return int(fix.sum())


# Rows whose foot anchor is the feet of an upright figure. In the other rows (prone, crawling, dying,
# tumbling) the "foot" is the lowest point of a lying body, a dangling limb or a blood drop, and it can
# jump by 2 game pixels or more between two cuts of the same figure (independent check: die2 col 6 and
# fireprone col 3 of E3 after a 1200-wide round trip and a slight blur). Those rows are placed by the
# sheet's own shift (the median foot shift of the upright cells of the part, or of all its cells).
UPRIGHT_ROWS = ("ready", "walk", "fireup", "special", "fly", "hover", "firefly")


def upright(row):
    return row.split("_k")[0] in UPRIGHT_ROWS


def cut_cell(gen, cell, gx, gy, bg_global, ppg_x, ppg_y, target, W4, H4, forced=None):
    """-> (rgba 4x canvas or None, info dict).

    forced: (dx, dy) in 4x texels; place the figure by this shift instead of by its own foot."""
    Hg, Wg = gen.shape[:2]
    cx0, cy0 = cell["x"] * gx, cell["y"] * gy
    cw, ch = cell["w"] * gx, cell["h"] * gy
    m = 0.12
    rx0, ry0 = int(max(0, cx0 - m * cw)), int(max(0, cy0 - m * ch))
    rx1, ry1 = int(min(Wg, cx0 + cw * (1 + m))), int(min(Hg, cy0 + ch * (1 + m)))
    reg = gen[ry0:ry1, rx0:rx1].astype(int)
    ring = np.concatenate([reg[:3].reshape(-1, 3), reg[-3:].reshape(-1, 3), reg[:, :3].reshape(-1, 3), reg[:, -3:].reshape(-1, 3)])
    bg = np.median(ring, 0)
    if np.abs(bg - bg_global).sum() > 60:
        bg = bg_global
    d = np.abs(reg - bg).sum(2)
    ring_d = np.abs(ring - bg).sum(1)
    T = max(28.0, 4.0 * float(np.median(ring_d)))
    lm = 0.3 * reg[..., 0] + 0.59 * reg[..., 1] + 0.11 * reg[..., 2]
    fg = (d > T) | (lm < 17)
    fg = L.closing(fg, 1)
    fg = L.fill_holes(fg)
    lab, n = L.label(fg)
    keep = np.zeros_like(fg)
    min_area = max(12, int(0.0004 * cw * ch))
    tol_x, tol_y = 0.04 * cw, 0.04 * ch
    pieces = 0
    for k in range(1, n + 1):
        ys, xs = np.nonzero(lab == k)
        if len(ys) < min_area:
            continue
        mx, my = xs.mean() + rx0, ys.mean() + ry0
        if cx0 - tol_x <= mx <= cx0 + cw + tol_x and cy0 - tol_y <= my <= cy0 + ch + tol_y:
            keep |= lab == k
            pieces += 1
    info = dict(pieces=pieces, bg=[int(v) for v in bg], threshold=round(T, 1))
    if not keep.any():
        info["warning"] = "empty cell"
        return None, info
    ys, xs = np.nonzero(keep)
    edge = (ys.min() == 0 and ry0 > 0) or (xs.min() == 0 and rx0 > 0) or ys.max() == keep.shape[0] - 1 or xs.max() == keep.shape[1] - 1
    if edge:
        info["warning"] = "figure touches the cut margin (possible bleed or a figure drawn too large)"
    rgba = np.zeros(reg.shape[:2] + (4,), np.uint8)
    rgba[..., :3] = reg.clip(0, 255)
    rgba[..., 3] = np.where(keep, 255, 0)
    # where the grid says the foot should be in this cell (generated coordinates)
    ex = cx0 - rx0 + (target[0] / 4.0 - cell["crop_x"]) * ppg_x
    ey = cy0 - ry0 + (target[1] / 4.0 - cell["crop_y"]) * ppg_y
    sx, sy = ppg_x / 4.0, ppg_y / 4.0
    pad = int(max(W4 * sx, H4 * sy)) + 4
    big = np.zeros((rgba.shape[0] + 2 * pad, rgba.shape[1] + 2 * pad, 4), np.uint8)
    big[pad:pad + rgba.shape[0], pad:pad + rgba.shape[1]] = rgba
    src = Image.fromarray(big, "RGBA")

    def resample(fx, fy):
        left = fx + pad - target[0] * sx
        top = fy + pad - target[1] * sy
        out = np.array(src.resize((W4, H4), Image.BOX, box=(left, top, left + W4 * sx, top + H4 * sy)))
        a = out[..., 3] >= 128
        out[..., 3] = np.where(a, 255, 0)
        out[~a, :3] = 0
        return out

    # place by the grid, measure the foot at 4x with the same rule as the base frame, then move by the difference
    out = resample(ex, ey)
    f = L.foot_anchor(out, 4)
    if f is None:
        info["warning"] = "nothing left after resampling"
        return None, info
    dx, dy = f[0] - target[0], f[1] - target[1]
    info["foot_shift_game_px"] = [round(dx / 4.0, 2), round(dy / 4.0, 2)]
    if forced is not None:
        info["foot_shift_own_game_px"] = info["foot_shift_game_px"]
        info["foot_shift_game_px"] = [round(forced[0] / 4.0, 2), round(forced[1] / 4.0, 2)]
        info["placed_by"] = "sheet shift (lying or falling pose)"
        if abs(dx - forced[0]) > MAX_SHIFT * 4 or abs(dy - forced[1]) > MAX_SHIFT * 4:
            info["warning"] = ("lowest point %.1f, %.1f game px from where the sheet shift puts it; placed by the "
                               "sheet shift, check the pose by eye" % ((dx - forced[0]) / 4.0, (dy - forced[1]) / 4.0))
        return resample(ex + forced[0] * sx, ey + forced[1] * sy), info
    info["placed_by"] = "own foot" if abs(dx) <= MAX_SHIFT * 4 and abs(dy) <= MAX_SHIFT * 4 else "grid"
    if abs(dx) > MAX_SHIFT * 4 or abs(dy) > MAX_SHIFT * 4:
        info["warning"] = "foot found far from the grid position (%.1f, %.1f game px); grid position used" % (dx / 4.0, dy / 4.0)
    elif abs(dx) > 0.01 or abs(dy) > 0.01:
        out = resample(ex + dx * sx, ey + dy * sy)
    return out, info


def main():
    ap = argparse.ArgumentParser(usage="py -I cut_sheet.py <UNIT> <generated image> [part] [--anchor base|original] [--no-accent-snap]")
    ap.add_argument("unit")
    ap.add_argument("image")
    ap.add_argument("part", nargs="?", type=int)
    ap.add_argument("--anchor", choices=("base", "original"), default="base")
    ap.add_argument("--no-accent-snap", action="store_true")
    a = ap.parse_args()
    info = L.unit_info(a.unit)
    gdir = L.TOOL + "/inputs/" + info["image"]
    grid = json.load(open(gdir + "/grid.json"))
    part = a.part
    if part is None:
        m = re.search(r"part(\d+)", os.path.basename(a.image), re.I)
        if not m:
            if len(grid["parts"]) == 1:
                part = 1
            else:
                raise SystemExit("give the part number (the file name has no 'partN')")
        else:
            part = int(m.group(1))
    P = grid["parts"][part - 1]
    gen = np.array(Image.open(a.image).convert("RGB"))
    Hg, Wg = gen.shape[:2]
    gx, gy = Wg / float(P["size"][0]), Hg / float(P["size"][1])
    warn = []
    if abs(gx / gy - 1) > 0.03:
        warn.append("aspect ratio changed: %.3f x vs %.3f y; cells are cut by the stretched grid" % (gx, gy))
    near = np.abs(gen.astype(int) - np.array(grid["bg"])).sum(2) < 60
    bg_global = np.median(gen[near], 0) if near.any() else np.array(grid["bg"], float)
    W, H = grid["canvas"]
    W4, H4 = W * 4, H * 4
    k = grid["px_per_game_px"]
    ppg_x, ppg_y = k * gx, k * gy
    crop = grid["crop_1x"]
    out_dir = L.OUT + "/" + info["image"] + "/keys"
    os.makedirs(out_dir, exist_ok=True)
    kj_path = out_dir + "/keys.json"
    kj = json.load(open(kj_path)) if os.path.exists(kj_path) else {}
    done = 0
    plan = []
    for cell in P["cells"]:
        row = grid["rows"][cell["row_index"]]
        pose_from_original = row["standin"] != row["row"].split("_k")[0] or "_k" in row["row"] or row["row"] == "special"
        use_orig = (a.anchor == "original" or pose_from_original) and cell["foot_original_1x"]
        if use_orig:
            target = (cell["foot_original_1x"][0] * 4, cell["foot_original_1x"][1] * 4)
        else:
            target = tuple(cell["foot_base_4x"])
        c2 = dict(cell, crop_x=crop["x"], crop_y=crop["y"], size=crop["size"])
        plan.append((cell, use_orig, target, c2))
    # pass 1: every cell by its own foot; the sheet's shift is the median over the upright cells
    # (over all cells when the part has no upright row), leaving out cells whose foot was not found
    first = {}
    for cell, use_orig, target, c2 in plan:
        first[cell["slot"]] = cut_cell(gen, c2, gx, gy, bg_global, ppg_x, ppg_y, target, W4, H4)
    def shifts(only_upright):
        return [first[c["slot"]][1]["foot_shift_game_px"] for c, _, _, _ in plan
                if "foot_shift_game_px" in first[c["slot"]][1] and "warning" not in first[c["slot"]][1]
                and (upright(c["row"]) or not only_upright)]
    sh = shifts(True) or shifts(False)
    sheet = (float(np.median([v[0] for v in sh])) * 4, float(np.median([v[1] for v in sh])) * 4) if sh else (0.0, 0.0)
    print("%s part %d: sheet shift %.2f, %.2f game px (median foot shift of %d cells)" %
          (info["image"], part, sheet[0] / 4.0, sheet[1] / 4.0, len(sh)))
    for cell, use_orig, target, c2 in plan:
        if upright(cell["row"]):
            arr, ci = first[cell["slot"]]
        else:
            arr, ci = cut_cell(gen, c2, gx, gy, bg_global, ppg_x, ppg_y, target, W4, H4, forced=sheet)
        rec = dict(row=cell["row"], col=cell["col"], part=part, source=os.path.abspath(a.image).replace("\\", "/"),
                   anchor="original" if use_orig else "base", **ci)
        if arr is not None:
            rec["accent_snapped"] = 0 if a.no_accent_snap else snap_accent(arr)
            _, acc, _ = L.classes(arr)
            rec["accent_px"] = int(acc.sum())
            rec["px"] = int((arr[..., 3] > 0).sum())
            L.save_png(arr, "%s/%03d_4x.png" % (out_dir, cell["slot"]))
            Image.fromarray(np.where(acc, 255, 0).astype(np.uint8), "L").save("%s/%03d_accent.png" % (out_dir, cell["slot"]))
            done += 1
        kj[str(cell["slot"])] = rec
        if "warning" in ci:
            warn.append("slot %d (%s col %d): %s" % (cell["slot"], cell["row"], cell["col"], ci["warning"]))
    json.dump(dict(sorted(kj.items(), key=lambda kv: int(kv[0]))), open(kj_path, "w"), indent=1)
    print("%s part %d: %d of %d cells cut into %s (generated %dx%d, grid %dx%d)" %
          (info["image"], part, done, len(P["cells"]), out_dir, Wg, Hg, P["size"][0], P["size"][1]))
    for w in warn:
        print("  warning: " + w)


if __name__ == "__main__":
    main()
