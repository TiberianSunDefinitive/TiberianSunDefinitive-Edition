"""Check each alphlat mask against its neighbour case, edge by edge.

A mask's number is its neighbour case: 1 = N (upper right edge), 2 = E (lower right), 4 = S (lower left),
8 = W (upper left); a set bit means that neighbour is the other ground. So along an edge whose bit is set the mask
should be black (the other ground carries on into the piece) and along an edge whose bit is clear it should be
white (the new ground carries on into the neighbour). This tool counts the pixels that say otherwise:

  edge pixels   the 24 outermost pixels of the edge (2 a row, 12 rows); "wrong" is black on an edge whose
                neighbour is the same ground, white on an edge whose neighbour is the other ground
  depth         how many rows the black reaches into the tile from an edge pixel, counted straight up or down
                (least, middle and greatest of the edge pixels that are black)
  zone          the share of the other ground in the strip make_masks.py reads (stockmask.edge_shares, depth
                0.22); "edges read as case N (DIFFERS)" on the mask sheet is this number against one half

An edge is flagged CONTRADICTS when 8 or more of its 24 edge pixels are wrong, and THIN when its neighbour is the
other ground, the edge pixels are black, but the zone is less than half the other ground.

Run: py -I edge_report.py <mask folder> [sheet.png]
The optional sheet shows every flagged mask with the pixels that contradict its case marked, and the piece next to
the neighbour that makes the contradiction visible.
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata, stockmask
from PIL import Image, ImageDraw

EDGES = (('N', 1, 'upper right'), ('E', 2, 'lower right'), ('S', 4, 'lower left'), ('W', 8, 'upper left'))
# Screen offset of the neighbour cell across each edge, in pixels.
STEP = {'N': (24, -12), 'E': (24, 12), 'S': (-24, 12), 'W': (-24, -12)}


def read_mask(path):
    """24 rows of 48: None outside the diamond, 1 white (new ground), 0 black (the ground it meets)."""
    im = Image.open(path).convert('RGB')
    if im.size != (48, 24):
        raise ValueError('%s is %dx%d, not 48x24' % ((path,) + im.size))
    px = im.load()
    rows = []
    for y in range(24):
        row = []
        for x in range(48):
            if not stockmask.in_diamond(x, y):
                row.append(None)
            else:
                r, g, b = px[x, y]
                row.append(1 if (r + g) / 2.0 >= 100 else 0)
        rows.append(row)
    return rows


def edge_pixels(name):
    """The 24 outermost pixels of an edge as (x, y, step): step is the row direction into the tile (+1 down, -1 up)."""
    out = []
    for y in (range(0, 12) if name in 'NW' else range(11, 23)):
        hs = tsdata.half_span(y)
        xs = (24 + hs - 1, 24 + hs - 2) if name in 'NE' else (24 - hs, 24 - hs + 1)
        for x in xs:
            out.append((x, y, 1 if name in 'NW' else -1))
    return out


def measure(rows, case):
    """Per edge: how many of its 24 edge pixels are black, and how many rows deep the black reaches from each
    (counted straight up or down into the tile)."""
    sh = [[None if v is None else float(v) for v in row] for row in rows]
    zone = stockmask.edge_shares(sh)          # share of the NEW ground near each edge
    res = {}
    for name, bit, _ in EDGES:
        other = bool(case & bit)              # the neighbour across this edge is the other ground
        black = 0
        depths = []
        marks = []
        for x, y, step in edge_pixels(name):
            n = 0
            cy = y
            while 0 <= cy < 24 and rows[cy][x] == 0:
                n += 1
                cy += step
            if n:
                black += 1
                depths.append(n)
            # A pixel that contradicts the case: black where the neighbour is the same ground (the whole run),
            # white edge pixel where the neighbour is the other ground.
            if not other:
                marks += [(x, y + k * step) for k in range(n)]
            elif n == 0:
                marks.append((x, y))
        depths.sort()
        res[name] = dict(other=other, black=black, wrong=(24 - black) if other else black,
                         depth_min=depths[0] if depths else 0, depth_max=depths[-1] if depths else 0,
                         depth_mid=depths[len(depths) // 2] if depths else 0,
                         zone_other=1.0 - zone[name], marks=marks)
    read = sum(bit for name, bit, _ in EDGES if res[name]['zone_other'] > 0.5)
    return res, read


def flags(res):
    """{edge: 'CONTRADICTS' or 'THIN'} (see the head of this file)."""
    out = {}
    for n, _, _ in EDGES:
        r = res[n]
        if r['wrong'] >= 8:
            out[n] = 'CONTRADICTS'
        elif r['other'] and r['zone_other'] < 0.5:
            out[n] = 'THIN'
    return out


def compose_scene(rows, edge, new_pix, base_pix, pal, scale):
    """The piece with the plain neighbour across `edge` (new ground if the case says the neighbour is the same
    ground, the other ground if it says the other), enlarged."""
    case_other = edge[1]
    new = tsdata.diamond_to_rect(new_pix)
    base = tsdata.diamond_to_rect(base_pix)
    dx, dy = STEP[edge[0]]
    w, h = 48 + 24, 24 + 12
    ox, oy = (0 if dx > 0 else 24), (12 if dy < 0 else 0)
    im = Image.new('RGB', (w, h), (38, 38, 38))
    px = im.load()
    for y in range(24):
        for x in range(48):
            if rows[y][x] is None:
                continue
            px[ox + dx + x, oy + dy + y] = pal[(base if case_other else new)[y][x]]
            px[ox + x, oy + y] = pal[new[y][x] if rows[y][x] else base[y][x]]
    return im.resize((w * scale, h * scale), Image.NEAREST)


def main():
    folder = sys.argv[1]
    all_res = {}
    print('mask       case reads  edge neighbour     black edge px  wrong  black depth (least/middle/most)  zone other  flag')
    for case in range(1, 16):
        path = os.path.join(folder, 'alphlat%02d.png' % case)
        if not os.path.isfile(path):
            print('alphlat%02d  missing' % case)
            continue
        rows = read_mask(path)
        res, read = measure(rows, case)
        all_res[case] = (rows, res, read)
        fl = flags(res)
        for name, bit, where in EDGES:
            r = res[name]
            depth = '-' if not r['black'] else '%d/%d/%d' % (r['depth_min'], r['depth_mid'], r['depth_max'])
            print('alphlat%02d  %2d   %2d%s    %s    %-12s  %2d of 24       %2d     %-31s  %3.0f%%        %s' % (
                case, case, read, ' ' if read == case else '*', name, 'other ground' if r['other'] else 'same ground',
                r['black'], r['wrong'], depth, 100.0 * r['zone_other'],
                (fl[name] + ' (' + where + ')') if name in fl else ''))
    if len(sys.argv) > 2:
        pal = tsdata.palette('TEM')
        sandp = tsdata.Tmp(tsdata.read('SANDY01.TEM')).cells[0]['pix']
        greenp = tsdata.Tmp(tsdata.read('GREEN01.TEM')).cells[0]['pix']
        items = [(case, name, bit) for case in sorted(all_res) for name, bit, _ in EDGES
                 if name in flags(all_res[case][1])]
        S = 6
        cw = 48 * S + 16
        rh = 36 * S + 44
        sheet = Image.new('RGB', (16 + cw + 72 * S + 16 + 520, 44 + max(1, len(items)) * rh), (38, 38, 38))
        d = ImageDraw.Draw(sheet)
        d.text((12, 6), 'alphlat masks: edges that do not follow the neighbour case (tools/latgen/edge_report.py)', fill=(255, 255, 255))
        d.text((12, 20), 'left: the mask, red = edge pixels that contradict the case. right: the piece (sand on grass) and the plain neighbour across that edge, made from the stock tiles', fill=(200, 200, 200))
        for i, (case, name, bit) in enumerate(items):
            rows, res, read = all_res[case]
            r = res[name]
            y = 44 + i * rh
            m = Image.new('RGB', (48, 24), (0, 0, 255))
            mp = m.load()
            for yy in range(24):
                for xx in range(48):
                    if rows[yy][xx] is not None:
                        mp[xx, yy] = (255, 255, 255) if rows[yy][xx] else (0, 0, 0)
            for xx, yy in r['marks']:
                mp[xx, yy] = (255, 40, 40)
            sheet.paste(m.resize((48 * S, 24 * S), Image.NEAREST), (16, y + 16))
            sheet.paste(compose_scene(rows, (name, bool(case & bit)), sandp, greenp, pal, S), (16 + cw, y + 16))
            where = [e[2] for e in EDGES if e[0] == name][0]
            tx = 16 + cw + 72 * S + 16
            lines = ['alphlat%02d: case %d, edges read as case %d. %s' % (case, case, read, flags(res)[name]),
                     'edge %s (%s): the neighbour is %s' % (name, where, 'the other ground (grass)' if r['other'] else 'the same ground (sand)'),
                     '%d of 24 edge pixels are black (grass), so %d contradict the case' % (r['black'], r['wrong']),
                     'the black is %d to %d rows deep (middle %d)' % (r['depth_min'], r['depth_max'], r['depth_mid']),
                     'other ground in the edge zone: %.0f%%' % (100.0 * r['zone_other'])]
            for k, t in enumerate(lines):
                d.text((tx, y + 20 + 16 * k), t, fill=(255, 220, 120) if k == 0 else (220, 220, 220))
        sheet.save(sys.argv[2])
        print('sheet: %s (%d edges)' % (sys.argv[2], len(items)))


if __name__ == '__main__':
    main()
