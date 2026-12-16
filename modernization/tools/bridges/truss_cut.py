"""Cuts the Gemini pictures of the one-lane truss into the frames the game draws (used by narrow_high_build.py).

Sheets (raw/): truss_b1.jpg whole, truss_b2.jpg cracked, truss_b3.jpg wrecks; drawn over the guides of truss_guides.py, so every pixel has a
known place. The picture holds a span of five panels; other lengths are put together from its panels, uprights and struts.
"""
import functools, math, os
import numpy as np
from PIL import Image
import truss_guides as TG
G, HW, TOP = TG.G, TG.HW, TG.TOP; K = 6; FW, FH, A = 160, 224, .5                # K: pixels of the work sheet to a game pixel
# what goes where: [(sheet, from, to)] of the road, sheet and number of each panel and of each upright and strut
W_, D_ = 0, 1
ROAD = {3: [(0, 2), (4, 5)], 4: [(0, 2), (3, 5)], 5: [(0, 5)], 6: [(0, 3), (2, 5)], 7: [(0, 3), (1, 5)]}
ROAD_D = {3: [(1, 0, 2), (1, 4, 5)], 4: [(1, 0, 1), (1, 2, 5)], 5: [(1, 0, 5)], 6: [(1, 0, 2), (0, 2, 3), (1, 2, 5)], 7: [(1, 0, 2), (0, 2, 4), (1, 2, 5)]}
PANEL = {3: '024', 4: '0134', 5: '01234', 6: '011334', 7: '0112334'}
PANEL_D = {3: ['d0', 'd3', 'd4'], 4: ['d0', 'd1', 'd2', 'd4'], 5: ['d0', 'd1', 'd2', 'd3', 'd4'], 6: ['d0', 'd1', 'd2', 'd3', 'i3', 'd4'], 7: ['d0', 'i1', 'd1', 'd2', 'd3', 'i3', 'd4']}
def node(L, k, damaged):
    if k == 1: return 'i1'
    if k == L-1: return 'i4'
    if not damaged: return 'i2' if k <= L/2 else 'i3'
    return 'd2' if k == 2 else 'd3' if k == 3 else 'i2'
def key(a):
    """Takes the blue out: colour and cover."""
    a = a.astype(np.float32); ex = a[..., 2]-np.maximum(a[..., 0], a[..., 1]); k = np.median(np.concatenate([a[:12].reshape(-1, 3), a[-12:].reshape(-1, 3)]), 0); f = k[2]-max(k[0], k[1])
    m = 1-np.clip((ex-.12*f)/(.70*f), 0, 1); fg = np.clip((a-(1-m[..., None])*k)/np.maximum(m[..., None], .25), 0, 255); fg[..., 2] = np.minimum(fg[..., 2], np.maximum(fg[..., 0], fg[..., 1])*1.06)
    return fg, m
@functools.lru_cache(None)
def sheet(n):
    im = Image.open(os.path.join(G, 'raw', 'truss_b%d.jpg' % n)).convert('RGB').resize((int(TG.W*K), int(TG.H*K)), Image.LANCZOS); return key(np.asarray(im))
PX, PY = 110, 110                                                               # place of s = 0, w = 0, z = 0 on the work sheet from its near corner, game pixels
def grid(sg, L, o=None, shape=None):
    """For every pixel of a picture: place on the near side's plane, the far side's and the road's."""
    ox, oy = o; Y, X = np.mgrid[0:shape[0], 0:shape[1]]; x = (X+.5)/K-ox; y = (Y+.5)/K-oy; return x*sg/24, y/12
def classes(ax, half, L, o, shape):
    """Part of the bridge at each pixel and its s: 1 side, 2 strut, 3 road, 4 girder; 0 nothing."""
    u, v = grid(1 if ax == 'ew' else -1, L, o, shape); c = np.zeros(shape, np.int8)
    if half == 0:
        sf = u-HW; zf = 12*(sf-HW)-12*v; far = (zf > 1.6) & (zf < TOP+6) & (sf > -.3) & (sf < L+.3); s = (u+v)/2; w = (v-u)/2; road = ~far & (w < HW-.02); sg_ = u+HW; zg = 12*(sg_+HW)-12*v; gir = ~far & ~road & (zg < 5) & (zg > -11.5)
        c[far] = 1; c[road & (s > -.03) & (s < L+.01)] = 3; c[gir & (sg_ > -.1) & (sg_ < L+.1)] = 4; return c, np.where(far, sf, np.where(road, s, sg_)), np.where(far, zf, np.where(road, w, zg))
    s = u+HW; z = 12*(s+HW)-12*v; st = (z > TOP+3.6); ss = (u+v+(TOP-4)/12)/2; sw = (v-u+(TOP-4)/12)/2; st &= (abs(sw) < HW+.14) & (ss > .5) & (ss < L-.5)
    c[(s > -.3) & (s < L+.3) & (z > -6) & (z < TOP+4)] = 1; c[st] = 2; return c, np.where(st, ss, s), z
