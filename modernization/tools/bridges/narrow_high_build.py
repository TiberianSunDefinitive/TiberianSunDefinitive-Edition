"""Files of the narrow elevated road bridges (branch highbridge-4801): the two-lane one and the one-lane steel truss.

  py -I narrow_high_build.py OUT        writes into OUT, for both theatres: NHBRDG, THBRDG, their fallen spans NHWRCK, THWRCK (.TEM .SNO), the tile set NHRD01..24 (.TEM .SNO)

Nothing is copied off by hand: the bank ends, piers, road and two-lane deck are the stock pieces with strips taken out along the bridge; the
truss and the wrecks are cut from the Gemini pictures raw/truss_b1..3.jpg (truss_cut.py).
Tiles, twelve for each bridge (first two lanes, then the truss):
  0 west end  1 east end  2 pier  3 north end  4 south end  5 pier   6 road E-W  7 its west end  8 its east end  9 road N-S  10 north end  11 south end
Truss frames: ((axis*2+damaged)*30+first(n)+k)*2+layer, n = 2..6 deck cells between two solid cells, k = 0..n+1 (0 and n+1 are the half
cells on the solid ground), layer 0 = roadway and far side, 1 = near side and struts; first(n) = 4+5+.. of the shorter spans.
Fallen spans: see fallen().
Railway: tiles 24..29 are the ends and piers of the two-cell bridge with track (a track in each lane), 30..35 those of the truss; the track is
the game's own, lifted off the stock railway bridge. Decks: NHBRDG 18..35 (shadows from 36), truss roadways THBRDG 360+(axis*2+damaged)*30+first(n)+k,
wrecks and torn ends 68.. of both NHWRCK and THWRCK.
"""
import functools, os, struct, sys, math
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np
from PIL import Image
import highbridge_ref as H, gen_narrow_lowbridge as GN, truss_cut as C
from tslib import read_shp, write_shp
T = H.T; ROWS = T.diamond_rows(); G = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'graphics', 'highbridge_narrow')
HEADS = (1, 3, 7, 4, 6, 12); ROAD = (1, 10, 11, 2, 14, 13)                      # numbers in the Bridges and Paved Roads sets
KEEP = {'two': {5: (0, 1, 2, 4), 3: (0, 1)}, 'truss': {5: (0, 2, 4), 3: (1,)}}  # rows of cells that stay, of a bridge piece and of a road piece
CUTS = {'two': ((-999, -21, 0), (-9, 9, 12), (21, 999, 24)), 'truss': ((-999, -24, 0), (24, 999, 48)),
        'pier': ((-999, -33, -9), (33, 999, 57))}                               # (from, to, shift toward the far side) in steps of c; a cell is 24
# ---------------------------------------------------------------- tiles
def load(th, ext, name, k):
    t = T.theatre(th); s = [i for i, q in enumerate(t.sets) if q[0] == name][0]; return T.Tmp(T.read(t.tile_file(s, k-1)))
