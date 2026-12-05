"""Make the slope masks alphslop01.png to alphslop20.png (ground on slopes; NN = ramp type, as ramp.hh numbers them).

Each mask has the format of a corner fix-up mask (make_fix_masks.py): 48 wide, the diamond's 24 rows at the bottom and
the rows of the stock slope tile's raised art above them; blue exactly where the stock temperate slope SLOPENN.TEM has
no art. White is the ground laid on the slope, black where the slope keeps its own art. The split is the one the owner
drew beside the slopes in his picture (docs/_triage/shots-owner-1203/lat_autogeneration_document.png, part #2): the
example of neighbour case 3 (the other ground to the north and east, so the slope's right side keeps its art).

- Seventeen masks are read from the owner's boxes: the outline is taken from the stock art (the boxes are drawn at a
  little over twice tile size and are not pixel exact), each art pixel takes the colour of the owner's box at the same
  place; an art pixel that falls on blue in the owner's box takes the geometric split (below), and the report counts them.
- alphslop13 (the owner's box is empty: the stock slope13 has no diamond art, only a 4 x 2 extra image) and
  alphslop19 / 20 (the owner's boxes are coloured height bands) are derived from the slope geometry: alphlat03 carried
  onto the slope, as the engine does for every case without a slope mask (latgen.h Carry_Mask).

Run: py -I make_slope_masks.py <alphlat folder> <out folder> [sheet.png]
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata
from PIL import Image, ImageDraw

PICTURE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'docs', '_triage', 'shots-owner-1203',
                       'lat_autogeneration_document.png')
# rampcorners.h Levels: corner heights of ramp types 1 to 20 at map corners (0,0) (1,0) (1,1) (0,1).
LEVELS = {1: (0, 1, 1, 0), 2: (0, 0, 1, 1), 3: (1, 0, 0, 1), 4: (1, 1, 0, 0),
          5: (0, 0, 1, 0), 6: (0, 0, 0, 1), 7: (1, 0, 0, 0), 8: (0, 1, 0, 0),
          9: (0, 1, 1, 1), 10: (1, 0, 1, 1), 11: (1, 1, 0, 1), 12: (1, 1, 1, 0),
          13: (0, 1, 2, 1), 14: (1, 0, 1, 2), 15: (2, 1, 0, 1), 16: (1, 2, 1, 0),
          17: (0, 1, 0, 1), 18: (1, 0, 1, 0), 19: (0, 1, 0, 1), 20: (1, 0, 1, 0)}
DERIVED = (13, 19, 20)
EXAMPLE_CASE = 3
BLUE, WHITE, BLACK = (0, 0, 255), (255, 255, 255), (0, 0, 0)
# The owner's boxes (outer rectangle with its border, as found by colour), by ramp type.
BOXES = {1: (562, 715, 101, 54), 2: (671, 714, 101, 54), 3: (779, 714, 102, 85), 4: (888, 714, 102, 84),
         5: (998, 714, 99, 51), 6: (562, 804, 101, 54), 7: (671, 804, 101, 89), 8: (780, 805, 101, 54),
         9: (888, 804, 103, 55), 10: (1003, 804, 102, 88), 11: (560, 899, 103, 77), 12: (671, 899, 102, 77),
         13: (779, 899, 99, 55), 14: (888, 898, 102, 78), 15: (1003, 898, 103, 110), 16: (559, 1009, 102, 78),
         17: (669, 1014, 103, 54), 18: (779, 1014, 101, 77), 19: (888, 1014, 103, 55), 20: (1003, 1014, 101, 77)}


def height(ramp, u, v):
    h = LEVELS[ramp]
    return h[0] * (1 - u) * (1 - v) + h[1] * u * (1 - v) + h[2] * u * v + h[3] * (1 - u) * v


def place(ramp, px, py):
    """latgen.h Ramp_Place: the place (u, v) of the ground a ramp tile shows at the pixel centre (px, py)."""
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


def flat_pixel(u, v):
    """latgen.h Flat_Pixel."""
    import math
    y = max(0, min(22, int(math.floor((u + v) * 12.0 - 0.5))))
    hs = tsdata.half_span(y)
    x = max(24 - hs, min(24 + hs - 1, int(math.floor((u - v) * 24.0 + 24.0))))
    return x, y


def slope_box(n):
    """(top, rows, {(x, row): palette index}) of the stock temperate slope n, rows counted from the box's top."""
    c = tsdata.Tmp(tsdata.read('SLOPE%02d.TEM' % n)).cells[0]
    has_extra = c['extra'] is not None and c['ew'] > 0 and c['eh'] > 0
    oy = (c['ey'] - c['y']) if has_extra else 0
    top = min(oy, 0)
    rows = 24 - top
    art = {}
    rect = tsdata.diamond_to_rect(c['pix'])
    for y in range(24):
        for x in range(48):
            if rect[y][x]:
                art[(x, y - top)] = rect[y][x]
    if has_extra:
        ox = c['ex'] - c['x']
        for y in range(c['eh']):
            for x in range(c['ew']):
                v = c['extra'][x + y * c['ew']]
                bx, by = ox + x, oy + y - top
                if v and 0 <= bx < 48 and 0 <= by < rows:
                    art[(bx, by)] = v
    return top, rows, art