def src(n, ax, half):
    """One half of a sheet, on its own."""
    fg, m = sheet(n); o = TG.ITEMS[ax, half]; h = m.shape[0]//2; c, s, z = classes(ax, half, 5, o, m.shape); m = m.copy()
    # the two halves of one direction share the picture: each keeps what is its own
    y = (np.mgrid[0:m.shape[0], 0:m.shape[1]][0]+.5)/K
    other = classes(ax, 1-half, 5, TG.ITEMS[ax, 1-half], m.shape); x = (np.mgrid[0:m.shape[0], 0:m.shape[1]][1]+.5)/K; mine = (x < TG.W/2) == (ax == 'ew')
    if half == 0: mine &= ~((other[0] == 2) & (other[1] > .6) & (other[1] < 4.5) & (c != 3) & (c != 4))
    else: mine &= ~np.isin(other[0], (3, 4))
    m[~mine | (c == 0)] = 0; return fg, m, c, s, z
src = functools.lru_cache(None)(src)
def move(dst, pic, mask, sg, ds):
    """Lays the masked part of a picture on the work sheet, ds cells further along the bridge."""
    (fg, m), (o, O) = pic, dst[2]; dx = int(round((O[0]-o[0]+sg*24*ds)*K)); dy = int(round((O[1]-o[1]+12*ds)*K)); ys, xs = np.where(mask & (m > .02)); Y, X = ys+dy, xs+dx
    ok = (Y >= 0) & (Y < dst[0].shape[0]) & (X >= 0) & (X < dst[0].shape[1]); dst[0][Y[ok], X[ok]] = fg[ys[ok], xs[ok]]; dst[1][Y[ok], X[ok]] = m[ys[ok], xs[ok]]
@functools.lru_cache(None)
def span(n, damaged, ew):
    """A whole span of n deck cells in its two layers: [(colour, cover, part, s, z)], and the place of s = 0."""
    ax = 'ew' if ew else 'ns'; sg = 1 if ew else -1; L = n+1; w, h = 24*(L+3), 12*(L+3)+TOP+20; O = (34 if ew else w-34, TOP+22); out = []
    for half in (0, 1):
        shape = (int(h*K), int(w*K)); D = (np.zeros(shape+(3,), np.float32), np.zeros(shape, np.float32)); d = lambda: (D[0], D[1], (TG.ITEMS[ax, half], O)); S = {'i': src(1, ax, half), 'd': src(2, ax, half)}
        def lay(name, mask, ds): q = S[name]; move(d(), (q[0], q[1]), mask(q[2], q[3], q[4]), sg, ds)
        if half == 0:
            at = 0
            for r in (ROAD_D[L] if damaged else [(0,)+r for r in ROAD[L]]):
                a, b = r[1], r[2]; lay('d' if r[0] else 'i', lambda c, s, z: ((c == 3) | (c == 4)) & (s >= (a if a else -9)) & (s < (b if b < 5 else 99)), at-a); at += b-a
        for j, p in enumerate(PANEL_D[L] if damaged else ['i'+q for q in PANEL[L]]):
            a = int(p[1]); lay(p[0], lambda c, s, z: (c == 1) & (s >= (a if a else -9)) & (s < (a+1 if a < 4 else 99)), j-a)
        if half == 1:
            for k in range(1, L): q = node(L, k, damaged); a = int(q[1]); lay(q[0], lambda c, s, z: (c == 2) & (abs(s-a) < .4), k-a)
        c, s, z = classes(ax, half, L, O, shape); out.append((D[0], D[1], c, s, z))
    return out, O
