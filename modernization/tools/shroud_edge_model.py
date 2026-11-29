"""Numeric model of the soft shroud edge (docs/shroud_edge_smoothing.md).

Mirrors shroudfx.cpp Build_Tables (separable biweight kernel, radius Rk = clamp(2F, 1, 4)) and
fs_shroud.sc (darkness = smoothstep(c_lo, 0.5, coverage)), and the old model (max over cells of
level * (1 - smoothstep(0, F, distance to the cell square))). Not part of the build.
"""
import numpy as np

F = 0.5
RK = min(max(2 * F, 1.0), 4.0)
SUB = 16  # samples per cell for the model


def cdf(x):
    x = np.clip(x, -1, 1)
    return 0.5 + (15 / 16) * x * (1 - (2 / 3) * x**2 + 0.2 * x**4)


C_LO = float(cdf(-F / RK))


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def new_darkness(grid):
    """grid[y][x] = 1 for hidden cells; returns darkness at SUB x SUB samples per cell."""
    h, w = grid.shape
    pad = 3
    g = np.pad(grid, pad, mode='edge')
    xs = (np.arange(w * SUB) + 0.5) / SUB
    ys = (np.arange(h * SUB) + 0.5) / SUB
    out = np.zeros((h * SUB, w * SUB))
    # separable: weight per cell column / row
    cells = np.arange(-pad, w + pad)
    wx = cdf((cells[None, :] + 1 - xs[:, None]) / RK) - cdf((cells[None, :] - xs[:, None]) / RK)
    cells_y = np.arange(-pad, h + pad)
    wy = cdf((cells_y[None, :] + 1 - ys[:, None]) / RK) - cdf((cells_y[None, :] - ys[:, None]) / RK)
    cov = wy @ g @ wx.T
    return smooth(C_LO, 0.5, cov), cov


def old_darkness(grid):
    h, w = grid.shape
    pad = 3
    g = np.pad(grid, pad, mode='edge')
    xs = (np.arange(w * SUB) + 0.5) / SUB
    ys = (np.arange(h * SUB) + 0.5) / SUB
    out = np.zeros((h * SUB, w * SUB))
    for cy in range(-pad, h + pad):
        for cx in range(-pad, w + pad):
            if g[cy + pad, cx + pad] == 0:
                continue
            ex = np.maximum(np.maximum(cx - xs, xs - (cx + 1)), 0)
            ey = np.maximum(np.maximum(cy - ys, ys - (cy + 1)), 0)
            d = np.sqrt(ex[None, :] ** 2 + ey[:, None] ** 2)
            out = np.maximum(out, 1 - smooth(0, F, d))
    return out


def report(name, grid):
    nd, cov = new_darkness(grid)
    od = old_darkness(grid)
    hidden = np.kron(grid, np.ones((SUB, SUB))) > 0
    lit = ~hidden
    # centre texel of every hidden cell
    h, w = grid.shape
    centre = np.array([[nd[int((y + 0.5) * SUB), int((x + 0.5) * SUB)] for x in range(w)] for y in range(h)])
    hc = centre[grid > 0]
    # leak: lightest point inside hidden cells (not counting the outer pad), and its depth
    dmin = nd[hidden].min() if hidden.any() else 1.0
    # depth into hidden cell where darkness < 0.99: distance to nearest lit sample
    from collections import deque
    ys, xs = np.nonzero(hidden & (nd < 0.99))
    depth = 0.0
    if len(ys):
        ly, lx = np.nonzero(lit)
        if len(ly):
            # brute force nearest lit sample
            for y, x in zip(ys, xs):
                d = np.sqrt(((ly - y) ** 2 + (lx - x) ** 2).min()) / SUB
                depth = max(depth, d)
    # extent of dark into lit cells (darkness > 0.01) from nearest hidden sample
    ys2, xs2 = np.nonzero(lit & (nd > 0.01))
    reach_new = 0.0
    hy, hx = np.nonzero(hidden)
    if len(ys2) and len(hy):
        for y, x in zip(ys2, xs2):
            d = np.sqrt(((hy - y) ** 2 + (hx - x) ** 2).min()) / SUB
            reach_new = max(reach_new, d)
    ys3, xs3 = np.nonzero(lit & (od > 0.01))
    reach_old = 0.0
    if len(ys3) and len(hy):
        for y, x in zip(ys3, xs3):
            d = np.sqrt(((hy - y) ** 2 + (hx - x) ** 2).min()) / SUB
            reach_old = max(reach_old, d)
    # fully lit-cell centres: lightest darkness at lit cell centres next to hidden cells
    lc = centre[grid == 0]
    print(f"{name:34s} hidden-centre min dark {hc.min() if len(hc) else float('nan'):.3f}  "
          f"lightest hidden sample {dmin:.3f} (depth into hidden cell <= {depth:.2f} cell)  "
          f"dark reach into lit: new {reach_new:.2f} old {reach_old:.2f}  lit-centre max dark {lc.max() if len(lc) else float('nan'):.3f}")


