"""Pods, owner-8: keep the detailed picture, change only the paint effects.
Airbrushed rust and colour clouds on the hull become crisp flakes at the same places, with about the same cover.
Shapes, seams, bolts, light and dark stay. Nothing outside HULL changes. Always starts from the detailed picture.
  py pod_paint.py CA0002_T0 ...   -> trial/<KEY>_paint
"""
import sys, os, json, shutil
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter as gf, maximum_filter
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/'
def base(k): return G + {'CA0002_T0': 'trial/CA0002_T0_r_final', 'CA0010_T0': 'trial/CA0010_T0_mix'}.get(k, 'superseded/before_pod/%s' % k)
# CA0010: dome, box and barricades of the detailed picture; tunnel and mast of the pod redraw (straight hull, the sprite's white mast and crisp flakes)
MIX10 = [[(283,108),(300,86),(345,62),(462,122),(462,98),(484,98),(484,134),(535,160),(560,243),(436,243),(436,236),(400,230),(366,212),(337,212),(337,151)],
         [(298,15),(304,15),(304,160),(309,161),(310.5,163.5),(309,166),(305,167),(305,226),(313,230),(313,240),(289,240),(289,230),(297,226),(297,167),(293,166),(291.5,163.5),(293,161),(298,160)],
         [(291,170),(312,170),(312,201),(291,201)], [(396,250),(434,248),(437,237),(470,237),(470,290),(396,290)]]
def mix10():
    a, b = G+'trial/CA0010_T0_r_final/', G+'superseded/pod_redraw/CA0010_T0/'; o = G+'trial/CA0010_T0_mix/'; os.makedirs(o, exist_ok=True)
    A = np.asarray(Image.open(a+'master4x.png').convert('RGBA'), np.float32); m = poly(MIX10, A.shape[:2])[..., None]
    for f, md in (('master4x.png', 'RGBA'), ('accent4x.png', 'L')):
        x, y = [np.asarray(Image.open(d+f).convert(md), np.float32) for d in (a, b)]; n = m if x.ndim == 3 else m[..., 0]
        if md == 'RGBA':                                             # mix with alpha taken into account
            al = x[..., 3:]*(1-n)+y[..., 3:]*n; c = (x[..., :3]*x[..., 3:]*(1-n)+y[..., :3]*y[..., 3:]*n)/np.maximum(al, 1e-3); z = np.dstack([c, al])
        else: z = x*(1-n)+y*n
        Image.fromarray(z.clip(0, 255).round().astype(np.uint8)).save(o+f)
    shutil.copy(a+'fit.json', o)
# hull areas in master4x pixels; CUT = things inside that keep their own paint (tarpaulin, hoses, crates, sandbags, planks)
HULL = {
 'CA0001_T0': [[(160,160),(345,52),(440,104),(545,158),(545,180),(500,202),(440,205),(385,250),(310,250),(255,215),(225,205),(160,172)]],
 'CA0002_T0': [[(186,96),(240,58),(464,58),(481,100),(481,146),(470,155),(440,154),(422,183),(380,185),(380,210),(312,210),(312,184),(241,184),(239,166),(222,157),(204,160),(186,155)]],
 'CA0003_T0': [[(183,74),(240,40),(418,40),(474,74),(474,122),(430,146),(330,146),(312,160),(240,160),(206,140),(183,122)]],
 'CA0004_T0': [[(160,146),(180,103),(305,40),(350,44),(411,80),(495,160),(470,177),(370,135),(280,172),(258,195),(228,195),(196,172)]],
 'CA0005_T0': [[(155,126),(178,84),(305,22),(350,24),(411,60),(400,96),(330,130),(272,155),(250,178),(228,178),(200,156)]],
 'CA0006_T0': [[(160,148),(180,106),(265,50),(310,22),(415,74),(416,102),(395,122),(310,165),(262,200),(230,200),(208,176)]],
 'CA0010_T0': [[(142,148),(235,86),(290,100),(345,68),(530,165),(528,176),(495,200),(440,230),(432,205),(330,165),(330,205),(265,238),(212,232),(142,196)],
               [(279,238),(322,216),(362,238),(332,252),(332,282),(290,274),(279,274)]],
 'CA0015_T0': [[(148,86),(243,22),(340,86),(340,125),(276,150),(243,176),(212,176),(212,124),(152,90)]],
 'CA0016_T0': [[(148,98),(243,34),(340,98),(340,140),(333,205),(278,245),(268,284),(214,284),(212,236),(152,205),(148,140)]],
}
CUT = {
 'CA0002_T0': [[(311,129),(383,129),(383,212),(311,212)],[(250,150),(270,150),(312,200),(312,212),(250,190)],[(284,74),(314,74),(314,108),(284,108)]],
 'CA0005_T0': [[(228,152),(250,152),(250,180),(228,180)]],
 'CA0003_T0': [[(338,50),(354,50),(354,66),(338,66)],[(330,88),(372,88),(372,142),(330,142)]],
 'CA0004_T0': [[(270,126),(277,126),(277,167),(270,167)],[(300,113),(308,113),(308,151),(300,151)],[(330,99),(337,99),(337,130),(330,130)],
               [(300,96),(312,98),(345,135),(372,143),(405,141),(405,149),(360,149),(330,132),(305,108)],[(415,138),(422,138),(432,158),(450,160),(450,166),(428,164)]],
 'CA0006_T0': [[(366,82),(371,82),(371,116),(366,116)],[(350,55),(356,55),(356,86),(350,86)],[(336,108),(344,108),(352,98),(344,138),(336,138)],[(304,128),(311,128),(311,156),(304,156)],[(232,118),(330,66),(362,94),(262,148)],[(250,141),(306,153),(306,158),(250,146)],[(172,160),(228,185),(228,212),(180,190)]],
 'CA0010_T0': [[(168,158),(194,158),(194,214),(168,214)],[(217,180),(264,186),(264,217),(217,217)]],
 'CA0015_T0': [[(150,96),(180,104),(180,130),(150,124)],[(276,110),(303,110),(303,140),(276,140)],[(253,88),(290,70),(310,86),(310,94),(270,112)]],
 'CA0016_T0': [[(150,200),(178,210),(178,240),(150,232)],[(304,200),(334,198),(334,232),(304,238)]],
}
W = np.array([.30, .59, .11])
def poly(L, shape):
    i = Image.new('L', (shape[1]*4, shape[0]*4))
    for p in L: ImageDraw.Draw(i).polygon([(x*4, y*4) for x, y in p], fill=255)
    return np.asarray(i.resize((shape[1], shape[0]), Image.BOX), np.float32)/255
