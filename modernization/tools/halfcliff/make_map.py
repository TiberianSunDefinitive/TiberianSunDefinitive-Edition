"""Make the half-cliff test map (writes one new map file; reads the game's data only).

Run:  py -I make_map.py <out map> [first half-cliff tile, default 1300] [base level, default 0] [theatre, default TEMPERATE]
                         [first half-ramp tile, default 1340; 0 = no ramp pieces, the prototype's bare slope cells]
      (the cliff, ramp and slope sets and the half sets have the same tile numbers in both theatres)

Source: the closed plateau of the stock map Maps/Standards/pitplats.map (cells 59..75 x 136..156: ground at level 6,
top at level 10, front faces on the south and east, far-side rims on the north and west, one two-piece cliff ramp
RAMP03 + RAMP04 on the east side). The whole map is flattened to clear ground at the base level, every object,
overlay and tree is removed, and the plateau is laid twice:
  FULL  at its stock place, tile for tile (levels moved to base / base + 4);
  HALF  the same cells moved by OFFSET, each stock cliff tile N replaced by half-cliff tile N (first + N - 1) and
        every level base + 4 by base + 2.
There is no half-height version of the ramp pieces (the stock RAMP set climbs 4 levels in 4 cells and its rock
side walls are drawn 4 levels tall). In the HALF copy the ramp's footprint is laid as: the cliff line carried
straight on with half-cliff piece 18 (2 x 1: high cell, low cell) on the four side rows, and on the two ramp rows
two stock slope cells (ramp type 3) climbing 2 levels, flat ground below. The loose rock bits of the RAMP set the
stock map uses as decoration are replaced by clear ground (low cells) or the 1 x 1 rim piece 26 (high cells).
With ramp pieces (lane halfcliff2-4001, ramps.py) the HALF copy gets three ramps of two lanes each: on its east
face pieces 01 + 02 where the stock ramp stood, on its north rim pieces 07 + 08, on its west rim pieces 05 + 06.
The plateau has no straight south face, so a third object is laid for pieces 03 + 04: MESA, a rectangle of half
cliff pieces (north rim 23-25, west rim 35-37 with corner 27, east face 18 and 15-16, south face 5-7 with corner
10) with the ramp in its south face. Its north-east and south-west corners are plain straight pieces, a test
layout and not a statement about which piece belongs there.
It prints the cells the tests use.
"""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata
import make_test_map as mt

SRC = 'Maps/Standards/pitplats.map'
SEED = (68, 145)            # a cell on the plateau
LOW, HIGH = 6, 10           # stock levels of the ground and the plateau top
OFFSET = (21, -21)          # HALF copy: 21 cells east on the screen
DROP = ('Terrain', 'Smudge', 'OverlayPack', 'OverlayDataPack', 'Structures', 'Units', 'Infantry', 'Aircraft',
        'Preview', 'PreviewPack', 'Digest', 'CellTags', 'Tags', 'Triggers', 'Events', 'Actions')


def drop_sections(text, names):
    out = []
    skip = False
    for line in text.split('\n'):
        s = line.strip()
        if s.startswith('['):
            skip = s[1:s.find(']')] in names
        if not skip:
            out.append(line)
    return '\n'.join(out)


MESA = (84, 141)            # north-west corner cell of the third object


