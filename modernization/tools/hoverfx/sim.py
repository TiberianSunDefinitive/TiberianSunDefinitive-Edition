"""sim.py: offline mirror of HoverFX::Draw_Ground_Effect (code/hoverfx.cpp) on an RGB565 canvas.
Writes modernization/assets/hover_fx/hover_fx.gif (land idle | land moving | water, 1 frame per
game tick at 15 ticks/s, 2x pixels) plus a still contact png. Pure Python (no PIL on this PC)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import math, struct, zlib, os

OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\hover_fx') + os.sep
PW, PH, SCALE, TICKS = 128, 96, 2, 48

# ---------------------------------------------------------------- 565 helpers (as Hover_Blend)
def to565(r, g, b): return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
def from565(p):
    r, g, b = (p >> 11) & 31, (p >> 5) & 63, p & 31
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)

def blend(buf, i, r, g, b, a):
    p = buf[i]
    pr, pg, pb = (p >> 11) & 31, (p >> 5) & 63, p & 31
    pr += ((r - pr) * a) >> 8
    pg += ((g - pg) * a) >> 8
    pb += ((b - pb) * a) >> 8
    buf[i] = (pr << 11) | (pg << 5) | pb

def ellipse(buf, cx, cy, rx, inner, r, g, b, alpha, soft=False):
    if alpha <= 0 or rx < 0.5: return
    ry = rx * 0.5
    x0, x1 = max(0, math.floor(cx - rx)), min(PW - 1, math.ceil(cx + rx))
    y0, y1 = max(0, math.floor(cy - ry)), min(PH - 1, math.ceil(cy + ry))
    mid = (inner + 1.0) * 0.5
    half = max((1.0 - inner) * 0.5, 0.05)
    for y in range(y0, y1 + 1):
        dy = (y + 0.5 - cy) / ry
        for x in range(x0, x1 + 1):
            dx = (x + 0.5 - cx) / rx
            d2 = dx * dx + dy * dy
            if d2 >= 1.0: continue
            if inner <= 0.0:
                w = 1.0 - d2
                if soft: w *= w
            else:
                w = 1.0 - abs(math.sqrt(d2) - mid) / half
                if w <= 0.0: continue
                w *= w
            blend(buf, y * PW + x, r, g, b, int(alpha * w))

def u32(x): return x & 0xFFFFFFFF

# ---------------------------------------------------------------- the effect (mirror of C++)
def draw_ground_effect(buf, gx, gy, water, moving, dir8, seed, t):
    phase = (seed % 997) * 0.0063
    hx = hy = 0.0
    if moving:
        DX = [0, 1, 1, 1, 0, -1, -1, -1]; DY = [-1, -1, 0, 1, 1, 1, 0, -1]
        d = dir8 & 7
        hx, hy = DX[d] - DY[d], DX[d] + DY[d]
        ln = math.hypot(hx, hy)
        hx, hy = hx / ln, hy / ln
    hull = 13.0
    aft = 5.0 if moving else 0.0
    wx, wy = gx - hx * aft, gy - hy * aft * 0.5
    breathe = 0.5 + 0.5 * math.sin(t * 0.21 + phase)
    ellipse(buf, wx, wy, hull + 3.0 + 1.5 * breathe, 0.0, 2 if water else 4, 8 if water else 6, 9 if water else 3, 40 if water else 44)
    cr, cg, cb = (27, 58, 30) if water else (23, 45, 17)
    if water:
        for i in range(2):
            age = math.fmod(t / 26.0 + i * 0.5 + phase, 1.0)
            ellipse(buf, wx, wy, hull * (1.0 + 1.3 * age), 0.78, cr, cg, cb, int(70.0 * (1.0 - age)))
    else:
        ellipse(buf, wx, wy, hull + 6.0, 0.62, cr, cg, cb, 26)
    puffs = 7 if moving else 6
    life = 16.0 if water else (18.0 if moving else 24.0)
    peak = 88 if water else 124
    for i in range(puffs):
        cyc = t / life + i / puffs + phase
        age = cyc - math.floor(cyc)
        h = u32(int(math.floor(cyc)) * 2654435761 + i * 40503 + seed * 97)
        h ^= h >> 15; h = u32(h * 2246822519); h ^= h >> 13
        u = (h & 0xFFFF) / 65535.0; v = ((h >> 16) & 0xFFFF) / 65535.0
        if moving:
            fan = (u - 0.5) * 2.8
            c, s = math.cos(fan), math.sin(fan)
            ux, uy = -hx * c + hy * s, -hy * c - hx * s
            travel = 0.8 + 0.5 * v
        else:
            a = (i + u * 0.8) * (6.2831853 / puffs) + phase * 7.0 + math.floor(cyc) * 2.4
            ux, uy = math.cos(a), math.sin(a)
            travel = 0.8 + 0.4 * v
        ease = 1.0 - (1.0 - age) ** 2
        rad = hull * (0.85 + 0.9 * travel * ease)
        px, py = wx + ux * rad, wy + uy * rad * 0.5
        if moving:
            px -= hx * 9.0 * age; py -= hy * 4.5 * age
        size = (3.0 if water else 4.0) + (5.0 if water else 7.0) * ease
        fade = (1.0 - age) * min(1.0, age * 5.0)
        ellipse(buf, px, py, size, 0.0, cr, cg, cb, int(peak * fade), True)

# ---------------------------------------------------------------- scene
def noise(x, y):
    n = u32(x * 374761393 + y * 668265263)
    n = u32((n ^ (n >> 13)) * 1274126177)
    return (n >> 24) & 255

def ground(water, scroll):
    buf = [0] * (PW * PH)
    for y in range(PH):
        for x in range(PW):
            wxp, wyp = x + scroll[0], y + scroll[1]
            n = noise(wxp // 2, wyp // 2)
            if water:
                k = 0.5 + 0.5 * math.sin(wxp * 0.15 + wyp * 0.3)
                c = (24 + int(10 * k), 52 + int(14 * k), 86 + int(20 * k) + (n & 7))
            else:
                k = n / 255.0
                c = (78 + int(26 * k), 84 + int(22 * k), 46 + int(12 * k)) if (n & 31) else (110, 100, 70)
            buf[y * PW + x] = to565(*c)
    return buf

def hull(buf, gx, gy, dir8, moving):
    # Simple hover-tank silhouette 9 px above the ground point, with a slight bob.
    for (ox, oy, rx, col) in ((0, -9, 13, (70, 74, 80)), (0, -11, 10, (96, 100, 108)), (0, -14, 5, (60, 64, 70))):
        ry = rx * 0.5
        for y in range(int(gy + oy - ry), int(gy + oy + ry) + 1):
            for x in range(int(gx + ox - rx), int(gx + ox + rx) + 1):
                if 0 <= x < PW and 0 <= y < PH and ((x + 0.5 - gx - ox) / rx) ** 2 + ((y + 0.5 - gy - oy) / ry) ** 2 < 1:
                    buf[y * PW + x] = to565(*col)

PANELS = [  # label, water, moving, dir8
    ('land idle', False, False, 0), ('land moving', False, True, 2), ('water', True, False, 0)]

frames = []
for t in range(TICKS):
    row = []
    for (label, water, moving, dir8) in PANELS:
        scroll = (t * 2, t * 1) if moving else (0, 0)       # camera follows a craft heading down-right
        buf = ground(water, scroll)
        gx, gy = PW / 2, PH / 2 + 6
        draw_ground_effect(buf, gx, gy, water, moving, dir8, 0x2A51, float(t))
        hull(buf, gx, gy, dir8, moving)
        row.append(buf)
    frames.append(row)
    print('tick', t)

# ---------------------------------------------------------------- compose + palette
W = (PW * len(PANELS) + 2 * (len(PANELS) - 1)) * SCALE
H = PH * SCALE
def compose(row):
    px = []
    for y in range(PH):
        line = []
        for k, buf in enumerate(row):
            if k: line += [0, 0]
            line += buf[y * PW:(y + 1) * PW]
        out = []
        for p in line: out += [p] * SCALE
        for _ in range(SCALE): px.append(out)
    return px
imgs = [compose(r) for r in frames]

counts = {}
for im in imgs:
    for line in im[::SCALE]:
        for p in line[::SCALE]: counts[p] = counts.get(p, 0) + 1
# Most common 256 colours exactly; any rarer ones map to their nearest palette entry.
ranked = sorted(counts, key=lambda p: -counts[p])
pal = [from565(p) for p in ranked[:256]]
idx = {p: i for i, p in enumerate(ranked[:256])}
for p in ranked[256:]:
    c = from565(p)
    idx[p] = min(range(len(pal)), key=lambda i: sum((pal[i][k] - c[k]) ** 2 for k in range(3)))
print('colours', len(counts), 'palette', len(pal))
while len(pal) < 256: pal.append((0, 0, 0))

# ---------------------------------------------------------------- GIF (LZW) writer
def lzw(data, mcs=8):
    clear, eoi = 1 << mcs, (1 << mcs) + 1
    out = bytearray(); bitbuf = 0; nbits = 0
    def emit(code, size):
        nonlocal bitbuf, nbits
        bitbuf |= code << nbits; nbits += size
        while nbits >= 8:
            out.append(bitbuf & 255); bitbuf >>= 8; nbits -= 8
    size = mcs + 1; table = {(i,): i for i in range(clear)}; nxt = eoi + 1
    emit(clear, size)
    cur = (data[0],)
    for b in data[1:]:
        cand = cur + (b,)
        if cand in table:
            cur = cand; continue
        emit(table[cur], size)
        if nxt < 4096:
            table[cand] = nxt; nxt += 1
            if nxt > (1 << size) and size < 12: size += 1
        else:
            emit(clear, size); size = mcs + 1
            table = {(i,): i for i in range(clear)}; nxt = eoi + 1
        cur = (b,)
    emit(table[cur], size); emit(eoi, size)
    if nbits: out.append(bitbuf & 255)
    return bytes(out)

g = bytearray(b'GIF89a' + struct.pack('<HHBBB', W, H, 0xF7, 0, 0))
for c in pal: g += bytes(c)
g += b'\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00'
for im in imgs:
    g += b'\x21\xF9\x04\x00' + struct.pack('<H', 7) + b'\x00\x00'   # ~15 fps
    g += b'\x2C' + struct.pack('<HHHHB', 0, 0, W, H, 0)
    data = [idx[p] for line in im for p in line]
    enc = lzw(data)
    g += b'\x08'
    for i in range(0, len(enc), 255):
        chunk = enc[i:i + 255]; g += bytes([len(chunk)]) + chunk
    g += b'\x00'
g += b'\x3B'
open(OUT + 'hover_fx.gif', 'wb').write(g)

# still contact png: ticks 0, 8, 16 stacked
def png(path, w, h, rows):
    raw = b''.join(b'\x00' + bytes(r) for r in rows)
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
rows = []
for t in (0, 8, 16):
    for line in imgs[t]:
        b = bytearray()
        for p in line: b += bytes(from565(p))
        rows.append(b)
    for _ in range(4): rows.append(bytearray(W * 3))
png(OUT + 'hover_fx_stills.png', W, len(rows), rows)
print('wrote', OUT + 'hover_fx.gif', len(g), 'bytes')