if __name__ == "__main__":
    print(f"F={F} Rk={RK} c_lo={C_LO:.4f}")
    n = 12
    g = np.zeros((n, n)); g[:, :n // 2] = 1
    report("straight axis edge", g)
    g = np.zeros((n, n))
    for y in range(n):
        for x in range(n):
            g[y, x] = 1 if (x + y) < n else 0
    report("45 degree staircase (screen-flat)", g)
    g = np.zeros((n, n)); g[:n // 2, :n // 2] = 1
    report("convex corner of hidden region", g)
    g = np.ones((n, n)); g[:n // 2, :n // 2] = 0
    report("concave corner (lit quadrant)", g)
    g = np.zeros((n, n)); g[n // 2, n // 2] = 1
    report("single hidden cell", g)
    g = np.ones((n, n)); g[n // 2, n // 2] = 0
    report("single lit cell", g)
    g = np.ones((n, n)); g[n // 2, :] = 0
    report("1-wide lit corridor", g)
    g = np.ones((n, n)); g[n // 2 - 1:n // 2 + 1, :] = 0
    report("2-wide lit corridor", g)
    # a lit disc radius 5
    yy, xx = np.mgrid[0:24, 0:24]
    g = (((xx - 11.5) ** 2 + (yy - 11.5) ** 2) > 5.2 ** 2).astype(float)
    report("lit disc, radius ~5 (staircase)", g)
    # contour ripple along a long 45 degree staircase (edge-replicated), centre part only
    N = 40
    g = np.zeros((N, N))
    for y in range(N):
        for x in range(N):
            g[y, x] = 1 if (x + y) < N else 0
    nd, cov = new_darkness(g)
    od = old_darkness(g)
    def ripple(d, label, level):
        pts = []
        for yi in range(12 * SUB, 28 * SUB):
            row = d[yi]
            for xi in range(1, row.shape[0]):
                if (row[xi - 1] - level) * (row[xi] - level) < 0:
                    x = (xi + 0.5) / SUB; y = (yi + 0.5) / SUB
                    if 12 < x < 28:
                        pts.append((x + y - N) / np.sqrt(2))
        pts = np.array(pts)
        print(f"{label}: darkness {level} contour offset from the cell-edge diagonal: min {pts.min():+.3f} max {pts.max():+.3f} cells, peak-to-peak {pts.max()-pts.min():.3f}")
    for lv in (0.25, 0.5, 0.75):
        ripple(od, "old", lv)
        ripple(nd, "new", lv)
    # lit disc area shrink
    yy, xx = np.mgrid[0:40, 0:40]
    for R in (3.0, 5.0, 8.0):
        g = (((xx - 19.5) ** 2 + (yy - 19.5) ** 2) > R ** 2).astype(float)
        lit_cells = (g == 0).sum()
        nd, _ = new_darkness(g); od = old_darkness(g)
        a_new = (nd < 0.5).sum() / SUB**2; a_old = (od < 0.5).sum() / SUB**2
        print(f"lit disc R={R}: lit cells {lit_cells}, area with darkness<0.5: new {a_new:.1f} old {a_old:.1f}; fully clear (<0.02): new {(nd<0.02).sum()/SUB**2:.1f} old {(od<0.02).sum()/SUB**2:.1f}")
