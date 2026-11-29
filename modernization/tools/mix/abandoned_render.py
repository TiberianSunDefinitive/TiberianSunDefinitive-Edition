"""Preview rendering for the abandoned-asset sweep (read only on every game file).

Decodes Tiberian Sun SHP (every compression mode), TMP (isometric tiles) and PCX, loads
palettes straight from the game archives through mix_index.json, and writes frame sheets
as PNG. It never writes outside modernization/assets/abandoned.

  load_palette(name, container=None)  -> list of 256 (r, g, b)
  read_record(container, ident)       -> (record, bytes)  (sha1 checked)
  shp_sheet(data, pal, out_png, title)
  tmp_sheet(data, pal, out_png, title)
  pcx_preview(data, out_png)
"""
import hashlib, json, math, os, struct, sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import abandoned_lib as L

ROOT = r'C:\Westwood\SUN'
ALLOWED = os.path.normcase(os.path.abspath(os.path.join(ROOT, r'modernization\assets\abandoned')))
INDEX = os.path.join(ALLOWED, '_index', 'mix_index.json')

_recs = None


def records():
    global _recs
    if _recs is None:
        _recs = json.load(open(INDEX))['records']
    return _recs


def find(container, ident):
    t = ident.strip().upper()
    if len(t) == 8 and all(c in '0123456789ABCDEF' for c in t):
        fid = t
    else:
        fid = '%08X' % L.tsid(ident)
    cands = [r for r in records() if r['id'] == fid]
    if container == 'auto':
        return next((r for r in cands if not r.get('overridden_by')), cands[0] if cands else None)
    return next((r for r in cands if r['container'].upper() == container.upper()), None)


def read_record(container, ident):
    r = find(container, ident)
    if r is None:
        raise KeyError('%s %s not in index' % (container, ident))
    data = L.Src(os.path.join(ROOT, r['top_file'])).read(r['offset'], r['size'])
    if r.get('sha1') and not r['sha1'].startswith('head:') and hashlib.sha1(data).hexdigest() != r['sha1']:
        raise SystemExit('sha1 mismatch %s %s' % (container, ident))
    return r, data


PAL_HOME = {'SIDEBAR.PAL': 'TIBSUN.MIX/SIDEC01.MIX'}


