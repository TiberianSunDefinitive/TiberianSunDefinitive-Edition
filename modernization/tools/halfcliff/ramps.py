"""Compose the ramp pieces of the half-height cliff set from stock pixels (lane halfcliff2-4001).

Run:  py -I ramps.py <TEMPERATE|SNOW> <out folder> [stem, default HRamp] [sheet.png]

A half cliff is 2 levels tall, so a ramp through it is 2 cells long: the lane's lower cell stands where the
cliff's low rock cell would be, its upper cell where the high rock cell would be. Eight pieces, two for each of
the four directions the lane can climb: the lane's two sides, laid side by side like the stock RAMP pieces
(more lanes: stock slope tiles of the same ramp type between the two). A piece holds one lane (two cells of the
stock slope tile, Clear land, heights 0 and 1) and the end of the cliff line beside it (Rock):

  piece  lane climbs       ramp type  block  cells (row by row; A lower lane cell, B upper, H high rock, L low rock)
  01     to -X (cliff      3          2 x 2  H L / B A      cliff end behind the lane
  02     faces +X)         3          2 x 2  B A / H L      cliff end in front of the lane
  03     to -Y (cliff      4          2 x 2  H B / L A      cliff end behind the lane
  04     faces +Y)         4          2 x 2  B H / A L      cliff end in front of the lane
  05     to +X (far rim)   1          2 x 2  . H / A B      rim end behind the lane
  06                       1          2 x 2  A B / . H      rim end in front of the lane
  07     to +Y (far rim)   2          2 x 2  . A / H B      rim end behind the lane
  08                       2          2 x 2  A . / B H      rim end in front of the lane

Sources, all read from the game's archives: the stock slope tiles (the theatre's RampBase set, ramp types 1 to 4),
the half cliff pieces 18 and 8 (straight faces) and 35 and 23 (far rims) as derive.py makes them, and for the rock
of the side walls the half faces of pieces 8 (a wall that faces +Y) and 18 (a wall that faces +X).

What is new art: where a lane cuts the cliff, the side of the plateau above the lane and the side of the lane
above the cliff's foot are seen and no stock tile paints them (the black triangles of the prototype). The tool
lays each pair of pieces into a cliff line (scene.py) and finds every picture point that nothing paints, every
point that a piece's diamond shows as colour 0 (the stock slope tiles store the part of their diamond that a
neighbour normally hides as colour 0, black in the game) and every point of a plateau side above a lane where
lower ground behind would show through. It paints them with face rock: colour 0 points in the diamond itself, the
others into the extra image of the lane cell they belong to. Depth of a wall point is the depth of the lane cell's diamond edge
below it, as on the stock faces. It stops with an error if a point is left over.
"""
import sys, os, copy
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata, tmpio, derive, scene

HALF = 2
# piece: (ramp type, {(col, row): role}), roles A B lane, H high rock, L low rock
PIECES = [
    (3, {(0, 0): 'H', (1, 0): 'L', (0, 1): 'B', (1, 1): 'A'}),
    (3, {(0, 0): 'B', (1, 0): 'A', (0, 1): 'H', (1, 1): 'L'}),
    (4, {(0, 0): 'H', (1, 0): 'B', (0, 1): 'L', (1, 1): 'A'}),
    (4, {(0, 0): 'B', (1, 0): 'H', (0, 1): 'A', (1, 1): 'L'}),
    (1, {(1, 0): 'H', (0, 1): 'A', (1, 1): 'B'}),
    (1, {(0, 0): 'A', (1, 0): 'B', (1, 1): 'H'}),
    (2, {(1, 0): 'A', (0, 1): 'H', (1, 1): 'B'}),
    (2, {(0, 0): 'A', (0, 1): 'B', (1, 1): 'H'}),
]
# ramp type: (straight cliff piece of that facing, index of its high cell, of its low cell or None,
#             the piece the side wall's rock comes from, step from one cliff piece to the next along the line)
SIDE = {3: (18, 0, 1, 8, (0, 1)), 4: (8, 0, 1, 18, (1, 0)), 1: (35, 0, None, 8, (0, 1)), 2: (23, 0, None, 18, (1, 0))}
LEVELS = {'A': 0, 'B': 1, 'H': HALF, 'L': 0}