def read_flat(path):
    im = Image.open(path).convert('RGB')
    px = im.load()
    return [[(1 if sum(px[x, y]) >= 3 * 128 else 0) if px[x, y] != BLUE else None for x in range(48)] for y in range(24)]


def carried(n, top, art, flat):
    out = {}
    for (x, by) in art:
        u, v = place(n, x + 0.5, by + top + 1.0)
        fx, fy = flat_pixel(u, v)
        out[(x, by)] = 1 if flat[fy][fx] else 0
    return out


def from_owner(pic, n, art, geo):
    """Each art pixel takes the owner's colour at the same place of his box; an art pixel that falls on blue there
    (the owner's outline is not the stock art's pixel for pixel) takes the geometric split. Returns (mask, art pixels on blue)."""
    bx, by, bw, bh = BOXES[n]
    px = pic.load()
    # The drawn mask inside the box: the extent of its white and black pixels.
    xs, ys = [], []
    for y in range(by + 2, by + bh - 2):
        for x in range(bx + 2, bx + bw - 2):
            r, g, b = px[x, y]
            if not (b > 150 and r < 110 and g < 110):
                xs.append(x)
                ys.append(y)
    ax = [k[0] for k in art]
    ay = [k[1] for k in art]
    ax0, ax1, ay0, ay1 = min(ax), max(ax) + 1, min(ay), max(ay) + 1
    px0, px1, py0, py1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    sx = (px1 - px0) / float(ax1 - ax0)
    sy = (py1 - py0) / float(ay1 - ay0)
    out = {}
    on_blue = 0
    for (x, y) in art:
        cx = px0 + (x - ax0 + 0.5) * sx
        cy = py0 + (y - ay0 + 0.5) * sy
        p = px[int(cx), int(cy)]
        if p[2] > 150 and p[0] < 110 and p[1] < 110:
            on_blue += 1
            out[(x, y)] = geo[(x, y)]
            continue
        best = None
        for r in range(0, 1):
            for dy in range(-r, r + 1):
                for dx in range(-r, r + 1):
                    if max(abs(dx), abs(dy)) != r:
                        continue
                    p = px[int(cx) + dx, int(cy) + dy]
                    if p[2] > 150 and p[0] < 110 and p[1] < 110:
                        continue
                    best = p
                    break
                if best is not None:
                    break
            if best is not None:
                break
        out[(x, y)] = 1 if best is not None and (best[0] + best[1]) / 2.0 >= 100 else 0
    return out, on_blue


def clean(mask):
    """Remove single-pixel specks (a pixel whose four art neighbours all differ from it)."""
    out = dict(mask)
    for (x, y), v in mask.items():
        n = [mask[k] for k in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)) if k in mask]
        if len(n) >= 3 and all(k != v for k in n):
            out[(x, y)] = 1 - v
    return out


