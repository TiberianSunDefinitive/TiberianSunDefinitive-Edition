"""Dusting: fine powder snow where the sprite has its blue frost pixels. Laid over <KEY>_sn (or the accepted picture), written to trial/<KEY>_du.
The sprite says where and how much; the grain is made here at 4x (crisp specks, no clouds) and catches along shingle rows and in joints.
  py snow_dust.py ABAN06_A0 ...  [k=strength]
"""
import sys, os, json, shutil, re, glob, ast
sys.path.insert(0, 'F:/SUN-DEV/modernization/tools/garrison_art')
import prep as P, numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter as gf, zoom, maximum_filter, distance_transform_edt
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/'; W = np.array([.30, .59, .11])
def ss(x, a, b): t = ((x-a)/(b-a)).clip(0, 1); return t*t*(3-2*t)
def rank(n): return n.ravel().argsort().argsort().reshape(n.shape)/n.size
# roof areas: taken from the snow scripts (roofs=, keep=); the four accepted pictures have none there, so they stand here
ROOF = {'ABAN09_A0': [[(201,29),(368,108),(340,158),(305,213),(230,183),(224,182),(182,113),(145,133),(138,133)]], 'ABAN15_A0': [[(180,28),(268,70),(228,126),(142,83)]],
        'ABAN13_A0': [[(167,26),(252,67),(216,119),(146,87),(134,80),(150,52)]]}
KEEP = {'ABAN15_A0': [[(218,60),(235,60),(238,78),(227,86),(218,80)]],
        'ABAN13_A0': [[(152,57),(180,39),(200,50),(200,70),(185,76),(165,78),(152,72)], [(206,62),(222,62),(222,78),(208,78)]]}
def areas(k):
    T = os.path.dirname(os.path.abspath(__file__))+'/'; n = k[4:6]; fn = T+'snowprep/k%s.py' % n
    t = open(fn).read() if os.path.exists(fn) else ''
    if not t:
        t = open(T+'snow_layer_keys.py').read(); i = t.find("'%s'" % k); t = '' if i < 0 else t[i:re.search(r"\n '|\n}\)", t[i+5:]).start()+i+5]
    def grab(name):
        L = []
        for m in re.finditer(name+r'=\[', t):
            i = m.end()-1; d = 0
            for j in range(i, len(t)):
                d += (t[j] in '[(')-(t[j] in '])')
                if d == 0: break
            for q in re.findall(r'\(([\d\s.,-]+)\)', t[i:j+1]):
                v = [float(x) for x in q.split(',') if x.strip()]
                if len(v) >= 6 and len(v) % 2 == 0: L.append(list(zip(v[::2], v[1::2])))
        return L
    return ROOF.get(k) or grab('roofs'), KEEP.get(k) or grab('keep')
def poly(L, h):
    i = Image.new('L', (h[1]*4, h[0]*4))
    for p in L: ImageDraw.Draw(i).polygon([(x*4, y*4) for x, y in p], fill=255)
    return np.asarray(i.resize((h[1], h[0]), Image.BOX), np.float32)/255
def src(k):
    for d in ('trial/%s_sn' % k, 'trial/%s_hs' % k, 'fitted/%s' % k):
        if os.path.isdir(G+d): return G+d
def dust(k, K=1.0, out=None):
    d = src(k); im = np.asarray(Image.open(d+'/master4x.png').convert('RGBA'), np.float32); acc = np.asarray(Image.open(d+'/accent4x.png').convert('L'), np.float32)/255
    f = json.load(open(d+'/fit.json')); o, _ = P.body(f['name'], f['th'], 0); o = P.crop(o, (o.shape[1]//2, o.shape[0]//2), f['box'], 0).astype(np.float32)
    sp, sa = o[..., :3], (o[..., 3] > 0).astype(np.float32)
    blue = sp[..., 2]-sp[..., 0]; y = sp@W
    amt = ss(blue, 6, 62)*sa*ss(y, 22, 70)                                 # sprite: how frosty is this pixel
    up = lambda v, sg: zoom(gf(v, sg), 4, order=1)                        # fine = pixel by pixel (about one shingle), broad = the drift of it
    a = (.5*up(amt, .28)/(up(sa, .28)+1e-3) + .5*up(amt, .8)/(up(sa, .8)+1e-3)).clip(0, 1)
    rgb, al = im[..., :3], im[..., 3]/255; a = a[:al.shape[0], :al.shape[1]]; Y = rgb@W
    warm = ss(rgb[..., 0]-rgb[..., 2], 22, 48)*ss(Y, 45, 90)                # sandbags, boards, plates stay bare
    thick = ((gf(Y, .6) > 112) & (rgb[..., 2] >= rgb[..., 0]-4)).astype(np.float32)
    snow = ss(gf(thick, .5), .35, .95)                               # the thick snow keeps its own edge and shading
    roof, keep = areas(k); h = Y.shape; R = gf(poly(roof, h)*(1-poly(keep, h)), .7)
    free = (1-gf(maximum_filter(acc, 3), .6)).clip(0, 1)*(1-warm)*(1-snow)*(al > .9)*R
    near = np.exp(-distance_transform_edt(thick < .5)/9)                   # drifts thin out into powder
    a = (a*(1+.35*near) + .10*near*(a > .05)).clip(0, 1)
    r = np.random.default_rng(sum(map(ord, k))); N = lambda sg: (lambda x: x/x.std())(gf(r.standard_normal(h), sg))
    g = Y-gf(Y, 1.6); g = (g/(np.sqrt(gf(g*g, 6))+2)).clip(-2, 2)           # joints are dark lines: powder lies on the edge below them
    edge = np.roll(-g, 1, 0).clip(0, 2)
    grain = 1 + .20*N(.5) + .16*N(1.0) + .22*edge                          # matt, broken up, never a smooth cloud
    rimgap = np.exp(-distance_transform_edt(thick < .5)/2.2)*R              # no dark outline round the thick snow: it runs out into powder
    op = (np.maximum(a**.85*.58, .42*rimgap*(thick < .5))*grain.clip(.25, 1.8)*free*K).clip(0, .78)
    lit = (gf(np.minimum(Y, 95), 6)/58).clip(.62, 1.0)                                      # in shaded faces the powder is darker
    col = np.array([182., 197., 226.])*lit[..., None]*(1+.10*g[..., None])  # the roofing shows through
    res = rgb*(1-op[..., None]) + col*op[..., None]
    t = G+'trial/%s_du' % k if out is None else out; os.makedirs(t, exist_ok=True)
    Image.fromarray(np.dstack([res.clip(0, 255), im[..., 3]]).round().astype(np.uint8)).save(t+'/master4x.png')
    shutil.copy(d+'/accent4x.png', t); shutil.copy(d+'/fit.json', t); print(k, d[len(G):], 'cover', round(float(op[al > .9].mean()), 3))
if __name__ == '__main__':
    K = [float(x[2:]) for x in sys.argv[1:] if x.startswith('k=')]
    for k in [x for x in sys.argv[1:] if '=' not in x]: dust(k, *(K[:1]))