def lum(c): return c.mean(-1, keepdims=True)
def finish(c, m, ext, part=None, s=None, z=None):
    """The finish of the game: a little more light and contrast than the picture, snow on what faces up."""
    l = lum(c); steel = np.clip((c[..., :1]-c[..., 2:])/np.maximum(l, 8)*6-.35, 0, 1); k = -.55 if ext == 'SNO' else .6 if part is None else 1.0*(part != 3)[..., None]; c = np.clip(l+(c-l)*(1+k*steel)+(c*.10+3), 0, 255)  # the rust survives the palette
    if ext == 'SNO' and part is not None:
        white = np.array((222, 232, 243), np.float32); up = np.zeros_like(m); r = int(1.35*K); up[r:] = np.clip(m[r:]-m[:-r], 0, 1); up[:r] = m[:r]; top = up*(((part == 1) | (part == 2) | (part == 4)) & ((part != 1) | (z > TOP-6) | (z < 4)))
        road = (part == 3)*np.clip((np.abs(z/HW)-.60+.16*np.sin(s*7+z*9)+.12*np.sin(s*17.3)+.10*np.sin(s*41+z*23))/.25, 0, 1)*.9; e = np.clip(np.maximum(top*1.2, road), 0, 1)[..., None]; c = c*(1-e)+white*e
    return c
def shrink(c, m, x0, y0):
    """The FW x FH game pixels whose near corner lies at (x0, y0) of the work sheet, in work pixels."""
    q = np.zeros((FH*K, FW*K, 4), np.float32); h, w = m.shape; a0, b0 = max(0, x0), max(0, y0); a1, b1 = min(w, x0+FW*K), min(h, y0+FH*K)
    if a1 > a0 and b1 > b0: g = q[b0-y0:b1-y0, a0-x0:a1-x0]; g[..., 3] = m[b0:b1, a0:a1]; g[..., :3] = c[b0:b1, a0:a1]
    q = q.reshape(FH, K, FW, K, 4); al = q[..., 3].mean((1, 3)); return (q[..., :3]*q[..., 3:]).sum((1, 3))/np.maximum(q[..., 3].sum((1, 3)), 1e-3)[..., None], al
def centre(O, ew, at, cyp):
    """Near corner of the frame whose middle column and row cyp show the point s = at (w = z = 0) of the work sheet."""
    return int(round((O[0]+(24 if ew else -24)*at-FW/2)*K)), int(round((O[1]+12*at-cyp)*K))
def frames(n, damaged, ext, ew):
    """[(far layer, near layer)] for the slices k = 0 .. n+1 of a span."""
    q, O = span(n, damaged, ew); cyp = FH//2-35 if ew else FH//2-23; out = []
    q = [(finish(c, m, ext, part, s, z), m, np.where(part == 2, np.round(s)+A, s+A)) for c, m, part, s, z in q]
    for k in range(n+2): lo, hi = (k if k else -9), (k+1 if k <= n else 99); out.append([shrink(c, np.where((t >= lo) & (t < hi), m, 0), *centre(O, ew, k+.5-A, cyp)) for c, m, t in q])
    return out
