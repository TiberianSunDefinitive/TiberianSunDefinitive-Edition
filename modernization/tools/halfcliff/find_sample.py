"""Find a closed cliff plateau in the stock maps to use as the sample of the half-cliff test map (read only).

Run:  py -I find_sample.py [THEATRE, default TEMPERATE] [window sizes, default 14,18,22,26,30]

A window qualifies when its border ring is flat ground at one level b, and every inner cell is at b, at b + 4, or a
cell of a cliff ramp piece (SlopeSetPieces), with no other sloped cell, at least one ramp piece and cliff pieces.
"""
import sys, os, glob
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
import tsdata


def tile_table(t):
    cache = {}
    def info(tid):
        if tid in (-1, 0xFFFF):
            tid = 0
        if tid not in cache:
            si = t.set_index_of_tile(tid)
            recs = None
            if si is not None:
                d = tsdata.read(t.tile_file(si, tid - t.sets[si][3]), loose=False)
                if d:
                    tm = tsdata.Tmp(d)
                    recs = [(c['height'], c['ramp'], c['tile_type']) if c else None for c in tm.cells]
            cache[tid] = (si, recs)
        return cache[tid]
    return info


def main():
    th = sys.argv[1] if len(sys.argv) > 1 else 'TEMPERATE'
    sizes = [int(v) for v in (sys.argv[2] if len(sys.argv) > 2 else '14,18,22,26,30').split(',')]
    t = tsdata.theatre(th)
    info = tile_table(t)
    cliff, ramps = t.set_of('CliffSet'), t.set_of('SlopeSetPieces')
    found = []
    for p in sorted(glob.glob(os.path.join(tsdata.GAME_DIR, 'Maps', '*', '*.map'))):
        text = open(p, 'rb').read().decode('latin1')
        ini = tsdata.parse_ini(text)
        if ini.get('Map', {}).get('Theater', '').upper() != th:
            continue
        grid = {}
        for x, y, tid, sub, lvl in tsdata.map_cells(text):
            si, recs = info(tid)
            rec = recs[sub] if recs and sub < len(recs) else None
            grid[(x, y)] = (si, lvl, rec)
        occ = set()
        for k in ini.get('Terrain', {}):
            occ.add((int(k) % 1000, int(k) // 1000))
        for W in sizes:
            for (x0, y0) in grid:
                if (x0 + y0) % 2:
                    continue
                b = grid[(x0, y0)][1]
                ok = True
                ncliff = nramp = nhigh = 0
                for dx in range(W):
                    for dy in range(W):
                        g = grid.get((x0 + dx, y0 + dy))
                        if g is None:
                            ok = False; break
                        si, lvl, rec = g
                        edge = dx in (0, W - 1) or dy in (0, W - 1)
                        if rec is None:
                            ok = False; break
                        if edge:
                            if lvl != b or rec[1] != 0 or rec[2] in (9, 10, 15):
                                ok = False; break
                            continue
                        if si == ramps:
                            nramp += 1
                            if not (b <= lvl <= b + 4):
                                ok = False; break
                            continue
                        if rec[1] != 0 or rec[2] in (9, 10) or lvl not in (b, b + 4):
                            ok = False; break
                        if si == cliff:
                            ncliff += 1
                        elif rec[2] == 15:
                            ok = False; break
                        if lvl == b + 4:
                            nhigh += 1
                    if not ok:
                        break
                if ok and nramp and ncliff >= 12:
                    trees = sum(1 for (x, y) in occ if x0 <= x < x0 + W and y0 <= y < y0 + W)
                    found.append((W, os.path.relpath(p, tsdata.GAME_DIR), x0, y0, b, ncliff, nramp, nhigh, trees))
    for f in sorted(found)[:60]:
        print('W=%d %s at %d,%d base %d: cliff cells %d, ramp-piece cells %d, high cells %d, terrain objects %d' % f)
    print(len(found), 'windows')
    return 0


if __name__ == '__main__':
    sys.exit(main())
