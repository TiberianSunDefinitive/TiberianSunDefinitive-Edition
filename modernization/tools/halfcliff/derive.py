"""Derive a lower cliff set from the stock cliff set (lane halfcliff-3200, function prototype).

Run:  py -I derive.py <TEMPERATE|SNOW> <out folder> [levels, default 2] [method, default croptop] [stem, default HCliff]

Reads the forty stock cliff tiles (the theatre's [General] CliffSet, with lettered alternates) from the game's
archives (read only) and writes <stem>NN.<TEM|SNO> files into <out folder>. Nothing is installed.

What changes in a piece (stock face = 4 levels = 48 pixel rows, 12 rows a level):
  - the height byte of every cell at 4 becomes <levels>; cells at 0 stay; footprint, land type, ramp type stay;
  - the rock face lives in the extra images of the low (height 0) cells: every face column loses
    (4 - levels) * 12 rows, in the picture and in its depth image alike (depth is constant down a face column);
  - extras of high cells (rims) and all diamonds are kept as they are: they move with their cell.
Methods: croptop (drop the top rows of each column: exact on all forty pieces), squash (resample each column),
cutmid (keep top and bottom, drop the middle). Stock pixels and stock palette only.
"""
import sys, os, copy
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata, tmpio

LEVEL = 12
STOCK_LEVELS = 4


def derive(tm, new_levels, method='croptop', old_levels=STOCK_LEVELS):
    tm = copy.deepcopy(tm)
    cut = (old_levels - new_levels) * LEVEL
    stats = dict(cells_lowered=0, extras_changed=0, extras_removed=0, face_px_before=0, face_px_after=0)
    low = [(i, c) for i, c in enumerate(tm['cells']) if c and c.height == 0 and c.extra is not None]
    comp = {}   # (x, y) in the piece's flat pixel space -> (owner cell, colour, depth)
    for i, c in low:
        for yy in range(c.eh):
            for xx in range(c.ew):
                p = c.extra[yy * c.ew + xx]
                if p:
                    comp[(c.ex + xx, c.ey + yy)] = (i, p, c.extra_z[yy * c.ew + xx] if c.extra_z else 0)
    stats['face_px_before'] = len(comp)
    cols = {}
    for (x, y) in comp:
        cols.setdefault(x, []).append(y)
    new = {}
    for x, ys in cols.items():
        ys.sort()
        n = len(ys)
        if method == 'croptop':
            for y in ys:
                if y >= ys[0] + cut:
                    new[(x, y)] = comp[(x, y)]
        elif method == 'squash':
            ratio = new_levels / old_levels
            keep = int(round(n * ratio))
            for j in range(keep):
                src = ys[n - 1 - int(j / ratio)]
                dst = ys[n - 1 - j]
                o, p, z = comp[(x, src)]
                new[(x, dst)] = (comp[(x, dst)][0], p, z)
        elif method == 'cutmid':
            c2 = min(cut, n)
            keep_bot = (n - c2) // 2
            keep_top = n - c2 - keep_bot
            for j in range(keep_bot):
                new[(x, ys[n - 1 - j])] = comp[(x, ys[n - 1 - j])]
            for j in range(keep_top):
                src = ys[keep_top - 1 - j]
                dst = ys[n - 1 - keep_bot - j]
                o, p, z = comp[(x, src)]
                new[(x, dst)] = (comp[(x, dst)][0], p, z)
        else:
            raise ValueError(method)
    stats['face_px_after'] = len(new)
    for i, c in low:
        pts = [(x, y, v) for (x, y), v in new.items() if v[0] == i]
        if not pts:
            c.extra = None
            c.extra_z = None
            stats['extras_removed'] += 1
            continue
        x0 = min(p[0] for p in pts); x1 = max(p[0] for p in pts) + 1
        y0 = min(p[1] for p in pts); y1 = max(p[1] for p in pts) + 1
        w = x1 - x0; h = y1 - y0
        e = bytearray(w * h); ez = bytearray(w * h)
        for x, y, (o, p, z) in pts:
            e[(y - y0) * w + (x - x0)] = p
            ez[(y - y0) * w + (x - x0)] = z
        if (w, h, x0, y0) != (c.ew, c.eh, c.ex, c.ey) or bytes(e) != c.extra:
            stats['extras_changed'] += 1
        c.ex, c.ey, c.ew, c.eh = x0, y0, w, h
        c.extra = bytes(e)
        c.extra_z = bytes(ez) if c.z is not None else None
    for c in tm['cells']:
        if c and c.height == old_levels:
            c.height = new_levels
            stats['cells_lowered'] += 1
        elif c and c.height != 0:
            raise ValueError('unexpected height %d' % c.height)
    return tm, stats


def main():
    th = sys.argv[1]
    out = sys.argv[2]
    levels = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    method = sys.argv[4] if len(sys.argv) > 4 else 'croptop'
    stem = sys.argv[5] if len(sys.argv) > 5 else 'HCliff'
    t = tsdata.theatre(th)
    si = t.set_of('CliffSet')
    os.makedirs(out, exist_ok=True)
    tot = {}
    files = 0
    for k in range(t.sets[si][2]):
        for var in ('', 'a', 'b', 'c'):
            d = tsdata.read(t.tile_file(si, k, var), loose=False)
            if d is None:
                break
            tm, st = derive(tmpio.read(d), levels, method)
            fn = '%s%02d%s.%s' % (stem, k + 1, var, t.suffix)
            data = tmpio.write(tm)
            back = tmpio.read(data)     # read back: same heights and extras as intended
            assert [c.height if c else None for c in back['cells']] == [c.height if c else None for c in tm['cells']]
            open(os.path.join(out, fn), 'wb').write(data)
            files += 1
            for a, b in st.items():
                tot[a] = tot.get(a, 0) + b
    print('%s set %d (%s): %d files into %s, levels %d, method %s' % (th, si, t.sets[si][1], files, out, levels, method))
    print('TOTAL', tot)
    return 0


if __name__ == '__main__':
    sys.exit(main())