def lay_ramps(by, first, ramp_first, base, east_x, east_rows, cliff0):
    """Lay the eight ramp pieces. by[(x, y)] = [x, y, tile, sub, level, ice]."""
    def put(x, y, tile, sub, level):
        c = by[(x, y)]
        c[2], c[3], c[4] = tile, sub, base + level

    def piece(number, x, y):
        import ramps
        for (col, row), role in ramps.PIECES[number - 1][1].items():
            put(x + col, y + row, ramp_first + number - 1, row * 2 + col, ramps.LEVELS[role])

    def cliff(number, sub, x, y, level):
        put(x, y, first + number - 1, sub, level)

    def is_half(x, y, pieces):
        t = by[(x, y)][2]
        return first <= t < first + 40 and (t - first + 1) in pieces

    # East face of HALF: the two lane rows of the prototype, a rock end row before and after.
    y0 = east_rows[0] - 1
    assert len(east_rows) == 2 and all(is_half(east_x, y, (15, 16, 17, 18)) for y in (y0, y0 + 3))
    piece(1, east_x, y0)
    piece(2, east_x, y0 + 2)
    print('HALF east ramp: pieces 01 + 02 at x %d..%d, y %d..%d; lane rows y %d, %d' % (east_x, east_x + 1, y0, y0 + 3, y0 + 1, y0 + 2))

    # North rim of HALF: the first four rim cells in a row (pieces 23 to 25), ground north of them.
    done = False
    for (x, y) in sorted(by, key=lambda k: (k[1], k[0])):
        if all(is_half(x + i, y, (23, 24, 25)) and by[(x + i, y - 1)][2] == 0 and by[(x + i, y - 1)][4] == base for i in range(4)):
            piece(7, x, y - 1)
            piece(8, x + 2, y - 1)
            print('HALF north ramp: pieces 07 + 08 at x %d..%d, y %d..%d; lane columns x %d, %d' % (x, x + 3, y - 1, y, x + 1, x + 2))
            done = True
            break
    assert done, 'no straight north rim'
    # West rim of HALF: four rim cells in a column (pieces 35 to 37), ground west of them.
    done = False
    for (x, y) in sorted(by, key=lambda k: (k[0], k[1])):
        if all(is_half(x, y + i, (35, 36, 37)) and by[(x - 1, y + i)][2] == 0 and by[(x - 1, y + i)][4] == base for i in range(4)):
            piece(5, x - 1, y)
            piece(6, x - 1, y + 2)
            print('HALF west ramp: pieces 05 + 06 at x %d..%d, y %d..%d; lane rows y %d, %d' % (x - 1, x, y, y + 3, y + 1, y + 2))
            done = True
            break
    assert done, 'no straight west rim'

    # MESA
    mx, my = MESA
    for x in range(mx + 1, mx + 8):
        for y in range(my + 1, my + 6):
            put(x, y, 0, 0, 2)
    cliff(27, 0, mx, my, 2); cliff(27, 1, mx + 1, my, 2); cliff(27, 2, mx, my + 1, 2)
    for i, (n, sub) in enumerate(((23, 0), (23, 1), (24, 0), (24, 1), (25, 0), (25, 1))):
        cliff(n, sub, mx + 2 + i, my, 2)
    for i, (n, sub) in enumerate(((35, 0), (35, 1), (36, 0), (36, 1))):
        cliff(n, sub, mx, my + 2 + i, 2)
    for i, (n, sub) in enumerate(((18, 0), (15, 0), (15, 2), (16, 0), (16, 2), (18, 0))):
        cliff(n, sub, mx + 8, my + i, 2)
        cliff(n, sub + 1, mx + 9, my + i, 0)
    for i, (n, sub) in enumerate(((5, 0), (5, 1), (6, 0), (6, 1), (7, 0), (7, 1), (5, 0), (5, 1))):
        cliff(n, sub, mx + i, my + 6, 2)
        cliff(n, sub + 2, mx + i, my + 7, 0)
    cliff(10, 0, mx + 8, my + 6, 2); cliff(10, 1, mx + 9, my + 6, 0); cliff(10, 2, mx + 8, my + 7, 0)
    piece(3, mx + 2, my + 6)
    piece(4, mx + 4, my + 6)
    print('MESA: x %d..%d, y %d..%d, top at %d,%d; south ramp pieces 03 + 04 at x %d..%d, y %d..%d; lane columns x %d, %d' % (
        mx, mx + 9, my, my + 7, mx + 4, my + 3, mx + 2, mx + 5, my + 6, my + 7, mx + 3, mx + 4))


