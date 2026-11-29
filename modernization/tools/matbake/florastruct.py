# Flora structure from a sprite's silhouette: the same algorithm as code/florastruct.h (Flora_Analyse). Keep them equal.
# Used by matbake.py to shape the baked normals and ambient occlusion of trees and other plants, and by flora_report.py.
import numpy as np

MIN_ROWS = 8
TRUNK_FROM, TRUNK_TO = 0.05, 0.22
CROWN_WIDTH, CROWN_MARGIN = 2.2, 6
BARE_SPLIT = 0.45
BUSH_SHARE = 0.60
BUSH_MIN_WIDTH = 12


def analyse(opaque):
    """opaque: bool array h x w (top row first). Returns dict(valid, base, crown, top, axis, trunk_half, crown_half, bare)
    with heights in rows above the image bottom, as Flora_Analyse."""
    h, w = opaque.shape
    out = dict(valid=False, base=0, crown=0, top=0, axis=0, trunk_half=0, crown_half=0, bare=False, rows=(0, 0))
    count = opaque.sum(axis=1).astype(int)
    ys = np.flatnonzero(count)
    if ys.size == 0:
        return out
    highest, lowest = int(ys[0]), int(ys[-1])
    widest = int(count.max())
    rows = lowest - highest + 1
    out['base'] = h - 1 - lowest
    out['top'] = h - highest
    out['rows'] = (highest, lowest)
    if rows < MIN_ROWS:
        out['crown'] = out['base']
        return out

    def minx(y):
        return int(np.flatnonzero(opaque[y])[0])

    def maxx(y):
        return int(np.flatnonzero(opaque[y])[-1])

    ref_lo = lowest - max(2, int(rows * TRUNK_TO + 0.5))
    ref_hi = lowest - max(1, int(rows * TRUNK_FROM + 0.5))
    widths, axis_sum, axis_n = [], 0, 0
    for y in range(max(ref_lo, highest), ref_hi + 1):
        if count[y] > 0:
            widths.append(int(count[y]))
            xs = np.flatnonzero(opaque[y])
            axis_sum += int(xs.sum())
            axis_n += len(xs)
    if not widths:
        widths = [max(int(count[lowest]), 2)]
        axis_sum, axis_n = (minx(lowest) + maxx(lowest)) // 2, 1
    widths.sort()
    trunk_w = max(widths[len(widths) // 2], 2)
    axis = axis_sum // axis_n
    out['axis'] = axis
    out['trunk_half'] = max(1, trunk_w // 2)
    limit = max(int(CROWN_WIDTH * trunk_w + 0.5), trunk_w + CROWN_MARGIN)
    crown_row = -1
    if widest >= BUSH_MIN_WIDTH and count[lowest] > BUSH_SHARE * widest:
        crown_row = lowest
    else:
        for y in range(ref_hi, highest, -1):
            if count[y] > limit and count[y - 1] > limit:
                crown_row = y
                while crown_row + 1 <= lowest and count[crown_row + 1] > limit:
                    crown_row += 1
                break
    if crown_row < 0:
        out['bare'] = True
        crown_row = min(max(lowest - int(rows * BARE_SPLIT + 0.5), highest), lowest)
    out['crown'] = h - 1 - crown_row
    reach = 1
    for y in range(highest, crown_row + 1):
        if count[y] > 0:
            reach = max(reach, axis - minx(y), maxx(y) - axis)
    out['crown_half'] = reach
    out['valid'] = True
    return out
