"""Draw stock tiles for study sheets (read only)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata
from PIL import Image, ImageDraw


def tile_image(tmp, pal, cell=0, bg=(0, 0, 255)):
    """One cell of a tile file with its extra image, as (image, x of diamond, y of diamond)."""
    c = tmp.cells[cell]
    if c is None:
        return Image.new('RGB', (48, 24), bg), 0, 0
    x0, y0, x1, y1 = c['x'], c['y'], c['x'] + 48, c['y'] + 24
    if c['extra'] is not None:
        x0 = min(x0, c['ex']); y0 = min(y0, c['ey'])
        x1 = max(x1, c['ex'] + c['ew']); y1 = max(y1, c['ey'] + c['eh'])
    im = Image.new('RGB', (x1 - x0, y1 - y0), bg)
    px = im.load()
    rect = tsdata.diamond_to_rect(c['pix'])
    for y in range(24):
        for x in range(48):
            v = rect[y][x]
            if v is not None:
                px[c['x'] - x0 + x, c['y'] - y0 + y] = pal[v]
    if c['extra'] is not None:
        for y in range(c['eh']):
            for x in range(c['ew']):
                v = c['extra'][x + y * c['ew']]
                if v != 0:
                    px[c['ex'] - x0 + x, c['ey'] - y0 + y] = pal[v]
    return im, c['x'] - x0, c['y'] - y0


def sheet(rows, pal, scale=4, pad=6, label_h=12):
    """rows: list of (label, [(name, Tmp)]). Returns an image."""
    cell_w = 48 * scale + pad
    cell_h = 60 * scale + label_h + pad
    width = max(len(r[1]) for r in rows) * cell_w + pad + 90
    im = Image.new('RGB', (width, len(rows) * cell_h + pad), (40, 40, 40))
    d = ImageDraw.Draw(im)
    for ry, (label, tiles) in enumerate(rows):
        d.text((4, ry * cell_h + 4), label, fill=(255, 255, 255))
        for i, (name, tmp) in enumerate(tiles):
            if tmp is None:
                continue
            t, _, _ = tile_image(tmp, pal)
            t = t.resize((t.width * scale, t.height * scale), Image.NEAREST)
            x = 90 + i * cell_w
            y = ry * cell_h + label_h
            im.paste(t, (x, y))
            d.text((x, ry * cell_h), name, fill=(200, 200, 200))
    return im


if __name__ == '__main__':
    out = sys.argv[1]
    th = tsdata.theatre('TEMPERATE')
    pal = tsdata.palette('TEM')
    def load(n):
        d = tsdata.read(n)
        return tsdata.Tmp(d) if d else None
    rows = [('plain', [(n, load(n + '.TEM')) for n in ['CLEAR01', 'CLEAR01A', 'CLEAR01B', 'SANDY01', 'SANDY01A', 'GREEN01', 'GREEN01A', 'RUFF01']])]
    for pre in ['DLAT', 'GLAT', 'CLAT']:
        rows.append((pre + ' 1-8', [('%s%02d' % (pre, i), load('%s%02d.TEM' % (pre, i))) for i in range(1, 9)]))
        rows.append((pre + ' 9-16', [('%s%02d' % (pre, i), load('%s%02d.TEM' % (pre, i))) for i in range(9, 17)]))
    rows.append(('SLOPE 1-10', [('S%02d' % i, load('SLOPE%02d.TEM' % i)) for i in range(1, 11)]))
    rows.append(('SLOPE 11-20', [('S%02d' % i, load('SLOPE%02d.TEM' % i)) for i in range(11, 21)]))
    rows.append(('RMPFX 1-12', [('R%02d' % i, load('RMPFX%02d.TEM' % i)) for i in range(1, 13)]))
    sheet(rows, pal, scale=3).save(out)
    for n in ['SLOPE01', 'SLOPE05', 'SLOPE09', 'SLOPE13', 'SLOPE17', 'RMPFX01', 'DLAT02', 'SANDY01', 'GREEN01', 'CLEAR01']:
        t = load(n + '.TEM')
        c = t.cells[0]
        print(n, t.cx, t.cy, t.w, t.h, {k: c[k] for k in ['x', 'y', 'ex', 'ey', 'ew', 'eh', 'flags', 'height', 'tile_type', 'ramp', 'extra_off', 'z_off', 'extra_z_off']}, len(t.data))