def cell_xy(q): return 24*(q[0]-q[1])-24, 12*(q[0]+q[1])
def layers(m):
    """Diamond pixels per level and the upright pixels of a tile, as {(x, y): (colour, depth)}; depth = -(ground row)."""
    flat, up = {}, {}
    for i, c in enumerate(m.cells):
        if not c: continue
        x0, gy = cell_xy((i % m.cx, i//m.cx)); y0 = gy-12*c['height']; f = flat.setdefault(c['height'], {}); n = 0
        for j, a, w in ROWS:
            for q in range(a, a+w): f[(x0+q, y0+j)] = (c['pix'][n], (c['z'][n] if c['z'] else 23-j)-gy); n += 1
        if c['extra']:
            o = c['off']+c['extra_z_off']; z = m.data[o:o+c['ew']*c['eh']] if c['extra_z_off'] and c['flags'] & 2 else None
            for p, v in enumerate(c['extra']):
                if not v: continue
                k = (x0+c['ex']-c['x']+p % c['ew'], y0+c['ey']-c['y']+p//c['ew']); d = (z[p] if z else 0)-gy
                if k not in up or d <= up[k][1]: up[k] = (v, d)
    return flat, up
def block(up, cells, ew, top, pal):
    """The pier under the truss: one plain concrete block, its faces taken from the stock pier."""
    sg = 1 if ew else -1; W, M, Z, N = .62, 1.5, 12*top, 4; new = {}
    P = lambda s, w, z: (sg*24*(s-w), 12*(s+w)-z)
    @functools.lru_cache(None)
    def near(x, y):
        return min(((q[0]-x)**2*4+(q[1]-y)**2, v[0]) for q, v in up.items() if abs(q[0]-x) < 16 and abs(q[1]-y) < 40)[1] if (x, y) not in up else up[(x, y)][0]
    def pick(s, w, z): x, y = P(s, w, z); return near(math.floor(x), math.floor(y))
    def put(s, w, z, v, d=0):
        x, y = P(s, w, z); x, y = math.floor(x), math.floor(y); k = (x, y); e = (v, 23-(y+round(z))-d)
        if k not in new or e[1] <= new[k][1]: new[k] = e
    T1 = [i/(24*N) for i in range(24*N)]; ZS = [i/2 for i in range(2*Z)]; grey = {v for v, d in up.values() if v and pal[v].max()-pal[v].min() < 34}; grey = sorted(grey)
    @functools.lru_cache(None)
    def lit(v, gain, base): q = pal[v].mean()*gain+base; t = pal[v]*(q/max(pal[v].mean(), 1)); return min(grey, key=lambda g: ((pal[g]-t)**2).sum())
    stone = lambda w, z: pick(1.02, 1.3+w % 2.4, z)                                                                # the stock end wall
    for s in T1:
        for q in range(int(2*W*24*N)): w = -W+q/(24*N); put(s, M+w, Z, lit(stone(w+W+.3, 8+s*22), .45, 92), 1)      # top
    for s in T1:
        for z in ZS: put(s, M+W, z, lit(stone(s*.9+.9, z), *((1.1, 34) if ew else (.8, 4))))                        # long side
    for q in range(int(2*W*24*N)):
        for z in ZS: w = -W+q/(24*N); put(1, M+w, z, stone(w+W, z))                                                 # end
    for c in cells.values():
        if c['h'] == top:
            n = 0
            for j, a, w in ROWS:
                for i in range(a, a+w): c['pix'][n] = new.get((c['x0']+i, c['y0']+j), (c['pix'][n],))[0]; n += 1
    return new
def narrow(m, kind, ew, ext, piece, road):
    """The tile of a narrower bridge: whole rows of cells go, and strips of the picture with them."""
    rows = m.cy if ew else m.cx; length = m.cx if ew else m.cy; keep = KEEP[kind][rows]; mid = (rows-1)/2
    at = (lambda r, l: (l, r)) if ew else (lambda r, l: (r, l)); flat, up = layers(m); sg = 1 if ew else -1
    top = max(c['height'] for c in m.cells if c)
    x, y = cell_xy(at(mid, 0)); C0 = (y+12-12*top)-sg*(x+24)/2                   # c = 0: the middle of the road
    cuts = CUTS['pier' if kind == 'truss' and piece in (2, 5) else kind]
    def back(px, py):                                                           # where the pixel came from
        c = py-sg*px/2-C0
        for a, b, s in cuts:
            if a <= c+s < b: return px-sg*s, py+s//2 if s >= 0 else py-(-s)//2, s
        return None
    new = {}
    for (px, py), (v, d) in up.items():
        c = py-sg*px/2-C0; s = next((s for a, b, s in cuts if a <= c < b), None)
        if s is None: continue
        h = (23-d)-py
        if cuts is CUTS['pier'] and h > 12*top+1: continue                       # no railing on the truss piers
        if kind == 'truss' and piece < 5 and h > 12*top+1:                       # no railing beside the truss either
            f = (py+h)/12; l = (f+sg*px/24)/2
            if (piece in (0, 3) and l > 1.45) or (piece in (1, 4) and l < .6): continue
        k = (px+sg*s, py-(s//2 if s >= 0 else -((-s)//2))); e = (v, d+s/2)
        if k not in new or e[1] < new[k][1]: new[k] = e
    cells = {}
    for nr, r in enumerate(keep):
        for l in range(length):
            q = at(r, l); c = m.cells[q[1]*m.cx+q[0]]
            if not c: continue
            t = at(nr, l); x0, gy = cell_xy(t); y0 = gy-12*c['height']; f = flat[c['height']]; pix = bytearray(); n = 0
            for j, a, w in ROWS:
                for i in range(a, a+w):
                    b = back(x0+i, y0+j); v = f.get((int(b[0]), int(b[1]))) if b else None
                    if v is None or not v[0]:                                   # nothing there: the cell's own pixel
                        v = (c['pix'][n],)
                    pix.append(v[0]); n += 1
            cells[t] = dict(h=c['height'], type=c['tile_type'], ramp=c['ramp'], low=c['low'], high=c['high'], flags=c['flags'], pix=pix, gy=gy, x0=x0, y0=y0, ext={})
    if cuts is CUTS['pier']: new = block(up, cells, ew, top, np.array(T.palette(ext)).astype(float))
    size = (length, len(keep)) if ew else (len(keep), length)
    for (px, py), (v, d) in new.items():                                        # every upright pixel to a cell whose depth range holds it
        best = None
        for t, c in cells.items():
            z = d+c['gy']
            if 0 <= z <= 200:
                far = abs(px-c['x0']-24)+abs(py-c['y0']-12)*(1 if c['h'] == 0 else 2)
                if best is None or far < best[0]: best = (far, t, int(z))
        if best: cells[best[1]]['ext'][(px-cells[best[1]]['x0'], py-cells[best[1]]['y0'])] = (v, best[2])
    if kind == 'truss' and piece in (0, 1, 3, 4): back_wall(new, cells, at(0, 1 if piece in (0, 3) else 0), ew)
    return size, cells
def back_wall(new, cells, t, ew):
    """The face of the bank behind the truss's end: nothing of the truss hides it, so the low cell beside the road carries it."""
    c = cells[t]; pool = {}
    for (x, y), (v, d) in sorted(new.items()):
        h = int(23-d-y)
        if 0 <= h < 48: pool.setdefault(h, []).append(v)
    last = None
    for z in range(48):
        row = pool.get(z) or last; last = row
        if not row: continue
        for i in range(24):
            x, b = (24+i, i//2) if ew else (i, 12-(i+1)//2)
            if (x, b-z) not in c['ext']: c['ext'][(x, b-z)] = (row[(i+z//9*5) % len(row)], 23-b)
def tmp_bytes(size, cells):
    w, h = size; b = bytearray(struct.pack('<4i', w, h, 48, 24))+bytearray(4*w*h)
    for (x, y), c in cells.items():
        struct.pack_into('<I', b, 16+4*(y*w+x), len(b)); X, Y = 24*(x-y), 12*(x+y); e = c['ext']; z = bytes(23-j for j, a, n in ROWS for _ in range(n))
        ex = ey = ew = eh = eo = ez = 0; px = pz = b''
        if e:
            xs = [k[0] for k in e]; ys = [k[1] for k in e]; ex, ey = min(xs), min(ys); ew, eh = max(xs)-ex+1, max(ys)-ey+1; px = bytearray(ew*eh); pz = bytearray(ew*eh)
            for (i, j), (v, d) in e.items(): px[(j-ey)*ew+i-ex] = v; pz[(j-ey)*ew+i-ex] = d
            eo, ez = 52+1152, 52+1152+ew*eh
        fl = (c['flags'] & ~3) | 2 | (1 if e else 0)
        q = struct.pack('<9iI', X, Y, eo, 52+576, ez, X+ex if e else 0, Y+ey-0 if e else 0, ew, eh, fl & 0xFFFFFFFF)
        q += struct.pack('<Bbb', c['h'], c['type'], c['ramp'])+c['low']+c['high']; b += q.ljust(52, b'\0')+c['pix']+z+px+pz
    return bytes(b)
def tiles(th, ext):
    out = []
    stock = {ew: load(th, ext, 'TrainBridges', 1 if ew else 4).cells[6 if ew else 2]['pix'] for ew in (True, False)}
    for kind in ('two', 'truss'):
        for piece, k in enumerate(HEADS): out.append(tmp_bytes(*narrow(load(th, ext, 'Bridges', k), kind, piece < 3, ext, piece, False)))
        for piece, k in enumerate(ROAD): out.append(tmp_bytes(*narrow(load(th, ext, 'Paved Roads', k), kind, piece < 3, ext, piece+6, True)))
    for kind in ('two', 'truss'):
        for piece, k in enumerate(HEADS):
            size, cells = narrow(load(th, ext, 'Bridges', k), kind, piece < 3, ext, piece, False)
            for c in cells.values():
                if c['h'] == 4 and c['type'] == 11: c['type'] = 6; c['pix'] = bytearray(stock[piece < 3])
            out.append(tmp_bytes(size, cells))
    return out
# ---------------------------------------------------------------- railway track
@functools.lru_cache(None)
def track(ext, ew, damaged=False):
    """The track on one cell, {(x, y) from the cell's middle: colour}: what the stock railway bridge has over the road bridge."""
    def pic(n):
        W, Hh, fr = read_shp(T.read(n+'.'+ext)); f = fr[(0 if ew else 9)]; a = np.zeros((Hh, W), np.uint8); a[f['y']:f['y']+f['h'], f['x']:f['x']+f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w']); return a
    a, b = pic('RAILBRDG'), pic('BRIDGE'); cy = a.shape[0]//2-(35 if ew else 23); cx = a.shape[1]//2
    return {(x-cx, y-cy): int(a[y, x]) for y, x in zip(*np.where(a != 0)) if abs(x+.5-cx)/24+abs(y+.5-cy)/12 <= 1.0}
def lay_track(a, ext, ew, lanes, cyp, on=None):
    """Lays it on a picture of one cell of the deck, only where the picture has a deck. lanes: cells across, 0 the near one."""
    a = a.copy(); sg = 1 if ew else -1; h, w = a.shape
    for lane in lanes:
        for along in (-1, 0, 1):
            for (x, y), v in track(ext, ew).items():
                X, Y = w//2+x+sg*24*(lane+along), cyp+y+12*(along-lane)
                if 0 <= X < w and 0 <= Y < h and a[Y, X] and (on is None or on[Y, X]): a[Y, X] = v
    return a
def whole(f, W, Hh):
    a = np.zeros((Hh, W), np.uint8)
    if f['w']: a[f['y']:f['y']+f['h'], f['x']:f['x']+f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w'])
    return a
# ---------------------------------------------------------------- two-lane deck
def frame(idx):
    ys, xs = np.where(idx)
    if not len(ys): return GN.empty_frame()
    x0, x1, y0, y1 = xs.min(), xs.max()+1, ys.min(), ys.max()+1
    return dict(x=int(x0), y=int(y0), w=int(x1-x0), h=int(y1-y0), flags=3, color=(0, 0, 0, 0), res=0, pix=bytearray(idx[y0:y1, x0:x1].tobytes()))
def deck_two(ext):
    W, Hh, fr = read_shp(T.read('BRIDGE.'+ext)); out = []
    for k, f in enumerate(fr):
        a = np.zeros((Hh, W), np.uint8); o = np.zeros((Hh, W), np.uint8); sg = 1 if k % 18 < 9 else -1; my = Hh//2-35 if sg > 0 else Hh//2-23
        if f['w']: a[f['y']:f['y']+f['h'], f['x']:f['x']+f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w'])
        for y, x in zip(*np.where(a)):
            c = y-my-sg*(x-W/2)/2; s = next((s for p, q, s in CUTS['two'] if p <= c < q), None)
            if s is not None and 0 <= x+sg*s < W and y-s//2 >= 0: o[y-s//2, x+sg*s] = a[y, x]
        out.append(frame(o))
    return W, Hh, out
# ---------------------------------------------------------------- truss and fallen spans
def painter(ext):
    """Colour and cover of a picture to the theatre's palette."""
    pal = T.palette(ext); q = GN.build_quantizer(pal, GN.SAFE_TEM_INDICES if ext == 'TEM' else getattr(GN, 'SAFE_SNO_INDICES', GN.SAFE_TEM_INDICES))
    def paint(rgb, al):
        i = np.zeros(al.shape, np.uint8)
        for y, x in zip(*np.where(al >= .33)): i[y, x] = q(tuple(rgb[y, x]+(((x & 1)*2+(y & 1)*3)-2.5)*1.2))
        return frame(i)
    return paint
def deck_truss(ext):
    """The slices in two layers, ((axis*2+damaged)*30+first(n)+k)*2+layer, then what the water shows of them, 240+(axis*2+damaged)*30+first(n)+k."""
    paint = painter(ext); kinds = [(n, dam, ext, ew) for ew in (True, False) for dam in (False, True) for n in range(2, 7)]
    return C.FW, C.FH, [paint(*lay) for q in kinds for pr in C.frames(*q) for lay in pr]+[paint(*f) for q in kinds for f in C.mirror_frames(*q)]
def fallen(kind, ext, deck):
    """60 slices of the wreck, (axis*30+first(n)+k), then the torn ends: (axis*2+end)*2+layer."""
    paint = painter(ext); pal = np.array(T.palette(ext)).astype(np.float32); out = [paint(*f) for ew in (True, False) for n in range(2, 7) for f in C.wreck(n, kind, ew, ext)]; W, H2, fr = deck
    for ew in (True, False):
        for end in (0, 1):
            if kind == 'truss': out += [paint(*f) for f in C.truss_stub(ew, end, ext)]; continue
            f = fr[0 if ew else 9]; a = np.zeros((H2, W), np.uint8); a[f['y']:f['y']+f['h'], f['x']:f['x']+f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w'])
            rgb, al = C.slab_stub(a, pal[a], ew, end); q = np.zeros((C.FH, C.FW, 4), np.float32); y0, x0 = C.FH//2-H2//2, C.FW//2-W//2; Y0, X0 = max(0, -y0), max(0, -x0)
            part = np.dstack((rgb, al))[Y0:Y0+C.FH, X0:X0+C.FW]; q[max(0, y0):max(0, y0)+part.shape[0], max(0, x0):max(0, x0)+part.shape[1]] = part; out += [paint(q[..., :3], q[..., 3]), frame(np.zeros((C.FH, C.FW), np.uint8))]
    return C.FW, C.FH, out
def railway(ext, two, truss, wrecks):
    """The same pictures with track on them: the two-lane deck between its road frames and the shadows, the rest after the others."""
    pal = np.array(T.palette(ext)).astype(float); light = pal.mean(1) > (62 if ext == 'TEM' else 70); cyp = lambda h, ew: h//2-(35 if ew else 23); W, Hh, fr = two
    two = W, Hh, fr[:18]+[frame(lay_track(whole(f, W, Hh), ext, k < 9, (0, 1), cyp(Hh, k < 9))) for k, f in enumerate(fr[:18])]+fr[18:]+fr[18:]
    W, H2, f = truss; q = [(ew, n) for ew in (True, False) for dam in (0, 1) for n in range(2, 7) for k in range(n+2)]; truss = W, H2, f+[frame(lay_track(whole(f[2*i], W, H2), ext, ew, (0,), cyp(H2, ew))) for i, (ew, n) in enumerate(q)]; out = []
    for kind, (W, H2, f) in zip(('two', 'truss'), wrecks):
        lanes = (0, 1) if kind == 'two' else (0,); more = []
        for k, g in enumerate(f):
            a = whole(g, W, H2); ew = k < 30 if k < 60 else k < 64
            if k < 60: a = lay_track(a, ext, ew, lanes, H2//2+1, light[a])      # what still lies on the slabs and the planks
            elif k % 2 == 0: a = lay_track(a, ext, ew, lanes, cyp(H2, ew))
            more.append(frame(a))
        out.append((W, H2, f+more))
    return two, truss, out
if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for th, ext in (('TEMPERATE', 'TEM'), ('SNOW', 'SNO')):
        ts = tiles(th, ext)
        for k, b in enumerate(ts): T.Tmp(b); open(os.path.join(out, 'NHRD%02d.%s' % (k+1, ext)), 'wb').write(b)
        if 'only-tiles' in sys.argv: continue
        road = deck_two(ext); two, truss, wrecks = railway(ext, road, deck_truss(ext), [fallen(k, ext, road) for k in ('two', 'truss')])
        for name, q in (('NHBRDG', two), ('THBRDG', truss), ('NHWRCK', wrecks[0]), ('THWRCK', wrecks[1])): write_shp(os.path.join(out, name+'.'+ext), *q)
        print(ext, len(ts), 'tiles,', [len(q[2]) for q in (two, truss, *wrecks)], 'frames')