def load_palette(name, container=None):
    container = container or PAL_HOME.get(name.upper(), 'auto')
    _, d = read_record(container, name)
    return [(min(255, d[i * 3] * 255 // 63), min(255, d[i * 3 + 1] * 255 // 63), min(255, d[i * 3 + 2] * 255 // 63))
            for i in range(256)]


def safe_path(p):
    a = os.path.normcase(os.path.abspath(p))
    if not a.startswith(ALLOWED):
        raise SystemExit('refusing to write outside ' + ALLOWED)
    return p


# ---------------------------------------------------------------- SHP

def decode_shp(d):
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    frames = []
    for i in range(n):
        x, y, w, h, flags, r, g, b, a, res, off = struct.unpack_from('<4HI4BII', d, 8 + i * 24)
        pix = bytearray(w * h)
        if w and h and off:
            mode = flags & 3
            if mode in (2, 3):
                p = off
                for row in range(h):
                    ln = struct.unpack_from('<H', d, p)[0]
                    q, end, col = p + 2, p + ln, 0
                    while q < end and col < w:
                        v = d[q]; q += 1
                        if v == 0 and mode == 3:
                            col += d[q]; q += 1
                        else:
                            pix[row * w + col] = v; col += 1
                    p = end
            else:
                pix[:] = d[off:off + w * h].ljust(w * h, b'\0')
        frames.append(dict(x=x, y=y, w=w, h=h, pix=pix))
    return W, H, frames


def _grid(n, cw, ch, max_w=1800):
    limit = max(1, min(n, max_w // max(cw, 1)))
    square = int(math.ceil(math.sqrt(n * ch * 1.6 / max(cw, 1))))
    cols = max(1, min(limit, square if n > 4 else n))
    rows = int(math.ceil(n / cols))
    return cols, rows


def _sheet(cells, cw, ch, scale, title, out_png, bg=(92, 92, 100), lab=True):
    n = len(cells)
    cols, rows = _grid(n, cw * scale + 4, ch * scale + 14)
    CW, CH = cw * scale + 4, ch * scale + (14 if lab else 4)
    top = 18 if title else 0
    W = max(cols * CW, 8 * len(title or '') // 1 + 8 if title else 0)
    img = Image.new('RGB', (W, top + rows * CH), (24, 24, 28))
    dr = ImageDraw.Draw(img)
    if title:
        dr.text((4, 3), title, fill=(230, 230, 230))
    for k, (label, im) in enumerate(cells):
        cx, cy = (k % cols) * CW, top + (k // cols) * CH
        cell = Image.new('RGB', (cw, ch), bg)
        cell.paste(im, (0, 0), im)
        cell = cell.resize((cw * scale, ch * scale), Image.NEAREST)
        img.paste(cell, (cx + 2, cy + 2))
        if lab:
            dr.text((cx + 3, cy + ch * scale + 2), str(label), fill=(200, 200, 120))
    img.save(safe_path(out_png))
    return img.size


def _frame_rgba(W, H, f, pal, shadow=False):
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    px = im.load()
    for yy in range(f['h']):
        for xx in range(f['w']):
            v = f['pix'][yy * f['w'] + xx]
            if v:
                X, Y = f['x'] + xx, f['y'] + yy
                if 0 <= X < W and 0 <= Y < H:
                    px[X, Y] = (0, 0, 0, 140) if shadow and v == 1 else pal[v] + (255,)
    return im


def shp_sheet(data, pal, out_png, title='', frames=None, scale=None, shadow_half=False):
    W, H, fr = decode_shp(data)
    idx = list(range(len(fr))) if frames is None else [i for i in frames if i < len(fr)]
    if scale is None:
        scale = 3 if max(W, H) <= 32 else 2 if max(W, H) <= 100 else 1
    half = len(fr) // 2
    cells = [(i, _frame_rgba(W, H, fr[i], pal, shadow_half and i >= half)) for i in idx]
    if not cells:
        return None
    return _sheet(cells, W, H, scale, title, out_png)


# ---------------------------------------------------------------- TMP

def decode_tmp(d):
    bx, by, bw, bh = struct.unpack_from('<4I', d, 0)
    offs = struct.unpack_from('<%dI' % (bx * by), d, 16)
    tiles = []
    for o in offs:
        if o == 0:
            tiles.append(None); continue
        x, y, eo, zo, ezo, xe, ye, cxe, cye, flags = struct.unpack_from('<iiiiiiiiiI', d, o)
        height, land, ramp = d[o + 40], d[o + 41], d[o + 42]
        img = d[o + 52:o + 52 + bw * bh // 2]
        extra = None
        if flags & 1 and cxe > 0 and cye > 0:
            extra = (xe, ye, cxe, cye, d[o + eo:o + eo + cxe * cye])
        tiles.append(dict(x=x, y=y, height=height, land=land, ramp=ramp, img=img, extra=extra))
    return bx, by, bw, bh, tiles


def tmp_image(d, pal):
    bx, by, bw, bh, tiles = decode_tmp(d)
    pts = []
    for t in tiles:
        if not t: continue
        pts.append((t['x'], t['y'] - t['height'] * bh // 2, t['x'] + bw, t['y'] - t['height'] * bh // 2 + bh))
        if t['extra']:
            xe, ye, cxe, cye, _ = t['extra']
            pts.append((xe, ye - t['height'] * bh // 2, xe + cxe, ye - t['height'] * bh // 2 + cye))
    if not pts:
        return Image.new('RGBA', (bw, bh), (0, 0, 0, 0))
    x0, y0 = min(p[0] for p in pts), min(p[1] for p in pts)
    x1, y1 = max(p[2] for p in pts), max(p[3] for p in pts)
    im = Image.new('RGBA', (x1 - x0, y1 - y0), (0, 0, 0, 0))
    px = im.load()
    for t in tiles:
        if not t: continue
        ox, oy = t['x'] - x0, t['y'] - t['height'] * bh // 2 - y0
        p = 0
        half = bh // 2
        for row in range(bh):
            w = 4 + 4 * row if row < half else 4 * (bh - row) - 4
            if w <= 0: continue
            sx = (bw - w) // 2
            for c in range(w):
                if p >= len(t['img']): break
                v = t['img'][p]; p += 1
                if v:
                    px[ox + sx + c, oy + row] = pal[v] + (255,)
        if t['extra']:
            xe, ye, cxe, cye, buf = t['extra']
            ex, ey = xe - x0, ye - t['height'] * bh // 2 - y0
            for yy in range(cye):
                for xx in range(cxe):
                    k = yy * cxe + xx
                    if k < len(buf) and buf[k]:
                        px[ex + xx, ey + yy] = pal[buf[k]] + (255,)
    return im


def tmp_sheet(items, pal, out_png, title='', scale=2):
    """items: list of (label, bytes)."""
    ims = [(lab, tmp_image(d, pal)) for lab, d in items]
    cw = max(i.size[0] for _, i in ims); ch = max(i.size[1] for _, i in ims)
    cells = []
    for lab, im in ims:
        c = Image.new('RGBA', (cw, ch), (0, 0, 0, 0)); c.paste(im, (0, ch - im.size[1])); cells.append((lab, c))
    return _sheet(cells, cw, ch, scale, title, out_png)


# ---------------------------------------------------------------- PCX

def pcx_preview(data, out_png):
    import io
    im = Image.open(io.BytesIO(data))
    im.convert('RGB').save(safe_path(out_png))
    return im.size
