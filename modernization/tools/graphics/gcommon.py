"""Shared helpers for the graphics extractor. Read-only on game data."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import struct, zlib, re, os, glob, pickle, sys, collections, hashlib

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid  # noqa

GAME = r'C:\Westwood\SUN'
MIXINI = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix')


# ---------- PNG ----------
def _chunk(t, data):
    c = struct.pack('>I', len(data)) + t + data
    return c + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)


def write_png(path, w, h, raw_rows, ctype):
    """raw_rows: bytes of h rows, each already w*bpp bytes. ctype 6 = RGBA, 0 = gray."""
    bpp = 4 if ctype == 6 else 1
    stride = w * bpp
    buf = bytearray()
    for y in range(h):
        buf.append(0)
        buf += raw_rows[y * stride:(y + 1) * stride]
    out = (b'\x89PNG\r\n\x1a\n' + _chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, ctype, 0, 0, 0)) +
           _chunk(b'IDAT', zlib.compress(bytes(buf), 6)) + _chunk(b'IEND', b''))
    with open(path, 'wb') as f:
        f.write(out)


def pal_from_bytes(d):
    return [(d[i * 3] * 255 // 63, d[i * 3 + 1] * 255 // 63, d[i * 3 + 2] * 255 // 63) for i in range(256)]


# ---------- sniffing ----------
def sniff(d):
    if len(d) < 8:
        return 'tiny'
    if d[:15] == b'Voxel Animation':
        return 'VXL'
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    if z == 0 and 0 < W < 2000 and 0 < H < 2000 and 0 < n < 5000 and len(d) >= 8 + 24 * n:
        return 'SHP'
    if len(d) >= 16:
        bx, by, cx, cy = struct.unpack_from('<4i', d, 0)
        if cx == 48 and cy == 24 and 0 < bx < 64 and 0 < by < 64 and len(d) >= 16 + 4 * bx * by:
            return 'TMP'
    if d[0] == 10 and d[1] == 5 and d[2] == 1 and d[3] == 8:
        return 'PCX'
    if len(d) == 768 and max(d) <= 63:
        return 'PAL'
    if len(d) in (88, 104, 120) or (len(d) >= 24 and d[:16].rstrip(b'\0').isalnum() and False):
        return 'HVA?'
    return 'other'


# ---------- SHP ----------
def read_shp(d):
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    frames = []
    for i in range(n):
        x, y, w, h, flags, r, g, b, a, res, off = struct.unpack_from('<4HI4BII', d, 8 + i * 24)
        pix = bytearray(w * h)
        ok = True
        try:
            if w and h and off:
                if flags & 2:
                    p = off
                    for row in range(h):
                        ln = struct.unpack_from('<H', d, p)[0]
                        q = p + 2
                        end = p + ln
                        col = 0
                        while q < end and col < w:
                            v = d[q]
                            q += 1
                            if v == 0:
                                cnt = d[q]
                                q += 1
                                col += cnt
                            else:
                                pix[row * w + col] = v
                                col += 1
                        p = end
                else:
                    pix[:] = d[off:off + w * h]
        except Exception:
            ok = False
        frames.append(dict(x=x, y=y, w=w, h=h, flags=flags, pix=pix, ok=ok, off=off))
    return W, H, frames


def shp_frame_rgba_mask(f, pal, want_mask):
    w, h = f['w'], f['h']
    rgba = bytearray(w * h * 4)
    mask = bytearray(w * h) if want_mask else None
    pix = f['pix']
    for i in range(w * h):
        v = pix[i]
        if v:
            r, g, b = pal[v]
            j = i * 4
            rgba[j] = r; rgba[j + 1] = g; rgba[j + 2] = b; rgba[j + 3] = 255
            if want_mask and 16 <= v <= 31:
                mask[i] = min(255, (v - 15) * 16)
    return rgba, mask


# ---------- PCX ----------
def read_pcx(d):
    xmin, ymin, xmax, ymax = struct.unpack_from('<4H', d, 4)
    w, h = xmax - xmin + 1, ymax - ymin + 1
    bpl = struct.unpack_from('<H', d, 66)[0]
    p = 128
    pix = bytearray()
    for _ in range(h):
        row = bytearray()
        while len(row) < bpl:
            b = d[p]; p += 1
            if b >= 0xC0:
                row += bytes([d[p]]) * (b & 0x3F); p += 1
            else:
                row.append(b)
        pix += row[:w]
    pal = [tuple(d[len(d) - 768 + i * 3:len(d) - 768 + i * 3 + 3]) for i in range(256)] if d[len(d) - 769] == 12 else None
    return w, h, pix, pal


# ---------- TMP (TS isometric tile set) ----------
def _rows(pattern):
    return pattern


PATTERN_A = [4 * (r + 1) for r in range(12)] + [4 * (12 - r) for r in range(12)]          # 624 px, 24 rows
PATTERN_B = [4 * (r + 1) for r in range(11)] + [48] + [4 * (11 - r) for r in range(11)] + [0]   # 576 px, 24 rows (last empty)


def read_tmp(d):
    bx, by, cx, cy = struct.unpack_from('<4i', d, 0)
    offs = struct.unpack_from('<%di' % (bx * by), d, 16)
    tiles = []
    stats = collections.Counter()
    for idx, o in enumerate(offs):
        if o == 0 or o + 52 > len(d):
            tiles.append(None); continue
        x, y, extra_ofs, z_ofs, extra_z_ofs, x_extra, y_extra, cx_extra, cy_extra, flags = struct.unpack_from('<9iI', d, o)
        height, land, slope = d[o + 40], d[o + 41], d[o + 42]
        end = (o + z_ofs) if 52 < z_ofs < 4000 else ((o + extra_ofs) if 52 < extra_ofs < 4000 else None)
        D = (end - (o + 52)) if end else None
        pat = None
        for p in (PATTERN_A, PATTERN_B):
            if D is None or sum(p) == D:
                pat = p; break
        if pat is None:
            stats['badsize'] += 1
            tiles.append(dict(bad=True, D=D)); continue
        pw, ph = cx, len(pat)
        # canvas covers diamond plus extra image; origin = diamond top-left
        ex0, ey0, ew, eh = 0, 0, 0, 0
        has_extra = bool(flags & 1) and 0 < cx_extra < 200 and 0 < cy_extra < 200 and 52 < extra_ofs < 8000
        left = min(0, x_extra - x) if has_extra else 0
        top = min(0, y_extra - y) if has_extra else 0
        right = max(pw, (x_extra - x) + cx_extra) if has_extra else pw
        bottom = max(ph, (y_extra - y) + cy_extra) if has_extra else ph
        W, H = right - left, bottom - top
        pix = bytearray(W * H)
        zpix = bytearray(W * H) if 52 < z_ofs < 4000 else None
        p = o + 52
        zp = o + z_ofs
        for r, wr in enumerate(pat):
            x0 = (pw - wr) // 2 - left
            row = (r - top) * W + x0
            pix[row:row + wr] = d[p:p + wr]
            if zpix is not None:
                zpix[row:row + wr] = d[zp:zp + wr]
                zp += wr
            p += wr
        if has_extra:
            ox = (x_extra - x) - left
            oy = (y_extra - y) - top
            p = o + extra_ofs
            zp = o + extra_z_ofs
            for r in range(cy_extra):
                seg = d[p:p + cx_extra]
                base = (oy + r) * W + ox
                for c, v in enumerate(seg):
                    if v:
                        pix[base + c] = v
                        if zpix is not None and 52 < extra_z_ofs < 8000:
                            zpix[base + c] = d[zp + c]
                p += cx_extra
                zp += cx_extra
        stats['ok'] += 1
        tiles.append(dict(x=x, y=y, w=W, h=H, pix=pix, height=height, land=land, slope=slope, flags=flags,
                          origin=(-left, -top), pattern='A' if pat is PATTERN_A else 'B', extra=has_extra))
    return bx, by, cx, cy, tiles, stats


# ---------- VXL ----------
def vxl_info(d):
    nl, nt, bs = struct.unpack_from('<III', d, 20)
    base = 34 + 768
    limbs = []
    for i in range(nl):
        nm = d[base + i * 28: base + i * 28 + 16].split(b'\0')[0].decode('latin-1')
        limbs.append(nm)
    sizes = []
    tail = base + nl * 28 + bs
    for L in range(nt):
        t = tail + L * 92
        if t + 92 <= len(d):
            xs, ys, zs, nrm = struct.unpack_from('<4B', d, t + 88)
            sizes.append([xs, ys, zs])
    return dict(limbs=limbs, limb_sizes=sizes, normals_type=None)


def read_ini_tokens():
    toks = set()
    files = [f for f in glob.glob(os.path.join(MIXINI, 'ini', '*')) if 'MAPS' not in os.path.basename(f).upper() and os.path.getsize(f) < 400000] + glob.glob(os.path.join(GAME, '*.ini')) + glob.glob(os.path.join(GAME, '*.INI'))
    for f in files:
        try:
            t = open(f, 'rb').read().decode('latin-1')
        except Exception:
            continue
        for m in re.finditer(r'[A-Za-z0-9_\-\$~]{2,12}', t):
            toks.add(m.group(0).upper())
    src = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code')
    for f in glob.glob(src + r'\*.cpp'):
        try:
            t = open(f, 'rb').read().decode('latin-1')
        except Exception:
            continue
        for m in re.finditer(r'"([A-Za-z0-9_\-~]{1,12})\.([A-Za-z]{3})"', t):
            toks.add(m.group(1).upper())
    return toks


def parse_ini(path, d=None):
    d = collections.OrderedDict() if d is None else d
    sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip()
            d.setdefault(sec, collections.OrderedDict())
        elif sec is not None and '=' in line:
            k, v = line.split('=', 1)
            d[sec][k.strip()] = v.strip()
    return d


