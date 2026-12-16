"""Shape guide and piece map for the one-lane wooden low bridge (OLOBRDG).

Three east-west spans on one 336 x 189 canvas (game pixels), drawn at K times that size without any stair steps:
  row 0 intact  21 01 02 03 04 19
  row 1 damaged 22 06 07 05 20
  row 2 broken  21 09 27 08 19
Same cell projection as gen_narrow_lowbridge.py and the engine: sx = 24 (x - y), sy = 12 (x + y) - z.
make() returns (guide RGB image, piece map as an array of slot numbers + 1, list of slots).
"""
import math, os, random
import numpy as np
from PIL import Image, ImageDraw
W, H, K, KEY = 336, 189, 8, (40, 96, 208)
ROWS = [(21, 1, 2, 3, 4, 19), (22, 6, 7, 5, 20), (21, 9, 27, 8, 19)]
ORIGIN = [(163, 26), (101, 57), (39, 88)]         # screen place of the first cell's centre, z = 0
DECK, HALF, RAIL = 5.0, 0.36, 0.40                # deck height in px, half deck width and rail line in cells
SLOTS = [(r, i, p) for r, ps in enumerate(ROWS) for i, p in enumerate(ps)]
def centre(r, i): return ORIGIN[r][0] + 24*i, ORIGIN[r][1] + 12*i
def height(p, s):
    c = lambda v: min(1., max(0., v))
    if p in (19, 20): return max(.2, DECK*(1-c((s+.20)/.58)))
    if p in (21, 22): return max(.2, DECK*c((s+.38)/.58))
    if p == 5: return DECK-2.2*c((-.05-s)/.45)**2
    if p == 6: return DECK-2.2*c((s-.05)/.45)**2
    if p == 7: return DECK-2.2
    return DECK
COL = dict(a=(150, 112, 70), b=(136, 100, 62), c=(124, 92, 58), gap=(50, 34, 20), side=(72, 50, 30), beam=(60, 42, 27), curb=(160, 124, 82),
           rail=(172, 136, 92), rside=(92, 66, 38), post=(80, 56, 32), stone=(146, 139, 126), sside=(98, 92, 80), dirt=(112, 90, 62), burnt=(58, 46, 36), pile=(66, 48, 30))