def to_image(rows, mask):
    im = Image.new('RGB', (48, rows), BLUE)
    px = im.load()
    for (x, y), v in mask.items():
        px[x, y] = WHITE if v else BLACK
    return im


def main():
    flat_dir, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    flat = read_flat(os.path.join(flat_dir, 'alphlat%02d.png' % EXAMPLE_CASE))
    pic = Image.open(PICTURE).convert('RGB')
    pal = tsdata.palette('TEM')
    rows_of = {}
    notes = {}
    masks = {}
    for n in range(1, 21):
        top, rows, art = slope_box(n)
        rows_of[n] = (top, rows, art)
        geo = carried(n, top, art, flat)
        if n in DERIVED or not art:
            mask = geo
            notes[n] = 'derived: alphlat03 carried onto the slope geometry'
        else:
            mask, on_blue = from_owner(pic, n, art, geo)
            mask = clean(mask)
            agree = sum(1 for k in art if mask[k] == geo[k])
            notes[n] = "owner's picture (%d of %d art pixels fell on blue there and take the geometric split); agrees with alphlat03 carried: %d%%" % (
                on_blue, len(art), round(100.0 * agree / max(1, len(art))))
        white = sum(mask.values())
        notes[n] += '; %d art pixels, %d white' % (len(art), white)
        masks[n] = mask
        to_image(rows, mask).save(os.path.join(out, 'alphslop%02d.png' % n))
        print('alphslop%02d (%d x %d, top %d): %s' % (n, 48, rows, top, notes[n]))
    if len(sys.argv) > 3:
        S = 4
        cw, ch = 48 * S + 16, 48 * S + 30
        cols = 4
        sheet = Image.new('RGB', (12 + cols * cw, 52 + 20 * ch), (38, 38, 38))
        d = ImageDraw.Draw(sheet)
        d.text((12, 6), 'alphslop01-20: mask | owner box (scaled) | stock slope | sand laid by the mask (flat colours, the game adds the slope light)', fill=(255, 255, 255))
        d.text((12, 22), 'white = ground laid on the slope, black = the slope keeps its art, blue = no art. Example case 3 (other ground north + east).', fill=(200, 200, 200))
        sand = tsdata.diamond_to_rect(tsdata.Tmp(tsdata.read('SANDY01.TEM')).cells[0]['pix'])
        for i, n in enumerate(range(1, 21)):
            top, rows, art = rows_of[n]
            y = 44 + i * ch
            d.text((12, y), 'alphslop%02d  %s' % (n, notes[n]), fill=(170, 200, 255) if n in DERIVED else (255, 220, 120))
            m = to_image(rows, masks[n])
            bx, by, bw, bh = BOXES[n]
            owner = pic.crop((bx, by, bx + bw, by + bh))
            stock = Image.new('RGB', (48, rows), BLUE)
            sp = stock.load()
            laid = Image.new('RGB', (48, rows), BLUE)
            lp = laid.load()
            for (x, yy), v in art.items():
                sp[x, yy] = pal[v]
                if masks[n][(x, yy)]:
                    u, w = place(n, x + 0.5, yy + top + 1.0)
                    fx, fy = flat_pixel(u, w)
                    lp[x, yy] = pal[sand[fy][fx]]
                else:
                    lp[x, yy] = pal[v]
            ims = [m.resize((48 * S, rows * S), Image.NEAREST), owner.resize((48 * S, int(48 * S * bh / float(bw))), Image.NEAREST),
                   stock.resize((48 * S, rows * S), Image.NEAREST), laid.resize((48 * S, rows * S), Image.NEAREST)]
            for k, im in enumerate(ims):
                im = im.crop((0, 0, im.width, min(im.height, ch - 18)))
                sheet.paste(im, (12 + k * cw, y + 14))
        sheet.save(sys.argv[3])


if __name__ == '__main__':
    main()
