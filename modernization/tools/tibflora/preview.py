"""preview.py: previews for the Tiberium flora (batch 15 rework) into assets\\tiberium_flora\\v2.
  firestorm_flora_survey.png     : FONA01-15 (+ the TS blossom trees and BIGBLUE3) as Westwood drew
                                   them, their rules data, and their temperate/snow conversions
  closeup_<theater>_1x.png / _3x : every TREE01..TREE25: original -> blighted (TI) -> final (TC)
  field_edge_<theater>_1x / _2x  : mock scene of a Tiberium field edge, mixed trees, classic and
                                   with the engine's field haze approximated (modern lighting)
The mutated art is read back from the SHPs written by build_art.py (the files the game loads)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import math, random
from flora import *
import flora
from compose_util import sheet
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr'))
from common import parse

OUT = os.environ.get('TIBFLORA_PREVIEW', (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\tiberium_flora\\v2') + '\\')
GROUND = {'T': (64, 76, 44), 'A': (176, 186, 200)}
TNAME = {'T': 'temperate', 'A': 'snow'}


def load(n, th, st):
    if st == 0:
        return read_shp(RAW + n + '.' + EXT[th])
    return read_shp(OUT_SHP + n + SUFFIX[st] + '.' + EXT[th])


def plan_label(plan):
    return 'OWN ART RESTYLED' if plan is None else '+'.join(p[0] for p in plan)


def label_bar(cv, s, c=(235, 235, 235)):
    for xx in range(cv.w):
        for yy in range(8):
            cv.put(xx, yy, (20, 20, 24))
    text(cv, 2, 2, s, c)


# ---- (a) survey -----------------------------------------------------------------------------
def survey():
    R = collections.OrderedDict()
    for f in ('rules.ini', 'firestrm.ini'):
        if os.path.exists(G + f):
            parse(G + f, R)
    users = collections.defaultdict(list)
    for (n, th), plan in flora.PLANS.items():
        for i, p in enumerate(plan or []):
            users[p[0]].append('%s%s%s' % (n[4:], 'T' if th == 'T' else 'S', '' if i == 0 else '+'))
    tiles = []
    fam_of = {f: k for k, v in FAMILY.items() for f in v}
    for n in FONAS:
        W, H, fr = FONA_ART[n]
        sec = R.get(n, {})
        bw, bh = fona_dims(n)
        cw = 100
        cv = Canvas(cw * 3 + 8, 112, (30, 30, 34))
        for k, (th, pal, conv) in enumerate((('T', ISO['T'], False), ('T', NEON['T'], True), ('A', NEON['A'], True))):
            bg = Canvas(cw, 88, GROUND[th])
            if conv:
                body, shadow = fona_layer(n, th, 0, 0, 7)
                frames = [grid_frame(body, fr[0]), grid_frame(shadow, fr[1])]
            else:
                frames = fr
            bg.blit(W, H, frames[1], None, cw // 2, H // 2 - 18 + FUDGE, shadow=True)
            bg.blit(W, H, frames[0], pal, cw // 2, H // 2 - 18 + FUDGE)
            text(bg, 2, 81, ('FS ISOTEM', 'TEM UNIT+RIPARIUS', 'SNO RECOLOUR+FROST')[k], (240, 240, 200))
            cv.paste(bg, k * (cw + 4), 9)
        label_bar(cv, '%s %s  BODY %dX%d  CANVAS %dX%d  OCC T%s S%s  FUDGE %s  TEM ONLY' % (
            n, fam_of[n].upper(), bw, bh, W, H, sec.get('TemperateOccupationBits', '?'),
            sec.get('SnowOccupationBits', '?'), sec.get('YDrawFudge', '0')))
        text(cv, 2, 100, 'USED BY TREE ' + ' '.join(sorted(users.get(n, []))[:16]), (160, 230, 160))
        tiles.append(cv)
    # the other Tiberium plants in the game data, for reference
    for n, ext, note in (('TIBTRE01', 'TEM', 'TS BLOSSOM TREE - ANIMATED SPAWNER'),
                         ('TIBTRE02', 'TEM', 'TS BLOSSOM TREE - ANIMATED SPAWNER'),
                         ('TIBTRE03', 'TEM', 'TS BLOSSOM TREE - ANIMATED SPAWNER'),
                         ('BIGBLUE3', 'TEM', 'FS BIGBLUE3 - ARTWORK IS BAD (FIRESTRM.INI)')):
        W, H, fr = read_shp(RAW + n + '.' + ext)
        cv = Canvas(100 * 3 + 8, 112, (30, 30, 34))
        bg = Canvas(100, 88, GROUND['T'])
        pal = NEON['T'] if n.startswith('TIBTRE') else ISO['T']
        bg.blit(W, H, fr[0], pal, 50, H // 2 - 18 if H > 80 else 44)
        cv.paste(bg, 0, 9)
        label_bar(cv, '%s  %d FRAMES  CANVAS %dX%d' % (n, len(fr), W, H))
        text(cv, 106, 30, note, (220, 220, 220))
        text(cv, 106, 40, 'NOT A STAGE-2 TARGET', (220, 160, 160))
        tiles.append(cv)
    head = Canvas(sheet(tiles, 2, 4).w, 30, (12, 12, 14))
    text(head, 4, 4, 'FIRESTORM TIBERIUM FLORA SURVEY: FONA01-15 (FIRESTRM.INI TERRAINTYPES 1-15) - TEMPERATE ART ONLY', (255, 255, 255))
    text(head, 4, 13, 'FAMILIES: FONA01-05 CRYSTAL POD PLANTS / FONA06-10 RIBBED PODS / FONA11-15 TIBERIUM TREES', (200, 255, 200))
    text(head, 4, 22, 'USED BY: TREE NUMBER + T/S THEATER (+ = CLUMP MEMBER). COLUMNS: ORIGINAL / AS DRAWN BY THE MOD TEMPERATE / SNOW', (200, 200, 200))
    s = sheet([head, sheet(tiles, 2, 4)], 1, 2)
    s.save(OUT + 'firestorm_flora_survey.png', 2)
    print('survey', s.w, s.h)


# ---- (b) close-ups ---------------------------------------------------------------------------
def closeups(th):
    tiles = []
    for n in NAMES:
        shp = [load(n, th, st) for st in (0, 1, 2)]
        Wc = 96
        H = 92
        cv = Canvas(Wc * 3 + 8, H + 9, GROUND[th])
        for st, (w, h, fr) in enumerate(shp):
            draw(cv, w, h, fr, th, st * (Wc + 4) + Wc // 2, 96 // 2 + 6, st > 0, yfudge=fudge(st))
        label_bar(cv, '%s  ORIGINAL / TI BLIGHTED / TC %s' % (n, plan_label(flora.PLANS[(n, th)])))
        tiles.append(cv)
    s = sheet(tiles, 3, 2, (0, 0, 0))
    s.save(OUT + 'closeup_%s_1x.png' % TNAME[th], 1)
    s.save(OUT + 'closeup_%s_3x.png' % TNAME[th], 3)
    print('closeup', th, s.w, s.h)


# ---- (c) mock scene ----------------------------------------------------------------------------
def haze(cv, splats, peak=46, knee=260.0):
    acc = [[0.0] * cv.w for _ in range(cv.h)]
    RX, RY = 48, 24
    for (x, y, wgt) in splats:
        for dy in range(-RY, RY + 1):
            Y = y + dy
            if not 0 <= Y < cv.h:
                continue
            for dx in range(-RX, RX + 1):
                X = x + dx
                if not 0 <= X < cv.w:
                    continue
                d = (dx / RX) ** 2 + (dy / RY) ** 2
                if d < 1:
                    t = 1 - d
                    acc[Y][X] += wgt * t * t
    col = (0.20, 0.85, 0.25)
    for Y in range(cv.h):
        for X in range(cv.w):
            a = acc[Y][X]
            if a > 0:
                v = peak * (1 - math.exp(-a / knee))
                o = cv.px[Y][X]
                cv.px[Y][X] = tuple(min(255, int(o[i] + v * col[i] * 2.2)) for i in range(3))


def scene(th):
    rnd = random.Random(14)
    NX, NY = 15, 15
    W = (NX + NY) * 24 + 96
    Hh = (NX + NY) * 12 + 140
    cv = Canvas(W, Hh, (0, 0, 0))
    ox, oy = NY * 24 + 48, 110

    def cp(x, y):
        return ox + (x - y) * 24, oy + (x + y) * 12

    g = GROUND[th]
    for y in range(NY):
        for x in range(NX):
            cx, cy = cp(x, y)
            v = rnd.randint(-6, 6)
            c = tuple(max(0, min(255, q + v)) for q in g)
            for dy in range(-12, 12):
                half = 24 - abs(dy) * 2
                for dx in range(-half, half):
                    cv.put(cx + dx, cy + 12 + dy, c)
    field = {}
    for y in range(NY):
        for x in range(NX):
            d = x * 0.9 + y * 0.6 + rnd.random() * 2.2
            if d < 8.5:
                field[(x, y)] = max(0, min(11, int(12 - d * 1.2 + rnd.randint(-1, 1))))
    trees = {}
    for y in range(NY):
        for x in range(NX):
            if (x, y) in field or rnd.random() > 0.38:
                continue
            dist = min((max(abs(x - fx), abs(y - fy)) for (fx, fy) in field), default=9)
            if dist <= 1:
                st = rnd.choice((1, 2, 2))
            elif dist == 2:
                st = rnd.choice((0, 1, 1))
            elif dist == 3:
                st = rnd.choice((0, 0, 1))
            else:
                st = 0
            trees[(x, y)] = (rnd.choice(NAMES), st)
    tib = [read_shp(RAW + 'TIB%02d.%s' % (i, EXT[th])) for i in (1, 2, 3, 5, 10)]
    splats = []
    order = sorted(set(field) | set(trees), key=lambda p: (p[0] + p[1], p[0]))
    for (x, y) in order:
        cx, cy = cp(x, y)
        if (x, y) in field:
            w, h, fr = tib[(x * 7 + y * 3) % len(tib)]
            st = field[(x, y)]
            cv.blit(w, h, fr[st + len(fr) // 2], None, cx, cy + 12, shadow=True)
            cv.blit(w, h, fr[st], NEON[th], cx, cy + 12)
            splats.append((cx, cy + 12, 77 + 179 * st // 11))
        if (x, y) in trees:
            n, st = trees[(x, y)]
            w, h, fr = load(n, th, st)
            draw(cv, w, h, fr, th, cx, cy + 4, st > 0, yfudge=fudge(st))
            if st:
                splats.append((cx, cy + 4 - 18, 190 if st == 2 else 95))
    plain = Canvas(cv.w, cv.h)
    plain.px = [r[:] for r in cv.px]
    haze(cv, splats)
    text(plain, 4, 4, 'TIBERIUM FIELD EDGE - %s - CLASSIC (NO HAZE)' % TNAME[th].upper())
    text(cv, 4, 4, 'TIBERIUM FIELD EDGE - %s - MODERN LIGHTING HAZE' % TNAME[th].upper())
    text(plain, 4, 12, 'TREES NEAR THE FIELD: BLIGHTED (TI) -> FIRESTORM FLORA (TC)')
    both = sheet([plain, cv], 1, 4)
    both.save(OUT + 'field_edge_%s_1x.png' % TNAME[th], 1)
    both.save(OUT + 'field_edge_%s_2x.png' % TNAME[th], 2)
    print('scene', th, both.w, both.h, 'trees', len(trees), 'field', len(field))


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    flora.PLANS = match_all()
    only = sys.argv[1:] or ['survey', 'closeups', 'scenes']
    if 'survey' in only:
        survey()
    for th in ('T', 'A'):
        if 'closeups' in only:
            closeups(th)
        if 'scenes' in only:
            scene(th)
