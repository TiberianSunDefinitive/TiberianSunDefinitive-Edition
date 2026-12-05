"""Make the corner ramp edge fix-up masks alphfix<RR>_<MM>.png (RR = ramp type 05 to 12, MM = the level edges that
meet flat ground: 1 north, 2 east, 4 south, 8 west, as the alphlat numbers).

Each mask is the outline of the stock slope tile RR: 48 wide, the diamond's 24 rows at the bottom and the rows of
raised art above them; blue outside the art, white where the ramp keeps its art, black where the flat ground beside
it is let in. The bands are measured from the stock fix-ups of the straight ramps (rmpfx01 to 12 against slope01 to
04): the pixels Westwood changed along the foot or the top of a straight ramp, carried to the same place along the
same edge of a corner ramp.

Run: py -I make_fix_masks.py <out folder> [sheet.png]
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata
from PIL import Image, ImageDraw

LEVELS = {1: (0, 1, 1, 0), 2: (0, 0, 1, 1), 3: (1, 0, 0, 1), 4: (1, 1, 0, 0),
          5: (0, 0, 1, 0), 6: (0, 0, 0, 1), 7: (1, 0, 0, 0), 8: (0, 1, 0, 0),
          9: (0, 1, 1, 1), 10: (1, 0, 1, 1), 11: (1, 1, 0, 1), 12: (1, 1, 1, 0)}
BLUE, WHITE, BLACK = (0, 0, 255), (255, 255, 255), (0, 0, 0)
# The straight ramp and stock fix-up that show each edge at the foot of a ramp and at its top.
FOOT = {3: (1, 1), 0: (2, 4), 1: (3, 7), 2: (4, 10)}     # edge -> (slope number, rmpfx number)
TOP = {1: (1, 2), 2: (2, 5), 3: (3, 8), 0: (4, 11)}


def height(ramp, u, v):
    h = LEVELS[ramp]
    return h[0] * (1 - u) * (1 - v) + h[1] * u * (1 - v) + h[2] * u * v + h[3] * (1 - u) * v


def place(ramp, px, py):
    """The place (u, v) of the ground a ramp tile shows at the pixel centre (px, py): latgen.h Ramp_Place."""
    d = max(-1.0, min(1.0, (px - 24.0) / 24.0))
    lo, hi = abs(d), 2.0 - abs(d)
    for _ in range(24):
        s = 0.5 * (lo + hi)
        y = 12.0 * (s - height(ramp, 0.5 * (s + d), 0.5 * (s - d)))
        if y < py:
            lo = s
        else:
            hi = s
    s = 0.5 * (lo + hi)
    return max(0.0, min(1.0, 0.5 * (s + d))), max(0.0, min(1.0, 0.5 * (s - d)))


def art(name):
    """{(x, y): palette index} of a tile's art, y from the diamond's top row (negative above it)."""
    c = tsdata.Tmp(tsdata.read(name)).cells[0]
    out = {}
    rect = tsdata.diamond_to_rect(c['pix'])
    for y in range(24):
        for x in range(48):
            if rect[y][x]:
                out[(x, y)] = rect[y][x]
    if c['extra'] is not None:
        for y in range(c['eh']):
            for x in range(c['ew']):
                v = c['extra'][x + y * c['ew']]
                if v:
                    out[(c['ex'] - c['x'] + x, c['ey'] - c['y'] + y)] = v
    return out


def edge_distance(e, u, v):
    return (v, 1.0 - u, 1.0 - v, u)[e]


def along(e, u, v):
    return (u, v, u, v)[e]


def band(e, table):
    """The depth Westwood's fix-up reaches from edge e, by position along the edge (32 steps), in cells."""
    slope, fx = table[e]
    a = art('SLOPE%02d.TEM' % slope)
    b = art('RMPFX%02d.TEM' % fx)
    depth = [0.0] * 32
    for (x, y), v in b.items():
        if a.get((x, y)) == v:
            continue
        u, w = place(slope, x + 0.5, y + 1.0)
        d = edge_distance(e, u, w)
        if d > 0.6:
            continue
        i = min(31, int(along(e, u, w) * 32))
        depth[i] = max(depth[i], d)
    # The median of five steps, so the band is one ragged strip without single-pixel teeth, held to a
    # depth between a twelfth and three tenths of the cell.
    out = []
    for i in range(32):
        near = sorted(depth[max(0, i - 2):min(32, i + 3)])
        out.append(max(1.0 / 12.0, min(0.3, near[len(near) // 2])))
    return out


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    pal = tsdata.palette('TEM')
    foot = {e: band(e, FOOT) for e in range(4)}
    top = {e: band(e, TOP) for e in range(4)}
    for e in range(4):
        print('edge %s foot band mean depth %.2f, top band mean depth %.2f' % ('NESW'[e], sum(foot[e]) / 32, sum(top[e]) / 32))
    clear = tsdata.diamond_to_rect(tsdata.Tmp(tsdata.read('CLEAR01.TEM')).cells[0]['pix'])
    made = []
    for ramp in range(5, 13):
        a = art('SLOPE%02d.TEM' % ramp)
        h = LEVELS[ramp]
        level = [e for e in range(4) if h[e] == h[(e + 1) % 4]]
        top_row = min(0, min(y for (_, y) in a))
        rows = 24 - top_row
        for mm in range(1, 16):
            edges = [e for e in range(4) if mm >> e & 1]
            if not edges or any(e not in level for e in edges):
                continue
            im = Image.new('RGB', (48, rows), BLUE)
            res = Image.new('RGB', (48, rows), BLUE)
            src = Image.new('RGB', (48, rows), BLUE)
            black = 0
            for (x, y), v in a.items():
                u, w = place(ramp, x + 0.5, y + 1.0)
                takes = False
                for e in edges:
                    table = top if h[e] else foot
                    i = min(31, int(along(e, u, w) * 32))
                    if edge_distance(e, u, w) <= table[e][i]:
                        takes = True
                im.putpixel((x, y - top_row), BLACK if takes else WHITE)
                src.putpixel((x, y - top_row), pal[v])
                fy = max(0, min(22, int((u + w) * 12.0 - 0.5)))
                hs = tsdata.half_span(fy)
                fx = max(24 - hs, min(24 + hs - 1, int((u - w) * 24.0 + 24.0)))
                g = clear[fy][fx]
                res.putpixel((x, y - top_row), pal[g] if takes and g else pal[v])
                black += 1 if takes else 0
            name = 'alphfix%02d_%02d.png' % (ramp, mm)
            im.save(os.path.join(out, name))
            made.append((name, src, im, res, black, len(a)))
            print('%s %d x %d: %d of %d pixels take the flat ground' % (name, 48, rows, black, len(a)))
    if len(sys.argv) > 2:
        S = 4
        cw = 48 * S + 10
        ch = 36 * S + 18
        per_row = 3
        sheet = Image.new('RGB', (per_row * (3 * cw + 16) + 10, ((len(made) + per_row - 1) // per_row) * ch + 34), (38, 38, 38))
        d = ImageDraw.Draw(sheet)
        d.text((10, 4), 'alphfix<ramp>_<edges>: stock slope | mask (black: the flat ground beside the ramp is let in) | result with clear ground', fill=(255, 255, 255))
        d.text((10, 17), 'Edges: 1 N (upper right), 2 E (lower right), 4 S (lower left), 8 W (upper left). Bands measured from the stock rmpfx tiles.', fill=(200, 200, 200))
        for i, (name, src, im, res, black, total) in enumerate(made):
            x0 = 10 + (i % per_row) * (3 * cw + 16)
            y0 = 34 + (i // per_row) * ch
            d.text((x0, y0), name, fill=(170, 200, 255))
            for k, pic in enumerate((src, im, res)):
                sheet.paste(pic.resize((pic.width * S, pic.height * S), Image.NEAREST), (x0 + k * cw, y0 + 13))
        sheet.save(sys.argv[2])


if __name__ == '__main__':
    main()
