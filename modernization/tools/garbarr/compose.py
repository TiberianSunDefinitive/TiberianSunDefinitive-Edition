"""compose.py: garrisoned-building composites as the engine draws them (render order of Draw_It /
Draw_Garrison_Look / Draw_Extras): back sandbags, body (untinted), window barricades,
front sandbags, roof flag."""
from common import *
import slots

THEATER = {
    'T': dict(iso=load_pal(RAW + 'ISOTEM.PAL'), unit=load_pal(RAW + 'UNITTEM.PAL'), sand='GTSAND.SHP', ground=(64, 76, 44)),
    'A': dict(iso=load_pal(RAW + 'ISOSNO.PAL'), unit=load_pal(RAW + 'UNITSNO.PAL'), sand='GASAND.SHP', ground=(176, 186, 200)),
}
BW, BH, BAR = read_shp(G + 'GARBARR.SHP')
FW, FH, FLAG = read_shp(G + 'GARFLAG.SHP')
SAND = {k: read_shp(RAW + v['sand']) for k, v in THEATER.items()}
_art = {}


def art(b, th):
    fn = theater_file(b['image'], th)
    if fn not in _art:
        _art[fn] = read_shp(RAW + fn)
    return _art[fn]


def col_top(f, c):
    if c < 0 or c >= f['w']:
        return -1
    for row in range(f['h']):
        if f['pix'][row * f['w'] + c]:
            return row
    return -1


def flag_base(W, H, f, fw, fh):
    """Garrison_Flag_Base (building.cpp)."""
    BAND, INSET = 3, 2
    mid_x = (fw - fh) * 12
    column = W // 2 + mid_x - f['x']
    top = -1
    for dx in range(-BAND, BAND + 1):
        r = col_top(f, column + dx)
        if r >= 0 and (top < 0 or r < top):
            top = r
    reach = BAND + 1
    while top < 0 and reach < f['w']:
        l = col_top(f, column - reach)
        r = col_top(f, column + reach)
        if l >= 0:
            top = l
        if r >= 0 and (top < 0 or r < top):
            top = r
        reach += 1
    if top < 0:
        top = 0
    y = min(top + INSET, max(f['h'] - 1, 0))
    return mid_x, f['y'] + y - H // 2


def ring(fw, fh):
    foot = {(x, y) for x in range(fw) for y in range(fh)}
    cells = []
    for (x, y) in sorted(foot):
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                c = (x + dx, y + dy)
                if c not in foot and c not in cells:
                    cells.append(c)
    rs = set(cells)
    out = []
    for (x, y) in cells:
        fr = (1 if (x, y - 1) in rs else 0) | (2 if (x + 1, y) in rs else 0) | (4 if (x, y + 1) in rs else 0) | (8 if (x - 1, y) in rs else 0)
        back = (x + 1, y) in foot or (x, y + 1) in foot or (x + 1, y + 1) in foot
        out.append((x, y, fr, back))
    out.sort(key=lambda c: (c[0] + c[1], c[0]))
    return out


def tile(b, th, occ, damaged, rgb, flagstage=2, show_bars=True):
    T = THEATER[th]
    W, H, fr = art(b, th)
    fw, fh = b['fw'], b['fh']
    n = len(fr)
    upal = remap_pal(T['unit'], rgb)
    f = fr[1 if damaged and n > 2 else 0]
    shadow = fr[n // 2 + (1 if damaged and n > 2 else 0)]
    # canvas covering the art, the ring and the flag
    left = min(-W // 2 + f['x'], -(fh + 1) * 24 - 24) - 4
    right = max(-W // 2 + f['x'] + f['w'], (fw + 1) * 24 + 24) + 4
    fb = flag_base(W, H, f, fw, fh)
    top = min(-H // 2 + f['y'], fb[1] - 40) - 4
    bottom = max(-H // 2 + f['y'] + f['h'], (fw + fh + 2) * 12 + 24) + 4
    cv = Canvas(right - left, bottom - top + 9)
    P = (-left, -top + 9)
    # ground diamond under foundation + ring
    for yy in range(cv.h):
        for xx in range(cv.w):
            rx, ry = xx - P[0], yy - P[1]
            # cell coords of the pixel (iso inverse), ring = foundation grown by one cell
            cx = (rx / 24 + ry / 12) / 2
            cy = (ry / 12 - rx / 24) / 2
            if -1 <= cx <= fw + 1 and -1 <= cy <= fh + 1:
                cv.put(xx, yy, T['ground'])
    SW_, SH_, sand = SAND[th]
    bags = ring(fw, fh)
    # sandbag ring frames: 0-15 healthy
    for (x, y, frm, back) in bags:
        if back:
            cv.blit(SW_, SH_, sand[frm], upal, P[0] + (x - y) * 24, P[1] + (x + y) * 12)
    cv.blit(W, H, shadow, None, P[0], P[1], shadow=True)
    cv.blit(W, H, f, T['iso'], P[0], P[1])
    # (no house tint over the body: removed in batch 14, the roof flag carries ownership)
    nslots = 0
    if show_bars:
        lay = slots.layout(b['name'], fw, fh, b['maxocc'])
        nslots = len(lay)
        drawn = sorted(enumerate(lay), key=lambda e: (e[1][2], e[1][1]))
        for k, (face, x, y) in drawn:
            manned = 1 if k < occ else 0
            fi = (k % 2) * 12 + face * 4 + (2 if damaged else 0) + manned
            cv.blit(BW, BH, BAR[fi], upal, P[0] + x, P[1] + y - 4)
    for (x, y, frm, back) in bags:
        if not back:
            cv.blit(SW_, SH_, sand[frm], upal, P[0] + (x - y) * 24, P[1] + (x + y) * 12)
    fl = FLAG[flagstage + (7 if damaged else 0)]
    ax, ay = P[0] + fb[0] + FW // 2 - 1, P[1] + fb[1] + FH // 2 - 36
    cv.blit(FW, FH, fl, upal, ax, ay)
    return cv, nslots


def label(cv, s, c=(235, 235, 235)):
    for yy in range(8):
        for xx in range(cv.w):
            cv.put(xx, yy, (20, 20, 24))
    text(cv, 2, 2, s, c)


def sheet(tiles, cols, gap=3, bg=(0, 0, 0)):
    rows = [tiles[i:i + cols] for i in range(0, len(tiles), cols)]
    cw = [max(rows[r][c].w for r in range(len(rows)) if c < len(rows[r])) for c in range(cols)]
    hs = [max(t.h for t in r) for r in rows]
    s = Canvas(sum(cw) + gap * cols, sum(hs) + gap * len(rows), bg)
    y = 0
    for r, h in zip(rows, hs):
        x = 0
        for c, t in enumerate(r):
            s.paste(t, x, y)
            x += cw[c] + gap
        y += h + gap
    return s
