"""Make the 15 alphlat masks (48 x 24 PNG: blue outside the diamond, white the new ground, black the ground it meets).

Seven are taken from the owner's picture (docs/_triage/shots-owner-1203/lat_autogeneration_document.png, drawn at
twice tile size); the other eight are measured from the stock sand transition pieces (dlatNN) the way the engine's
ground blend reads them. The number is the neighbour mask of CellClass::Fixup_LAT: 1 = N (upper right edge),
2 = E (lower right), 4 = S (lower left), 8 = W (upper left); a set bit means that neighbour is the other ground.

Run: py -I make_masks.py <out folder> [sheet.png]
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata, stockmask
from PIL import Image, ImageDraw

PICTURE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'docs', '_triage', 'shots-owner-1203',
                       'lat_autogeneration_document.png')
# Top-left corner of each mask box in the picture (the blue rectangle, 96 x 48) and the case it shows.
OWNER = {5: (81, 357), 6: (195, 357), 12: (322, 357), 1: (92, 473), 9: (206, 473), 8: (333, 473), 3: (457, 473)}
BLUE, WHITE, BLACK = (0, 0, 255), (255, 255, 255), (0, 0, 0)


def in_diamond(x, y):
    return stockmask.in_diamond(x, y)


def from_picture(im, box):
    """Best aligned 48 x 24 reading of a box: returns (rows of 0/1/None, mismatched pixels, offset)."""
    best = None
    px = im.load()
    for oy in range(-3, 4):
        for ox in range(-3, 4):
            rows = []
            bad = 0
            for y in range(24):
                row = []
                for x in range(48):
                    r = g = b = 0
                    for sy in range(2):
                        for sx in range(2):
                            p = px[box[0] + ox + 2 * x + sx, box[1] + oy + 2 * y + sy]
                            r += p[0]; g += p[1]; b += p[2]
                    r /= 4.0; g /= 4.0; b /= 4.0
                    blue = b > 150 and r < 110 and g < 110
                    if in_diamond(x, y):
                        if blue:
                            bad += 1
                        row.append(1 if (r + g) / 2.0 >= 100 else 0)
                    else:
                        if not blue:
                            bad += 1
                        row.append(None)
                rows.append(row)
            if best is None or bad < best[1]:
                best = (rows, bad, (ox, oy))
    return best


def from_stock(case, pal, sc):
    t = tsdata.Tmp(tsdata.read('DLAT%02d.TEM' % (case + 1)))
    sh = stockmask.shares(t.cells[0]['pix'], sc)
    return [[None if v is None else (1 if v >= 0.5 else 0) for v in row] for row in sh]


def clean(rows):
    """Remove single-pixel specks (a pixel whose four neighbours inside the diamond all differ from it)."""
    out = [row[:] for row in rows]
    for y in range(24):
        for x in range(48):
            v = rows[y][x]
            if v is None:
                continue
            n = [rows[y + dy][x + dx] for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1))
                 if 0 <= y + dy < 24 and 0 <= x + dx < 48 and rows[y + dy][x + dx] is not None]
            if len(n) >= 3 and all(k != v for k in n):
                out[y][x] = 1 - v
    return out


def to_image(rows):
    im = Image.new('RGB', (48, 24), BLUE)
    px = im.load()
    for y in range(24):
        for x in range(48):
            if rows[y][x] is not None:
                px[x, y] = WHITE if rows[y][x] else BLACK
    return im


def edge_bits(rows):
    sh = [[None if v is None else float(v) for v in row] for row in rows]
    e = stockmask.edge_shares(sh)
    return sum((1 << k) for k, n in enumerate('NESW') if e[n] < 0.5), e


def compose(rows, fam_pix, base_pix, pal):
    fam = tsdata.diamond_to_rect(fam_pix)
    base = tsdata.diamond_to_rect(base_pix)
    im = Image.new('RGB', (48, 24), BLUE)
    px = im.load()
    for y in range(24):
        for x in range(48):
            if rows[y][x] is not None:
                px[x, y] = pal[fam[y][x] if rows[y][x] else base[y][x]]
    return im


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    pal = tsdata.palette('TEM')
    clear = stockmask.plain_counts(['CLEAR01.TEM'] + ['CLEAR01%s.TEM' % c for c in 'ABCDEFG'])
    sand = stockmask.plain_counts(['SANDY01.TEM'] + ['SANDY01%s.TEM' % c for c in 'ABCDEFG'])
    sc = stockmask.scores(sand, clear, pal)
    pic = Image.open(PICTURE).convert('RGB')
    masks = {}
    notes = {}
    for case in range(1, 16):
        if case in OWNER:
            rows, bad, off = from_picture(pic, OWNER[case])
            notes[case] = "owner's picture (box at %d,%d, shift %d,%d, %d edge pixels off)" % (OWNER[case] + off + (bad,))
        else:
            rows = from_stock(case, pal, sc)
            notes[case] = 'measured from stock dlat%02d' % (case + 1)
        rows = clean(rows)
        bits, e = edge_bits(rows)
        notes[case] += '; edges read as case %d' % bits + ('' if bits == case else ' (DIFFERS)')
        masks[case] = rows
        to_image(rows).save(os.path.join(out, 'alphlat%02d.png' % case))
        print('alphlat%02d: %s' % (case, notes[case]))
    if len(sys.argv) > 2:
        sandp = tsdata.Tmp(tsdata.read('SANDY01.TEM')).cells[0]['pix']
        greenp = tsdata.Tmp(tsdata.read('GREEN01.TEM')).cells[0]['pix']
        clearp = tsdata.Tmp(tsdata.read('CLEAR01.TEM')).cells[0]['pix']
        S = 5
        cw, ch = 48 * S + 12, 24 * S + 34
        sheet = Image.new('RGB', (4 * cw + 12, 15 * ch + 40), (38, 38, 38))
        d = ImageDraw.Draw(sheet)
        d.text((12, 6), 'alphlat01-15: mask | sand on grass | sand on clear | stock dlat piece (for comparison)', fill=(255, 255, 255))
        d.text((12, 20), 'white = new ground, black = the ground it meets. Bits: 1 N (upper right), 2 E (lower right), 4 S (lower left), 8 W (upper left).', fill=(200, 200, 200))
        for i, case in enumerate(range(1, 16)):
            y = 40 + i * ch
            d.text((12, y), 'alphlat%02d  %s' % (case, notes[case]), fill=(255, 220, 120) if case in OWNER else (170, 200, 255))
            stock = tsdata.Tmp(tsdata.read('DLAT%02d.TEM' % (case + 1))).cells[0]['pix']
            ims = [to_image(masks[case]), compose(masks[case], sandp, greenp, pal), compose(masks[case], sandp, clearp, pal),
                   compose([[None if v is None else 1 for v in row] for row in masks[case]], stock, stock, pal)]
            for k, im in enumerate(ims):
                sheet.paste(im.resize((48 * S, 24 * S), Image.NEAREST), (12 + k * cw, y + 14))
        sheet.save(sys.argv[2])


if __name__ == '__main__':
    main()