def main():
    dst = sys.argv[1]
    first = int(sys.argv[2]) if len(sys.argv) > 2 else 1300
    ramp_first = int(sys.argv[5]) if len(sys.argv) > 5 else 1340
    base = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    theatre = sys.argv[4].upper() if len(sys.argv) > 4 else 'TEMPERATE'
    th = tsdata.theatre(theatre)
    cliff_set, ramp_set = th.set_of('CliffSet'), th.set_of('SlopeSetPieces')
    cliff0, ramp0 = th.sets[cliff_set][3], th.sets[ramp_set][3]
    slope0 = th.first_tile('RampBase')
    text = open(os.path.join(tsdata.GAME_DIR, SRC), 'rb').read().decode('latin1')
    cells, tail = mt.cells_with_ice(text)
    by = {(c[0], c[1]): c for c in cells}

    def is_cliff(t): return cliff0 <= t < cliff0 + 40
    def is_ramp(t): return ramp0 <= t < ramp0 + 10

    # The plateau: every cell reached from SEED over cells that are plateau top, cliff pieces or ramp pieces.
    sample = {}
    todo = [SEED]
    while todo:
        p = todo.pop()
        if p in sample or p not in by:
            continue
        x, y, tile, sub, level, ice = by[p]
        if not (is_cliff(tile) or is_ramp(tile) or level == HIGH):
            continue
        sample[p] = (tile, sub, level)
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                todo.append((x + dx, y + dy))
    xs = [p[0] for p in sample]; ys = [p[1] for p in sample]
    print('sample: %d cells, x %d..%d, y %d..%d; cliff cells %d, ramp-piece cells %d' % (
        len(sample), min(xs), max(xs), min(ys), max(ys),
        sum(1 for v in sample.values() if is_cliff(v[0])), sum(1 for v in sample.values() if is_ramp(v[0]))))

    for c in cells:                       # flat clear ground everywhere
        c[2], c[3], c[4], c[5] = 0, 0, base, 0

    # FULL
    for (x, y), (tile, sub, level) in sample.items():
        c = by[(x, y)]
        if not (is_cliff(tile) or is_ramp(tile)):
            tile, sub = 0, 0               # plateau top: plain clear ground (the stock map's ground tiles differ by theatre)
        c[2], c[3], c[4] = tile, sub, base + (level - LOW)

    # HALF
    ox, oy = OFFSET
    ramp_main = {p for p, v in sample.items() if v[0] in (ramp0 + 2, ramp0 + 3)}     # RAMP03, RAMP04
    rx = sorted({p[0] for p in ramp_main}); ry = sorted({p[1] for p in ramp_main})
    print('ramp footprint (stock place): x %d..%d, y %d..%d' % (rx[0], rx[-1], ry[0], ry[-1]))
    ramp_rows = [y for y in ry if all(sample.get((x, y), (0,))[0] in (ramp0 + 2, ramp0 + 3) and
                                      by[(x, y)] is not None for x in rx) and
                 sorted(sample[(x, y)][2] for x in rx) == [LOW, LOW + 1, LOW + 2, LOW + 3]]
    print('ramp rows', ramp_rows)
    notes = {'slope': [], 'h18': [], 'bits_low': [], 'bits_high': []}
    for (x, y), (tile, sub, level) in sample.items():
        c = by.get((x + ox, y + oy))
        if c is None:
            raise SystemExit('offset copy leaves the map at %d,%d' % (x + ox, y + oy))
        if is_cliff(tile):
            c[2], c[3], c[4] = first + (tile - cliff0), sub, base + (2 if level == HIGH else 0)
        elif (x, y) in ramp_main or (rx[0] <= x <= rx[-1] and ry[0] <= y <= ry[-1]):
            pass                           # laid below
        elif is_ramp(tile):
            if level == HIGH:
                c[2], c[3], c[4] = first + 25, 0, base + 2      # piece 26: 1 x 1 rim
                notes['bits_high'].append((x + ox, y + oy))
            else:
                notes['bits_low'].append((x + ox, y + oy))
        else:
            c[2], c[3], c[4] = 0, 0, base + 2                   # plateau top
    # The ramp footprint: x runs from the plateau side (rx[0]) outward; the stock line beside the ramp has its high
    # cell at rx[0] + 1 and its low rock cell at rx[0] + 2. rx[0] becomes plateau top, rx[0] + 3 stays flat ground.
    for y in ry:
        top = by[(rx[0] + ox, y + oy)]
        top[2], top[3], top[4] = 0, 0, base + 2                 # plateau top
        hi = by[(rx[0] + 1 + ox, y + oy)]; lo = by[(rx[0] + 2 + ox, y + oy)]
        if y in ramp_rows:
            hi[2], hi[3], hi[4] = slope0 + 2, 0, base + 1       # ramp type 3, upper cell
            lo[2], lo[3], lo[4] = slope0 + 2, 0, base           # ramp type 3, lower cell
            notes['slope'].append(((hi[0], hi[1]), (lo[0], lo[1])))
        else:
            hi[2], hi[3], hi[4] = first + 17, 0, base + 2       # piece 18, high cell
            lo[2], lo[3], lo[4] = first + 17, 1, base           # piece 18, low rock cell with the face
            notes['h18'].append((hi[0], hi[1]))
    if ramp_first:
        lay_ramps(by, first, ramp_first, base, rx[0] + 1 + ox, [y + oy for y in ramp_rows], th.first_tile('CliffSet'))
    packed = mt.pack_cells([tuple(c) for c in cells], tail)
    a = text.index('[IsoMapPack5]')
    b = text.find('\n[', a + 5)
    out = text[:a] + '[IsoMapPack5]\r\n' + packed + '\r\n\r\n' + (text[b + 1:] if b >= 0 else '')
    out = drop_sections(out, DROP)
    out = out.replace('Name=Pit Or Plateau', 'Name=Half Cliff Test').replace('Theater=TEMPERATE', 'Theater=' + theatre)
    check = tsdata.map_cells(out)
    assert len(check) == len(cells)
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    open(dst, 'wb').write(out.encode('latin1'))
    print('wrote %s: %d cells; half-cliff cells %d, stock cliff cells %d' % (
        dst, len(cells), sum(1 for c in check if first <= c[2] < first + 40), sum(1 for c in check if is_cliff(c[2]))))
    if ramp_first:
        print('half-ramp cells %d' % sum(1 for c in check if ramp_first <= c[2] < ramp_first + 8))
    print('FULL plateau seed %d,%d; HALF plateau seed %d,%d; ramp rows y=%s' % (SEED[0], SEED[1], SEED[0] + ox, SEED[1] + oy, ramp_rows))
    print('HALF ramp: slopes', notes['slope'], 'piece 18 high cells', notes['h18'])
    print('HALF: RAMP-set rock bits replaced: low -> clear at', notes['bits_low'], '; high -> piece 26 at', notes['bits_high'])
    return 0


if __name__ == '__main__':
    sys.exit(main())