class Sources:
    def __init__(self, th):
        self.th = tsdata.theatre(th)
        self.suffix = self.th.suffix
        cliff = self.th.set_of('CliffSet')
        ramp = self.th.set_of('RampBase')
        rd = lambda name: tmpio.read(tsdata.read(name, loose=False))
        self.cliff = {k: derive.derive(rd(self.th.tile_file(cliff, k - 1)), HALF)[0] for k in (8, 18, 23, 35)}
        self.slope = {r: rd(self.th.tile_file(ramp, r - 1))['cells'][0] for r in (1, 2, 3, 4)}
        self.clear = rd(self.th.tile_file(self.th.set_of('ClearTile'), 0))['cells'][0]
        self.pal = tsdata.palette(self.suffix.upper())
        self.face = {k: self.face_columns(self.cliff[k]['cells'][1]) for k in (8, 18)}

    @staticmethod
    def face_columns(c):
        """The half face of a low rock cell as columns of colours, top to bottom, empty columns left out."""
        cols = []
        for xx in range(c.ew):
            col = [c.extra[yy * c.ew + xx] for yy in range(c.eh) if c.extra[yy * c.ew + xx]]
            if len(col) >= 12:
                cols.append(col)
        return cols


def record(src, col, row, height):
    c = copy.deepcopy(src)
    nx, ny = (col - row) * 24, (col + row) * 12
    if c.extra is not None:
        c.ex += nx - c.x
        c.ey += ny - c.y
    c.x, c.y, c.height = nx, ny, height
    return c


def build(src, number):
    """The piece's records before any wall is painted: {(col, row): record}."""
    ramp, layout = PIECES[number]
    piece, hi, lo, wall, step = SIDE[ramp]
    cells = {}
    for (col, row), role in layout.items():
        if role in 'AB':
            s = src.slope[ramp]
        else:
            s = src.cliff[piece]['cells'][hi if role == 'H' else lo]
        cells[(col, row)] = record(s, col, row, LEVELS[role])
    return cells


def pair_scene(src, first):
    """The two pieces of a direction laid side by side in a straight half cliff line on flat ground.
    Returns (scene, {(x, y): (piece number, (col, row))} for the cells of the two pieces)."""
    ramp = PIECES[first][0]
    piece, hi, lo, wall, step = SIDE[ramp]
    along_y = step == (0, 1)             # the cliff line runs along y; the lane along x
    sc, own = {}, {}
    # A lane climbing to -X or -Y has the plateau at negative coordinates; a lane climbing to + has it at positive.
    up_negative = ramp in (3, 4)
    for u in range(-4, 6):               # along the line
        for v in range(-4, 6):           # across it
            x, y = (v, u) if along_y else (u, v)
            if up_negative:
                kind = 'top' if v < 0 else 'H' if v == 0 else ('L' if lo is not None else 'low') if v == 1 else 'low'
            else:
                kind = 'low' if v < 1 else 'H' if v == 1 else 'top'
            if kind == 'top':
                sc[(x, y)] = (src.clear, HALF)
            elif kind == 'low':
                sc[(x, y)] = (src.clear, 0)
            else:
                tm = src.cliff[piece]
                n = tm['bx'] * tm['by'] // (2 if lo is not None else 1)     # cells of the piece along the line
                k = u % n
                if lo is not None:
                    idx = (k * tm['bx'] + (0 if kind == 'H' else 1)) if along_y else ((0 if kind == 'H' else 1) * tm['bx'] + k)
                else:
                    idx = k
                c = tm['cells'][idx]
                assert c is not None and c.height == (HALF if kind == 'H' else 0), (piece, idx)
                sc[(x, y)] = (c, c.height)
    # The two pieces: the first has its rock end on the low-coordinate side of the lanes, the second on the other.
    for number, shift in ((first, 0), (first + 1, 2)):
        cells = build(src, number)
        layout = PIECES[number][1]
        for (col, row), c in cells.items():
            if up_negative:
                x, y = (col, row - 1 + shift) if along_y else (col - 1 + shift, row)
            else:
                x, y = (col, row - 1 + shift) if along_y else (col - 1 + shift, row)
            sc[(x, y)] = (c, c.height)
            own[(x, y)] = (number, (col, row))
    return sc, own