def make():
    im = Image.new('RGB', (W*K, H*K), KEY); ids = Image.new('L', (W*K, H*K), 0)
    d, di = ImageDraw.Draw(im), ImageDraw.Draw(ids)
    rnd = random.Random(4501)
    for n, (r, i, p) in enumerate(SLOTS):
        ox, oy = centre(r, i)
        def pt(s, w, z): return ((ox+24*(s-w))*K, (oy+12*(s+w)-z)*K)
        def poly(pts, col):
            q = [pt(*a) for a in pts]; d.polygon(q, fill=COL[col] if isinstance(col, str) else col); di.polygon(q, fill=n+1)
        def h(s): return height(p, s)
        def wall(s0, s1, w, z0, z1, col): poly([(s0, w, z0(s0)), (s1, w, z0(s1)), (s1, w, z1(s1)), (s0, w, z1(s0))], col)
        def top(s0, s1, w0, w1, z, col): poly([(s0, w0, z(s0)), (s1, w0, z(s1)), (s1, w1, z(s1)), (s0, w1, z(s0))], col)
        def post(s, w, z0, z1, col='post', rr=.035, cap='rail'):
            poly([(s-rr, w+rr, z0), (s+rr, w+rr, z0), (s+rr, w+rr, z1), (s-rr, w+rr, z1)], col)
            poly([(s+rr, w+rr, z0), (s+rr, w-rr, z0), (s+rr, w-rr, z1), (s+rr, w+rr, z1)], COL['beam'])
            poly([(s-rr, w-rr, z1), (s+rr, w-rr, z1), (s+rr, w+rr, z1), (s-rr, w+rr, z1)], cap)
        dam = p in (20, 22, 5, 6, 7)
        if p == 27:                                   # gap: pile stumps and drifting timber only
            for s, w, z in ((-.2, -.32, 3.4), (.2, -.30, 2.4), (-.16, .32, 2.6), (.24, .33, 3.6)): post(s, w, 0, z, 'pile', .05, 'c')
            poly([(-.12, -.05, .6), (.22, .06, .6), (.21, .12, .6), (-.13, .01, .6)], 'beam')
            continue
        lo, hi = -.5, .5
        if p == 9: hi = .10
        if p == 8: lo = -.10
        if p in (19, 20): hi = .38
        if p in (21, 22): lo = -.38
        # shore apron
        if p in (19, 20): top(.30, .50, -HALF, HALF, lambda s: 0, 'dirt')
        if p in (21, 22): top(-.50, -.30, -HALF, HALF, lambda s: 0, 'dirt')
        ramp = p in (19, 20, 21, 22)
        # broken stringers reaching into the gap
        if p in (8, 9):
            for w, l in ((-.24, .20), (.02, .28), (.26, .22)):
                a, b = (hi-.03, hi+l) if p == 9 else (lo+.03, lo-l)
                poly([(a, w-.03, 4), (b, w-.03, 1.4), (b, w+.03, 1.4), (a, w+.03, 4)], 'burnt')
        # posts of the far rail stand behind the deck
        def rail(w, front):
            a, b = lo, hi
            if p in (19, 20): b = .30
            if p in (21, 22): a = -.30
            if p == 9: b = .02
            if p == 8: a = -.02
            wall(a, b, w, h, lambda s: h(s)+1.4, 'rside'); top(a, b, w-.03, w+.03, lambda s: h(s)+1.4, 'curb')
            st = [s for s in (-.30, .20) if a < s < b]
            for s in st: post(s, w, h(s), h(s)+(5.0 if not (dam and s > 0) else 3.2))
            runs = [(a, b)]
            if p == 7: runs = [(a, -.22), (.25, b)] if front else [(a, .08)]
            if p in (20, 22): runs = [(a, -.02)] if front else [(a, b)]
            for x, y in runs:
                wall(x, y, w, lambda s: h(s)+3.6, lambda s: h(s)+4.9, 'rside'); top(x, y, w-.025, w+.025, lambda s: h(s)+4.9, 'rail')
        rail(-RAIL, False)
        # piles under the near edge, then the edge beam
        if p not in (19, 20, 21, 22):
            for s in ((-.25,) if p == 9 else (.25,) if p == 8 else (0.,)): post(s, HALF-.02, -1.5, h(s)-.5, 'pile', .05)
        wall(lo, hi, HALF+.02, lambda s: max(0., h(s)-4.2) if not ramp else 0., h, 'side')
        # deck planks, five to a cell
        for k in range(5):
            a, b = -.5+k*.2, -.3+k*.2
            if b <= lo+.001 or a >= hi-.001: continue
            a, b = max(a, lo), min(b, hi)
            if p == 7 and k in (1, 3):                # a lost plank half each
                top(a, b, -HALF, HALF, lambda s: h(s)-1.5, 'gap')
                w0, w1 = (-HALF, -.02) if k == 1 else (.06, HALF)
            else: w0, w1 = -HALF, HALF
            if (p == 9 and b > hi-.01) or (p == 8 and a < lo+.01):
                for j in range(6):
                    x0 = w0+(w1-w0)*j/6; x1 = w0+(w1-w0)*(j+1)/6; e = rnd.uniform(0, .13)
                    top(a if p == 9 else a-e, b+e if p == 9 else b, x0, x1, h, 'burnt')
                continue
            tone = 'abcab'[(k+i*2) % 5]
            stone = (p in (19, 20) and k == 4) or (p in (21, 22) and k == 0)
            g = .012
            top(a, b, w0, w1, h, 'gap'); top(a+g, b-g, w0, w1, h, 'stone' if stone else ('burnt' if p == 7 else tone))
        rail(RAIL, True)
    return im, np.array(ids), SLOTS
if __name__ == '__main__':
    o = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'graphics', 'onelane_bridge', 'inputs')
    im, ids, sl = make()
    im4 = im.resize((W*K//2, H*K//2), Image.LANCZOS).resize((W*K, H*K), Image.LANCZOS); im4.save(os.path.join(o, 'guide.png'))
    import onelane_ref as R                           # the two existing widths, large and without teeth, as the design reference
    for th in ('TEM', 'SNO'):
        ims = [R.span(f, (21, 1, 2, 3, 19), th, 1) for f in ('LOBRDG', 'NLOBRDG')]
        out = Image.new('RGB', (sum(x.width for x in ims), max(x.height for x in ims)), (96, 96, 96)); x = 0
        for q in ims: out.paste(q, (x, 0), q); x += q.width
        out.resize((out.width*6, out.height*6), Image.BICUBIC).save(os.path.join(o, f'existing_{th}_large.png'))
    print(o)
