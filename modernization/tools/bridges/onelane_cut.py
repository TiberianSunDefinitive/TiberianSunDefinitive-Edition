"""Cut the finished Gemini pictures into the one-lane bridge files OLOBRDG01..28 and OLOBRDGE1..4 (.TEM and .SNO).

  py -I onelane_cut.py TEM=<picture> SNO=<picture> [--out DIR]

The picture is registered on onelane_guide.py's spans, reduced to game pixels, keyed off its blue, cut by the piece map and
put on the theatre palette (the same safe colours as the two-lane set). North-south pieces are the east-west ones mirrored
left to right; their near side then faces away from the light, so it is darkened the way the wide stock bridge does it.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np
from PIL import Image
import onelane_guide as GU
import gen_narrow_lowbridge as N
from tslib import load_pal, write_shp, read_shp
T = os.path.dirname(HERE); G = os.path.join(os.path.dirname(T), 'graphics', 'onelane_bridge')
CW, CH, CX, CY = 144, 96, 72, 48
MIRROR = {1: 10, 2: 11, 3: 12, 4: 13, 5: 15, 6: 14, 7: 16, 8: 18, 9: 17, 19: 25, 20: 26, 21: 23, 22: 24, 27: 28}
SLOT_OF = {}
for n, (r, i, p) in enumerate(GU.SLOTS): SLOT_OF[p] = n            # 19 and 21: the last one (row 2) is overwritten below
SLOT_OF[21], SLOT_OF[19] = 0, 5                                     # the shore ends come from the intact span
def mask_of(a):
    """Share of not-background, 0..1, from the blue excess."""
    a = a.astype(np.float32); ex = a[..., 2]-np.maximum(a[..., 0], a[..., 1])
    key = np.median(np.concatenate([a[:40].reshape(-1, 3), a[-40:].reshape(-1, 3)]), 0)
    full = key[2]-max(key[0], key[1])
    return 1-np.clip((ex-.12*full)/(.70*full), 0, 1), key
def register(pic, gm):
    """Shift and scale that lay the picture's silhouette on the guide's (found at 2 steps to a game pixel)."""
    S = 2; w, h = GU.W*S, GU.H*S
    g = np.asarray(Image.fromarray((gm*255).astype(np.uint8)).resize((w, h), Image.BOX), np.float32)/255
    m, _ = mask_of(np.asarray(pic)); mi = Image.fromarray((m*255).astype(np.uint8))
    best = None
    for rng, st in ((.02, .005), (.005, .00125)):
        bx, by = (best[1], best[2]) if best else (1., 1.)
        for sx in np.arange(bx-rng, bx+rng+1e-9, st):
            for sy in np.arange(by-rng, by+rng+1e-9, st):
                q = np.zeros((h, w), np.float32); r = mi.resize((round(w*sx), round(h*sy)), Image.BOX)
                a = np.asarray(r, np.float32)/255; hh, ww = min(h, a.shape[0]), min(w, a.shape[1]); q[:hh, :ww] = a[:hh, :ww]
                c = np.fft.irfft2(np.fft.rfft2(g)*np.conj(np.fft.rfft2(q)), (h, w))
                y, x = np.unravel_index(c.argmax(), c.shape); v = c.max()/np.sqrt((q**2).sum()*(g**2).sum())
                if best is None or v > best[0]: best = (v, sx, sy, (x if x < w//2 else x-w)/S, (y if y < h//2 else y-h)/S)
    return best
def reduce_pic(path):
    pic = Image.open(path).convert('RGB'); _, ids, _ = GU.make()
    v, sx, sy, dx, dy = register(pic, (ids > 0).astype(np.float32))
    print(os.path.basename(path), pic.size, 'match %.3f scale %.4f %.4f shift %.1f %.1f px' % (v, sx, sy, dx, dy))
    W4, H4 = GU.W*4, GU.H*4                                        # 4 steps to a game pixel
    q = pic.resize((round(W4*sx), round(H4*sy)), Image.LANCZOS)
    key = tuple(int(c) for c in mask_of(np.asarray(pic))[1]); c = Image.new('RGB', (W4, H4), key); c.paste(q, (round(dx*4), round(dy*4)))
    a = np.asarray(c, np.float32); m, k = mask_of(a)
    fg = np.clip((a-(1-m[..., None])*k)/np.maximum(m[..., None], .25), 0, 255)   # take the blue out of the edge
    fg[..., 2] = np.minimum(fg[..., 2], np.maximum(fg[..., 0], fg[..., 1])*1.12)
    wsum = m.reshape(GU.H, 4, GU.W, 4).sum((1, 3)); col = (fg*m[..., None]).reshape(GU.H, 4, GU.W, 4, 3).sum((1, 3))/np.maximum(wsum, 1e-3)[..., None]
    return col, wsum/16, ids
def owner_map(ids):
    k = GU.K; small = ids.reshape(GU.H, k, GU.W, k).transpose(0, 2, 1, 3).reshape(GU.H, GU.W, -1)
    o = np.zeros((GU.H, GU.W), int); cnt = np.zeros((GU.H, GU.W))
    for n in range(1, len(GU.SLOTS)+1):
        c = (small == n).sum(-1); t = c > cnt; o[t] = n; cnt[t] = c[t]
    for _ in range(3):                                             # reach 3 px past the guide for splinters and grain
        z = o == 0
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            s = np.roll(o, (dy, dx), (0, 1)); t = z & (o == 0) & (s > 0); o[t] = s[t]
    return o
def near_side(p, yy, xx):
    """True for pixels of the edge beam under the deck on the side that faces the viewer."""
    h = np.array([[GU.height(p, 0)]])
    # front edge of the deck at w = HALF: sy = 12 (s + HALF) - z, with s from sx = 24 (s - HALF)
    s = (xx-CX)/24+GU.HALF; z = np.vectorize(lambda q: GU.height(p, float(np.clip(q, -.5, .5))))(s)
    return (yy-CY) > 12*(s+GU.HALF)-z+1
def frame(col, al, pal, q):
    idx = np.zeros((CH, CW), np.uint8)
    for y, x in zip(*np.where(al >= .5)):
        b = (((x & 1)*2+(y & 1)*3)-2.5)*1.2
        idx[y, x] = q(tuple(col[y, x]+b))
    ys, xs = np.where(idx)
    if not len(ys): return N.empty_frame()
    x0, x1, y0, y1 = xs.min(), xs.max()+1, ys.min(), ys.max()+1
    return dict(x=int(x0), y=int(y0), w=int(x1-x0), h=int(y1-y0), flags=3, color=(0, 0, 0, 0), res=0, pix=bytearray(idx[y0:y1, x0:x1].tobytes()))
def cut(path, th, out):
    col, al, ids = reduce_pic(path); own = owner_map(ids)
    if th == 'SNO':                                                # warm the grey timber towards the two-lane set, leave the snow white
        lum = col.mean(-1, keepdims=True); t = np.clip((175-lum)/35, 0, 1)
        col = col*(1-t)+col*np.array([.99, .85, .62])*t
    pal = load_pal(os.path.join(T, 'batch12', 'raw', f'ISO{th}.PAL')); q = N.build_quantizer(pal, N.SAFE_TEM_INDICES if th == 'TEM' else N.SAFE_SNO_INDICES)
    yy, xx = np.mgrid[:CH, :CW]; ends = {}; made = 0
    for p, ns in MIRROR.items():
        n = SLOT_OF[p]; r, i, _ = GU.SLOTS[n]; ox, oy = GU.centre(r, i)
        c = np.zeros((CH, CW, 3), np.float32); a = np.zeros((CH, CW), np.float32)
        for y in range(CH):
            Y = y-CY+oy
            if not 0 <= Y < GU.H: continue
            for x in range(CW):
                X = x-CX+ox
                if 0 <= X < GU.W and own[Y, X] == n+1: c[y, x], a[y, x] = col[Y, X], al[Y, X]
        # mirrored piece: same picture about the cell's middle, near side in shade
        dark = near_side(p, yy, xx)[..., None] if p != 27 else np.zeros((CH, CW, 1), bool)
        c2 = np.where(dark, c*.80, c); c2 = np.roll(c2[:, ::-1], 1, 1); a2 = np.roll(a[:, ::-1], 1, 1)
        for k, cc, aa in ((p, c, a), (ns, c2, a2)):
            f = frame(cc, aa, pal, q); assert f['w'], k
            write_shp(os.path.join(out, f'OLOBRDG{k:02d}.{th}'), CW, CH, [f]+[N.empty_frame()]*5); ends[k] = f; made += 1
    for e, k in ((1, 19), (2, 21), (3, 23), (4, 25)):
        write_shp(os.path.join(out, f'OLOBRDGE{e}.{th}'), CW, CH, [ends[k], N.empty_frame()]); made += 1
    print(th, made, 'files')
if __name__ == '__main__':
    out = os.path.join(G, 'stage', 'PCACHE')
    av = sys.argv[1:]
    if '--out' in av: out = av[av.index('--out')+1]; del av[av.index('--out'):av.index('--out')+2]
    os.makedirs(out, exist_ok=True)
    for a in av: th, p = a.split('=', 1); cut(p, th, out)