def ss(x, a, b): t = ((x-a)/(b-a)).clip(0, 1); return t*t*(3-2*t)
V = np.array([1., .12, -.95]); V = V-(V@W); V = V/np.linalg.norm(V)
def paint(k, keep=.25, satin=6.0):
    """keep = share of the soft stain that stays under the flakes"""
    d = base(k); im = np.asarray(Image.open(d+'/master4x.png').convert('RGBA'), np.float32); acc = np.asarray(Image.open(d+'/accent4x.png').convert('L'), np.float32)/255
    rgb, al = im[..., :3], im[..., 3]/255
    M = gf(poly(HULL[k], al.shape)*(1-poly(CUT.get(k, []), al.shape)), .6)*(gf(acc, .8) < .04)*(al > .9)
    Y = rgb@W; low = np.maximum(Y, 30); R = (rgb - Y[..., None])/low[..., None]
    on = M > .5; c = R@V; c = (c-np.median(c[on])).clip(0)
    wt = gf(on.astype(np.float32), 1.2)+1e-4; s = gf(c*on, 1.2)/wt; ref = max(np.percentile(s[on], 97), .12)
    edge = np.hypot(*np.gradient(gf(c, .6)))/ref                     # already crisp rust, rods and painted lines stay as drawn
    crisp = ss(gf(maximum_filter(edge, 3), 1.2), .24, .42); A = M*(1-crisp)
    r = np.random.default_rng(sum(map(ord, k))); n = 0
    for sg, w in ((3.2, .6), (1.6, 1.), (.85, .8)): x = gf(r.standard_normal(Y.shape), sg); n = n+w*x/x.std()
    n = n.ravel().argsort().argsort().reshape(Y.shape)/n.size
    m = ss(ss(s/ref, .12, .95)*1.15 - n, 0, .16)*ss(c/ref, .06, .25)
    tone = gf(r.standard_normal(Y.shape), 1.3); tone = tone/tone.std()
    tgt = np.maximum(c, ref*(1.05+.10*tone))*1.08
    nc = keep*c*(1-m) + m*tgt
    rim = gf(m, .5); lip = (rim-np.roll(np.roll(rim, 1, 0), 1, 1))
    lum = 1 + A*(-.10*m + .035*tone*m - .10*lip.clip(0))
    new = R + ((nc-c)*A)[..., None]*V
    print(k, 'rust', round(float((m*A)[on].mean()), 3), 'left alone', round(float(crisp[on].mean()), 3))
    # satin panels: grain and mottling of the metal go, every seam, bolt and edge stays (guided filter on the light)
    L = Y*lum; w = gf(M, 3)+1e-3; mu = gf(L*M, 3)/w; var = (gf(L*L*M, 3)/w - mu*mu).clip(0); a = var/(var+satin**2)
    wa = gf(a*M, 1.5)/(gf(M, 1.5)+1e-3); wb = gf((mu*(1-a))*M, 1.5)/(gf(M, 1.5)+1e-3)
    Y = L + (wa*L + wb - L)*M*.8; low = np.maximum(Y, 30); lum = np.ones_like(Y)
    out = (Y[..., None] + new*low[..., None])*lum[..., None]
    out = np.where(M[..., None] > 0, rgb*(1-M[..., None]) + out*M[..., None], rgb)
    o = G+'trial/%s_paint' % k; os.makedirs(o, exist_ok=True)
    Image.fromarray(np.dstack([out.clip(0, 255), im[..., 3]]).round().astype(np.uint8)).save(o+'/master4x.png'); shutil.copy(d+'/accent4x.png', o)
    f = json.load(open(d+'/fit.json')); f['touched'] = 'pod_paint.py'; json.dump(f, open(o+'/fit.json', 'w'))
if __name__ == '__main__':
    for k in sys.argv[1:] or HULL:
        if k == 'CA0010_T0': mix10()
        paint(k)
