"""Compose map cells from tile files the way the game lays them, and find what no tile paints.

Used by ramps.py (hole search for the half ramp pieces) and by the art sheet. Reads tile records only.

A scene is {(x, y): (tile cell record, level)}. Cell (x, y) at a level sits on the picture at
((x - y) * 24, (x + y) * 12 - level * 12); x runs to the lower right, y to the lower left, as in the game.
A record's extra image keeps its place against the record's own diamond (ex - x, ey - y in the file).
"""
import tsdata

W, H, LEVEL = 48, 24, 12


def place(x, y, level):
    return (x - y) * 24, (x + y) * 12 - level * LEVEL


def cell_pixels(c):
    """[(dx, dy, colour, depth, kind)] of a record against its diamond's top left; kind 'd' diamond, 'e' extra."""
    out = []
    p = 0
    for y, x0, n in tsdata.diamond_rows():
        for i in range(n):
            out.append((x0 + i, y, c.pix[p + i], c.z[p + i] if c.z else 0, 'd'))
        p += n
    if c.extra is not None:
        ox, oy = c.ex - c.x, c.ey - c.y
        for yy in range(c.eh):
            for xx in range(c.ew):
                v = c.extra[yy * c.ew + xx]
                if v:
                    out.append((ox + xx, oy + yy, v, c.extra_z[yy * c.ew + xx] if c.extra_z else 0, 'e'))
    return out


def compose(scene):
    """{(px, py): (colour, (x, y) of the cell that painted it, kind)}; later cells (nearer) paint over earlier.
    A diamond covers what lies behind it with all its 576 points, also those stored as colour 0, which the game
    shows black (seen in the game: lane halfcliff2-4001, run tem_day_z2); colour 0 in an extra image is not drawn."""
    canvas = {}
    for (x, y) in sorted(scene, key=lambda k: (k[0] + k[1], k[0])):
        c, level = scene[(x, y)]
        sx, sy = place(x, y, level)
        for kind in ('d', 'e'):
            for dx, dy, v, z, k in cell_pixels(c):
                if k == kind:
                    canvas[(sx + dx, sy + dy)] = (v, (x, y), k)
    return canvas


def holes(scene, canvas, inside):
    """Picture points inside the ground diamonds of the cells in `inside` (at level 0 and at their own level,
    and everything between) that nothing paints."""
    found = set()
    for (x, y) in inside:
        level = scene[(x, y)][1]
        sx, sy0 = place(x, y, 0)
        for yy, x0, n in tsdata.diamond_rows():
            for i in range(n):
                for lift in range(0, level * LEVEL + 1):
                    p = (sx + x0 + i, sy0 + yy - lift)
                    if p not in canvas:
                        found.add(p)
    return found


def image(canvas, pal, mark=(), scale=3, back=(255, 0, 255)):
    from PIL import Image
    xs = [p[0] for p in canvas]; ys = [p[1] for p in canvas]
    x0, y0, x1, y1 = min(xs), min(ys), max(xs) + 1, max(ys) + 1
    im = Image.new('RGB', (x1 - x0, y1 - y0), back)
    px = im.load()
    for (x, y), v in canvas.items():
        px[x - x0, y - y0] = pal[v[0]] if v[0] else back
    for (x, y) in mark:
        if x0 <= x < x1 and y0 <= y < y1:
            px[x - x0, y - y0] = (255, 0, 0)
    return im.resize((im.size[0] * scale, im.size[1] * scale), Image.NEAREST)
