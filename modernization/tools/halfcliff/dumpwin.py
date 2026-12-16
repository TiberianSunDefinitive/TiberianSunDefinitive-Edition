"""Print a window of a map: per cell the level and a letter for the tile set (C cliff, R cliff ramp piece, s slope, . other)."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata, find_sample
def main():
    p, x0, y0, x1, y1 = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
    text = open(p, 'rb').read().decode('latin1')
    th = tsdata.parse_ini(text)['Map']['Theater'].upper()
    t = tsdata.theatre(th); info = find_sample.tile_table(t)
    cliff, ramps = t.set_of('CliffSet'), t.set_of('SlopeSetPieces')
    first = int(sys.argv[6]) if len(sys.argv) > 6 else -1
    grid = {(x, y): (tid, sub, lvl) for x, y, tid, sub, lvl in tsdata.map_cells(text)}
    for y in range(y0, y1 + 1):
        row = []
        for x in range(x0, x1 + 1):
            g = grid.get((x, y))
            if g is None:
                row.append('    '); continue
            tid, sub, lvl = g
            if first >= 0 and first <= tid < first + 40:
                row.append('H%02d%x' % (tid - first + 1, lvl)); continue
            si, recs = info(tid)
            rec = recs[sub] if recs and sub < len(recs) else None
            if si == cliff: row.append('C%02d%x' % (tid - t.sets[si][3] + 1, lvl))
            elif si == ramps: row.append('R%02d%x' % (tid - t.sets[si][3] + 1, lvl))
            elif rec and rec[1]: row.append('s%02d%x' % (rec[1], lvl))
            else: row.append(' . %x' % lvl)
        print('%3d ' % y + ' '.join(row))
main()