# Corners of a cell's diamond raised by a straight ramp of each type: T (x-, y-), R (x+, y-), B (x+, y+), L (x-, y+).
RAISED = {1: 'RB', 2: 'LB', 3: 'TL', 4: 'TR'}


def walls(sc, canvas, own, lanes, ramp):
    """{picture point: lane cell} of the plateau's side above a lane cell: between the raised edge of a higher flat
    neighbour behind the lane cell (at -y or at -x) and the lane's own surface along that edge. Where the ground is
    lower behind the plateau, that ground shows through such a side instead of nothing, so the hole search misses it.
    A point stays as it is when the lane's pieces paint it already, when the neighbour's own rock paints it, or when
    a cell nearer than the neighbour does."""
    out = {}
    for (x, y) in lanes:
        level = sc[(x, y)][1]
        hgt = {c: level * scene.LEVEL + (scene.LEVEL if c in RAISED[ramp] else 0) for c in 'TRBL'}
        sx, sy0 = scene.place(x, y, 0)
        for (nx, ny), far, to_right in (((x, y - 1), 'R', True), ((x - 1, y), 'L', False)):
            if (nx, ny) not in sc or (nx, ny) in lanes:
                continue
            top = sc[(nx, ny)][1] * scene.LEVEL
            for i in range(24):
                px = sx + 24 + i if to_right else sx + 23 - i
                edge_y = sy0 + i // 2
                surface = hgt['T'] + (hgt[far] - hgt['T']) * i // 24
                for py in range(edge_y - top - 1, edge_y - surface + 2):
                    if top <= surface:
                        continue
                    got = canvas.get((px, py))
                    if got is not None:
                        painter = got[1]
                        if painter in own or painter == (nx, ny) or painter[0] + painter[1] > nx + ny:
                            continue
                    out[(px, py)] = (x, y)
    return out


def depth_of(dx):
    return 12 + max(0, min(dx, 47 - dx)) // 2


def paint_pair(src, first):
    """Paint every unpainted or filler point of the pair's scene. Returns ({number: cells}, stats)."""
    sc, own = pair_scene(src, first)
    canvas = scene.compose(sc)
    xs = [k[0] for k in own]; ys = [k[1] for k in own]
    inside = [(x, y) for x in range(min(xs) - 1, max(xs) + 2) for y in range(min(ys) - 1, max(ys) + 2)]
    todo = scene.holes(sc, canvas, inside)
    lanes = {k: v for k, v in own.items() if PIECES[v[0]][1][v[1]] in 'AB'}
    wall = walls(sc, canvas, own, lanes, PIECES[first][0])
    # Points a piece's own diamond shows as colour 0 (black in the game) and no nearer cell covers.
    black = {p: v[1] for p, v in canvas.items() if v[0] == 0 and v[2] == 'd' and v[1] in own}
    stats = dict(unpainted=len(todo), black=len(black), wall=len(set(wall) - todo), painted=0)
    wall_cols = src.face[SIDE[PIECES[first][0]][3]]
    add = {}                                # (x, y) of a lane cell -> {(dx, dy): None}
    for p in sorted(todo | set(wall) | set(black)):
        if p in black:
            add.setdefault(black[p], {})[('d',) + p] = None
            stats['painted'] += 1
            continue
        if p in wall:
            cell = wall[p]
        else:
            # nearest lane cell by the centre of its diamond at its own level
            cell = min(lanes, key=lambda k: (abs(scene.place(k[0], k[1], sc[k][1])[0] + 24 - p[0]) + 2 * abs(scene.place(k[0], k[1], sc[k][1])[1] + 12 - p[1]), k))
        add.setdefault(cell, {})[('e',) + p] = None
        stats['painted'] += 1
    # Colours: each picture column of a wall takes the bottom of a face column, so the rock meets the ground as a face does.
    columns = {}
    for cell, pts in add.items():
        for (kind, px, py) in pts:
            columns.setdefault(px, []).append(py)
    colour_at = {}
    for px, col_ys in columns.items():
        col_ys.sort()
        srcc = wall_cols[px % len(wall_cols)]
        bottom = col_ys[-1]
        for py in col_ys:
            colour_at[(px, py)] = srcc[max(0, len(srcc) - 1 - (bottom - py))]
    for cell, pts in add.items():
        c, level = sc[cell]
        sx, sy = scene.place(cell[0], cell[1], level)
        ext = {}
        if c.extra is not None:
            ox, oy = c.ex - c.x, c.ey - c.y
            for yy in range(c.eh):
                for xx in range(c.ew):
                    v = c.extra[yy * c.ew + xx]
                    if v:
                        ext[(ox + xx, oy + yy)] = (v, c.extra_z[yy * c.ew + xx] if c.extra_z else 0)
        pix = bytearray(c.pix)
        index = {}
        n = 0
        for y, x0, cnt in tsdata.diamond_rows():
            for i in range(cnt):
                index[(x0 + i, y)] = n
                n += 1
        for (kind, px, py) in pts:
            dx, dy = px - sx, py - sy
            if kind == 'd':
                pix[index[(dx, dy)]] = colour_at[(px, py)]
            else:
                ext[(dx, dy)] = (colour_at[(px, py)], depth_of(dx))
        c.pix = bytes(pix)
        if ext:
            x0 = min(k[0] for k in ext); x1 = max(k[0] for k in ext) + 1
            y0 = min(k[1] for k in ext); y1 = max(k[1] for k in ext) + 1
            w, h = x1 - x0, y1 - y0
            e = bytearray(w * h); ez = bytearray(w * h)
            for (dx, dy), (v, z) in ext.items():
                e[(dy - y0) * w + (dx - x0)] = v
                ez[(dy - y0) * w + (dx - x0)] = z
            c.ex, c.ey, c.ew, c.eh = c.x + x0, c.y + y0, w, h
            c.extra = bytes(e)
            c.extra_z = bytes(ez) if c.z is not None else None
    # Check: laid again, nothing is unpainted and no filler shows.
    canvas = scene.compose(sc)
    left = scene.holes(sc, canvas, inside)
    left_wall = [p for p in wall if canvas[p][1] not in own]
    left_black = [p for p, v in canvas.items() if v[0] == 0 and v[1] in own]
    stats['left'] = len(left) + len(left_wall) + len(left_black)
    pieces = {}
    for (x, y), (number, key) in own.items():
        pieces.setdefault(number, {})[key] = sc[(x, y)][0]
    return pieces, stats, (sc, canvas)