# ---------------------------------------------------------------- fallen spans
STEEL = {2: [(2.5, 9, -2.75)], 3: [(-9, 2.45, 0), (2.5, 9, -1.95)], 4: [(-9, 2.45, 0), (2.5, 9, -1.)], 5: [(-9, 9, 0)], 6: [(-9, 2.45, 0), (2.5, 9, 1.)]}
SLAB = {2: [(-9, 1.2, -.1), (3.3, 9, -2.65)], 3: [(-9, 1.2, 0), (3.3, 9, -1.8)], 4: [(-9, 2.2, 0), (3.3, 9, -1.)], 5: [(-9, 9, .1)], 6: [(-9, 3.28, 0), (2.2, 9, 1.1)]}
def wreck(n, kind, ew, ext):
    """What lies on the ground under a fallen span of n deck cells, in slices k = 0 .. n+1 (0 and n+1 hold nothing); the frame's middle is the cell's middle."""
    ax = 'ew' if ew else 'ns'; sg = 1 if ew else -1; half = 0 if kind == 'truss' else 1; fg, m = sheet(3); o = TG.ITEMS[ax, half]; u, v = grid(sg, 5, o, m.shape); s = (u+v+3/12)/2
    X, Y = np.mgrid[0:m.shape[0], 0:m.shape[1]][::-1]; mine = ((X/K < TG.W/2) == ew) & ((Y/K < 144) == (half == 0)); w, h = 24*(n+6), 12*(n+6)+40; O = (70 if ew else w-70, 50); D = (np.zeros((h*K, w*K, 3), np.float32), np.zeros((h*K, w*K), np.float32))
    for a, b, ds in (STEEL if kind == 'truss' else SLAB)[n]: move((D[0], D[1], (o, O)), (fg, m), mine & (s >= a) & (s < b), sg, ds)
    u, v = grid(sg, n, O, D[1].shape); s = (u+v+3/12)/2; c = finish(D[0], D[1], ext if kind == 'truss' else 'TEM'); out = []
    for k in range(n+2): lo, hi = (k-1 if k > 1 else -9), (k if k < n else 99); out.append(shrink(c, np.where((s >= lo) & (s < hi), D[1], 0) if 0 < k <= n else D[1]*0, *centre(O, ew, k-.5, FH//2)))
    return out
def truss_stub(ew, end, ext):
    """The torn end of the truss that stays on its pier, bent down: its two layers, for the deck cell next to the pier; end 0 = west or north pier."""
    q, O = span(5, True, ew); L = 6; cyp = FH//2-35 if ew else FH//2-23; out = []; rnd = np.random.RandomState(5+end)
    for half, (c, m, part, s, z) in enumerate(q):
        t = s if end == 0 else L-s; jag = np.where(z > 6, .58-.25*half, .74)+.05*np.sin(z*2.3+end)+.03*np.sin(z*5.1+s*3); jag = np.where(part == 3, .62+.10*np.sin(z*9+end)+.07*np.sin(z*23), jag); on = (part != 0) & (part != 2) & (t < jag); c = finish(c, m, ext, part, s, z).copy()
        torn = on & (t > jag-.07) & (part != 3); c[torn] = c[torn]*.35+np.array((150, 140, 130))*.65; broken = on & (t > jag-.10) & (part == 3); c[broken] = c[broken]*.4+np.array((176, 170, 156))*.6
        C, M = np.zeros_like(c), np.zeros_like(m); ys, xs = np.where(on & (m > .02)); dy = (np.clip(t[ys, xs]-.25, 0, None)**1.5*np.where((part == 1) & (z > 6), 0, 11)[ys, xs]*K).astype(int)
        for e in (2, 1, 0): Y = np.clip(ys+dy+e, 0, m.shape[0]-1); C[Y, xs] = c[ys, xs]; M[Y, xs] = np.maximum(M[Y, xs], m[ys, xs])
        if half == 0: bars(C, M, O, ew, [(.6+.04*i % .1, -HW+.2+i*.22) for i in range(5)], end, L, K, lambda t: max(t-.25, 0)**1.5*11)
        out.append(shrink(C, M, *centre(O, ew, 1 if end == 0 else L-1, cyp)))
    return out
def bars(C, M, O, ew, at, end, L, K, sag):
    """Bare reinforcing bars out of a broken slab."""
    sg = 1 if ew else -1
    for i, (a, w) in enumerate(at):
        for f in np.linspace(0, 1, 60):
            t = a+f*(.20+.07*(i % 3)); s = t if end == 0 else L-t; x = (O[0]+sg*24*(s-w))*K; y = (O[1]+12*(s+w)+sag(a)+f*f*(4+2*(i % 2))+1.5)*K; x0, y0 = int(x), int(y); r = max(1, int(.42*K)); C[y0-r:y0+r, x0-r:x0+r] = (132, 78, 48); M[y0-r:y0+r, x0-r:x0+r] = 1
def slab_stub(deck, rgb, ew, end):
    """The broken end of the two-lane deck on its pier: the stock deck up to a jagged line, its broken face and bars. deck, rgb: palette picture and colours of one deck cell."""
    sg = 1 if ew else -1; h, w = deck.shape; cyp = h//2-35 if ew else h//2-23; Y, X = np.mgrid[0:h, 0:w]; u = (X+.5-w/2)*sg/24; v = (Y+.5-cyp)/12
    # the deck reaches over two lanes: its near edge is the lowest row of the road's plane
    W1 = 1.0; s = (u+v)/2; wide = (v-u)/2; side = wide > W1; t = np.where(side, u+W1, s)+.5; t = t if end == 0 else 1-t; jag = .50+.11*np.sin(wide*5.1+end*2)+.07*np.sin(wide*13+1); on = (deck > 0) & (t < np.where(side, .50+.11*math.sin(W1*5.1+end*2)+.07*math.sin(W1*13+1), jag))
    C, M = np.zeros((h*4, w*4, 3), np.float32), np.zeros((h*4, w*4), np.float32); up = lambda a: a.repeat(4, 0).repeat(4, 1); C[:] = up(rgb); M[:] = up(on.astype(np.float32)); rim = up(on & (t > jag-.09) & ~side); C[rim] = C[rim]*.35+np.array((182, 176, 162))*.65
    if end == 0:                                                                # the broken face looks at us
        for q in np.linspace(-1.95, W1, 900):
            a = .50+.11*math.sin(q*5.1)+.07*math.sin(q*13+1)-.5; x = (w/2+sg*24*(a-q))*4; y = (cyp+12*(a+q))*4
            for z in range(int((9+1.5*math.sin(q*17))*4)):
                i, j = int(x), int(y+z)
                if 0 <= i < w*4-1 and 0 <= j < h*4: g = 150-z*1.5+14*math.sin(q*43+z*.7); C[j, i:i+2] = (g, g*.96, g*.88); M[j, i:i+2] = 1
    bars(C, M, (w/2, cyp), ew, [(.0+.5+.05*(i % 2)-.5 if end == 0 else .0, -1.45+i*.29) for i in range(8)], 0 if end == 0 else 1, 0, 4, lambda t: 3) if end == 0 else bars(C, M, (w/2, cyp), ew, [(.02, -1.45+i*.29) for i in range(8)], 1, 0, 4, lambda t: 1)
    q = np.dstack((C*M[..., None], M)).reshape(h, 4, w, 4, 4).mean((1, 3)); return q[..., :3]/np.maximum(q[..., 3:], 1e-3), q[..., 3]
# ---------------------------------------------------------------- the truss in the water
MIRROR_ROW = 90                                                                 # row of a mirror frame that shows the road's middle line
def mirror_span(n, damaged, ew, ext):
    """The span as still water shows it: its steel underside, the side frames hanging upside down. Colour, cover and s of every pixel, and the place of s = 0."""
    (far, near), O = span(n, damaged, ew); sg = 1 if ew else -1; L = n+1; H = far[1].shape[0]+int(2*TOP*K); W = far[1].shape[1]; Y, X = np.mgrid[0:H, 0:W]; u, v = grid(sg, L, O, (H, W)); C = np.zeros((H, W, 3), np.float32); M = np.zeros((H, W), np.float32); S = np.full((H, W), -99., np.float32)
    f0, f1 = (finish(q[0], q[1], ext) for q in (far, near))
    def put(c, m, s): a = m[..., None]; C[:] = C*(1-a)+c*a; M[:] = np.maximum(M, m); S[m > .4] = s[m > .4]
    def turned(col, q, parts, s, row):
        """The pixels of some parts, taken from the row of the picture that this row of the water shows."""
        y = np.round((row+O[1])*K-.5).astype(int); ok = (y >= 0) & (y < q[1].shape[0]); y = np.where(ok, y, 0); put(col[y, X], np.where(ok & np.isin(q[2][y, X], parts) & ((q[2][y, X] != 1) | (q[4][y, X] < TOP+.5)), q[1][y, X], 0), s)
    y = v*12; ZT = TOP-4
    turned(f0, far, (1,), u-HW, 24*(u-HW-HW)-y)                                 # the far side
    turned(f1, near, (2,), (u+v-ZT/12)/2, y-2*ZT)                               # the struts over the road, now behind it
    ZB = 9; s = (u+v+ZB/12)/2; w = (v+ZB/12-u)/2; on = (abs(w) <= HW) & (s > -.05) & (s < L+.05)
    ref = (far[2] == 4) & (far[1] > .9); steel = np.median(f0[ref], 0); plank = np.array((88, 76, 62), np.float32) if ext != 'SNO' else np.array((84, 82, 80), np.float32)
    c = plank*(.50+.07*np.sin(np.floor(s*9)*2.4)+.04*np.sin(np.floor(s*9)*7.1+w*3))[..., None]; c[(s*9) % 1 < .16] *= .62                  # planks, across
    for at in (-HW*.5, 0, HW*.5): d = abs(w-at); c[d < .075] *= .55; c[d < .045] = steel*.80                                                # stringers, along
    d = abs((s+.5) % 1-.5); c[d < .10] *= .5; c[d < .055] = steel*.95                                                                      # cross beams, one under every upright
    put(c, on.astype(np.float32), s)
    turned(f0, far, (4,), u+HW, 24*(u+HW+HW)-y)                                 # the outer girder
    turned(f1, near, (1,), u+HW, 24*(u+HW+HW)-y)                                # the near side
    return C, M, S, O
def mirror_frames(n, damaged, ext, ew):
    """One picture for each slice k = 0 .. n+1 of a span."""
    c, m, s, O = mirror_span(n, damaged, ew, ext); out = []; t = s+A
    for k in range(n+2): lo, hi = (k if k else -9), (k+1 if k <= n else 99); out.append(shrink(c, np.where((t >= lo) & (t < hi), m, 0), *centre(O, ew, k+.5-A, MIRROR_ROW)))
    return out