def to_tmp(cells):
    out = [None, None, None, None]
    for (col, row), c in cells.items():
        out[row * 2 + col] = c
    return dict(bx=2, by=2, w=48, h=24, cells=out)


def main():
    th, out = sys.argv[1].upper(), sys.argv[2]
    stem = sys.argv[3] if len(sys.argv) > 3 else 'HRamp'
    sheet = sys.argv[4] if len(sys.argv) > 4 else None
    src = Sources(th)
    os.makedirs(out, exist_ok=True)
    bad = 0
    views = []
    for first in (0, 2, 4, 6):
        pieces, stats, view = paint_pair(src, first)
        views.append(view)
        print('%s pieces %02d+%02d (ramp type %d): %s' % (th, first + 1, first + 2, PIECES[first][0], stats))
        bad += stats['left']
        for number, cells in sorted(pieces.items()):
            data = tmpio.write(to_tmp(cells))
            back = tmpio.read(data)
            for i, c in enumerate(back['cells']):
                want = cells.get((i % 2, i // 2))
                assert (c is None) == (want is None)
                if c is not None:
                    assert (c.height, c.tile_type, c.ramp, c.pix, c.extra, c.extra_z) == (want.height, want.tile_type, want.ramp, want.pix, want.extra, want.extra_z)
            fn = '%s%02d.%s' % (stem, number + 1, src.suffix)
            open(os.path.join(out, fn), 'wb').write(data)
    if sheet:
        from PIL import Image
        ims = [scene.image(cv, src.pal, (), 3, (0, 0, 0)) for sc, cv in views]
        W = max(i.size[0] for i in ims) * 2; H = max(i.size[1] for i in ims) * 2
        S = Image.new('RGB', (W, H), (0, 0, 0))
        for n, im in enumerate(ims):
            S.paste(im, ((n % 2) * W // 2, (n // 2) * H // 2))
        S.save(sheet)
        print('sheet', sheet, S.size)
    if bad:
        print('ERROR: %d picture points could not be painted' % bad)
        return 1
    print('%s: 8 ramp pieces written to %s' % (th, out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
