"""CA0010 from the modules it is made of (owner-10): the CA0015/16 pod as approved, and the same body lengthened (measured on the sprite), drawn here.
Sprite pixel (x, y) = master pixel (4x, 4y). Writes trial/CA0010_T0_mod."""
import sys, os, json, shutil
sys.path.insert(0, 'F:/SUN-DEV/modernization/tools/garrison_art')
import prep as P, numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter as gf, zoom, binary_closing, binary_opening, binary_fill_holes, shift as nshift
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/'; H, WD = 380, 672; S = 4
W = np.array([.30, .59, .11]); rng = np.random.default_rng(10)
def rd(d): return np.asarray(Image.open(G+d+'/master4x.png').convert('RGBA'), np.float32), np.asarray(Image.open(G+d+'/accent4x.png').convert('L'), np.float32)
def ss(x, a, b): t = ((x-a)/(b-a)).clip(0, 1); return t*t*(3-2*t)
def big(ps, k=1): return [(x*4*S, y*4*S) for x, y in ps]
def mask(ps):                                                                # polygon in sprite pixels, anti-aliased at master size
    i = Image.new('L', (WD*S, H*S)); ImageDraw.Draw(i).polygon(big(ps), fill=255); return np.asarray(i.resize((WD, H), Image.BOX), np.float32)/255
def line(ps, w):                                                              # w in master pixels
    i = Image.new('L', (WD*S, H*S)); d = ImageDraw.Draw(i); q = big(ps); d.line(q, fill=255, width=int(w*S), joint='curve')
    for x, y in q: r = w*S/2; d.ellipse((x-r, y-r, x+r, y+r), fill=255)
    return np.asarray(i.resize((WD, H), Image.BOX), np.float32)/255
def N(s): x = gf(rng.standard_normal((H, WD)), s); return x/x.std()
def over(C, A, col, m):                                                       # paint colour (array or tuple) with cover m
    col = np.asarray(col, np.float32); al = m[..., None]; C[:] = C*(1-al)+col*al; A[:] = A+(1-A)*m
def off(m, dx, dy): return nshift(m, (dy, dx), order=1)
def pt(a, b, t): return (a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t)

# ---- the long module, sprite coordinates; i counts ribs from the front end
D = (10., 5.); sh = lambda p, i: (p[0]-D[0]*i, p[1]-D[1]*i); dn = lambda p, h: (p[0], p[1]+h)
R0, K0, F0 = (126.5, 36.6), (115.2, 42.6), (108.5, 48.3)                      # far roof edge, knee, front eave
C0, B0 = (121., 47.6), (131.4, 42.4)                                         # corner, back eave of the end
TOP, WALL = 4, 4.2
def tunnel(sp):
    C = np.zeros((H, WD, 3), np.float32); A = np.zeros((H, WD), np.float32); acc = np.zeros((H, WD), np.float32)
    grain = 1+.020*N(.6)+.018*N(2)+.016*N(7)
    DARK = .92                                                                   # the sprite's long module is darker than its pod
    def face(ps, col, k=DARK): over(C, A, np.array(col, np.float32)*grain[..., None]*k, mask(ps))
    F, K, R = [[sh(p, i) for i in range(5)] for p in (F0, K0, R0)]
    # underside, dark and set back
    face([dn(F[4], WALL), dn(F0, WALL), (112.5, 55.6), (80.5, 39.6)], (34, 35, 36))
    face([dn(F0, WALL), dn(C0, WALL), (118.2, 55.6), (115.2, 57.6), (112.2, 55.9)], (44, 45, 46))
    face([dn(C0, WALL), dn(B0, WALL-.6), (127.5, 47.6), (118.2, 55.6)], (27, 28, 29))
    # upright walls
    face([F[4], F0, dn(F0, WALL), dn(F[4], WALL)], (78, 80, 83)); face([F0, C0, dn(C0, WALL), dn(F0, WALL)], (86, 87, 89)); face([C0, B0, dn(B0, WALL-.6), dn(C0, WALL)], (52, 53, 55))
    # shoulders, gable, end shoulder, flat roof
    face([F[4], F0, K0, K[4]], (101, 104, 107)); face([F0, C0, K0], (112, 114, 116)); face([C0, B0, R0, K0], (74, 76, 78)); face([K[4], K0, R0, R[4]], (90, 93, 96))
    lit = lambda ps, w, v, a=.8: over(C, A, (v,)*3, line(ps, w)*a*(A > .5))
    # panel joints: one along the middle of roof and shoulder in each bay, dark joint with a lit lower lip
    def joint(a, b):
        m = line([a, b], 1.1)*(A > .9); over(C, A, (34, 36, 38), m*.85); over(C, A, (140, 143, 146), off(m, .6, 1.3)*.28*(A > .9))
    for i in range(4):
        a, b = pt(K[i], K[i+1], .5), pt(R[i], R[i+1], .5); joint(pt(K[i], R[i], .52), pt(K[i+1], R[i+1], .52))
        m = pt(F[i], F[i+1], .5); joint(m, a)
        joint(dn(pt(F[i], F[i+1], .5), .3), dn(pt(F[i], F[i+1], .5), WALL-.2))
    joint(pt(C0, B0, .5), pt(K0, R0, .5)); joint(dn(pt(C0, B0, .5), .3), dn(pt(C0, B0, .5), WALL-.5))
    g = [pt(pt(F0, C0, .5), p, .66) for p in (F0, C0, K0)]; g = [(x, y-.5) for x, y in g]                   # the raised triangle of the approved pods
    joint(g[0], g[1]); joint(g[1], g[2]); joint(g[2], g[0])
    # worn paint where the sprite has it: rust, teal, blue, as crisp chips
    up = lambda v: zoom(gf(v, .35), 4, order=1)[:H, :WD]
    rgb, sa = sp[..., :3], (sp[..., 3] > 0).astype(np.float32); rb = rgb[..., 0]-rgb[..., 2]; body = mask([F[4], F0, C0, B0, R0, R[4]])
    n = N(.8)*.8+N(1.7)+N(3.6)*.7; n = n.ravel().argsort().argsort().reshape(n.shape)/n.size
    for amt, col, st in ((ss(rb, 10, 46)*sa, (133, 88, 50), .88), (ss(-rb, 8, 34)*ss(rgb[..., 1]-rgb[..., 0], 4, 22)*sa, (58, 90, 99), .62), (ss(-rb, 14, 50)*(1-ss(rgb[..., 1]-rgb[..., 0], 4, 22))*sa, (74, 87, 120), .60)):
        a = up(amt); m = ss(a*.80-n, -.02, .12)*body*(A > .9); t = (1+.10*N(1.1))[..., None]; Y = (C@W)[..., None]/96
        over(C, A, np.array(col)*t*(.45+.55*Y), m*st); lip = (m-off(m, 1, 1)).clip(0); C *= 1-.16*lip[..., None]; n = np.roll(n, 37, 1)
    # grid over the first bay, as on CA0001 and CA0005
    q = lambda u, v: pt(pt(K[0], K[1], u), pt(R[0], R[1], u), v)
    u0, u1, v0, v1 = .14, .80, .10, .46; over(C, A, (30, 31, 32), mask([q(u0, v0), q(u1, v0), q(u1, v1), q(u0, v1)]))
    for t in np.linspace(0, 1, 7): over(C, A, (150, 152, 154), line([q(u0+(u1-u0)*t, v0), q(u0+(u1-u0)*t, v1)], .95))
    for t in np.linspace(0, 1, 6): over(C, A, (150, 152, 154), line([q(u0, v0+(v1-v0)*t), q(u1, v0+(v1-v0)*t)], .95))
    # edges of the body
    lit([F[4], F0], 1.3, 150); lit([K[4], K0], 1.2, 142, .75); lit([R[4], R0], 1.6, 128); lit([R0, B0], 1.6, 118); lit([K0, C0], 1.5, 150); lit([K0, F0], 1.4, 160); lit([C0, B0], 1.3, 120); lit([F0, C0], 1.3, 158)
    # house colour: one unbroken line under the eaves, as on the approved pods
    e = 1.05; hc = mask([dn(F[4], .3), dn(F0, .3), dn(C0, .3), dn(B0, .3), dn(B0, .3+e), dn(C0, .3+e), dn(F0, .3+e), dn(F[4], .3+e)])*(A > .5)
    f = .86+.14*(np.arange(WD) < F0[0]*4); over(C, A, (np.array([200, 200, 200])*np.ones((H, WD, 1)))*f[None, :, None], hc); acc = np.maximum(acc, hc*255)
    over(C, A, (30, 31, 32), off(hc, 0, 3.4)*(hc < .2)*.5*(A > .9))
    # ribs with their legs: tube frame like on the pods
    def tube(ps, w, v, shade=True):
        if shade: C[:] = C*(1-.42*(gf(line(ps, w), 1.)*(A > .5))[..., None]) if False else C; sdw = off(gf(line(ps, w+1), .9), 2.2, 1.6)*(A > .9); C[:] = C*(1-.45*sdw[..., None])
        m = line(ps, w); over(C, A, (v*.46,)*3, m); over(C, A, (v*.86, v*.87, v*.89), off(line(ps, w*.62), -.5, -.3)); over(C, A, (v*1.18, v*1.19, v*1.21), off(line(ps, w*.24), -.9, -.5)*.9)
    legs = {0: 59.5, 1: 54.8, 2: 49.8, 3: 44.6}
    tube([dn(B0, 0), (131.4, 51.)], 3.4, 92); tube([C0, dn(C0, WALL+2.2)], 3.2, 112)
    for i in (4, 3, 2, 1, 0):
        tube([R[i], K[i], F[i]], 4.2, 112 if i else 124)
        if i in legs: tube([F[i], (F[i][0], legs[i])], 4.2, 138)
    tube([R0, B0], 3.2, 90)
    # rust along the ribs, as the sprite has it: worn steel edges, broken up, heaviest where the sprite is warm
    r2 = np.random.default_rng(21); M = lambda q: (lambda x: x/x.std())(gf(r2.standard_normal((H, WD)), q)); n2 = M(.7)*.6+M(1.6)+M(4.)*.9; n2 = n2.ravel().argsort().argsort().reshape(n2.shape)/n2.size
    heat = gf(up(ss(rb, 6, 34)*sa), 4)
    for i in range(5):
        path = [R[i], K[i], F[i]]+([(F[i][0], legs[i])] if i in legs else [])
        edge = off(line(path, 1.7), 1.1, .8)*line(path, 4.2); top = line(path, 3.4)
        a = edge*ss(.50+.75*heat-n2, -.04, .10)*.9+top*ss(.10+.62*heat-n2, -.04, .08)*.85; a = a.clip(0, .92)*(A > .9)
        t = (1+.10*M(1.1))[..., None]; Y = (C@W)[..., None]/110; over(C, A, np.array((146, 92, 48))*t*(.55+.45*Y).clip(0, 1.25), a)
    # bolts at the rib feet and knees, a few as on the approved pods
    for i in range(4):
        for p in (pt(K[i], R[i], .09), pt(K[i], R[i], .91), pt(K[i+1], R[i+1], .09), pt(K[i+1], R[i+1], .91)):
            s = -.9 if p[0] > pt(K[i], K[i+1], .5)[0]+(p[1] < K[i][1]-4)*0 else .9
        for base, s in ((i, -1.15), (i+1, 1.15)):
            for t in (.10, .90):
                p = pt(K[base], R[base], t); p = (p[0]+s, p[1]+s*.5); over(C, A, (44, 45, 46), line([dn(p, .1), dn(p, .1)], 1.8)*.7); over(C, A, (128, 130, 132), line([p, p], 1.0)*.9)
    return C, A, acc

def main():
    new, nacc = rd('trial/CA0010_T0_mix'); old, oacc = new.copy(), nacc.copy()
    f = json.load(open(G+'trial/CA0010_T0_mix/fit.json')); o, _ = P.body(f['name'], f['th'], 0); sp = P.crop(o, (o.shape[1]//2, o.shape[0]//2), f['box'], 0).astype(np.float32)
    # ---- props of the old picture that stand in front and stay
    rb = old[..., 0]-old[..., 2]; warm = (rb > 14) & (old[..., 3] > 120)
    def prop(ps, close=3): return gf((binary_fill_holes(binary_closing(warm & (mask(ps) > .5), iterations=close)) & (mask(ps) > .5)).astype(np.float32), .5)
    pm = lambda L: [(x/4, y/4) for x, y in L]
    bagsL = prop(pm([(100,170),(128,172),(147,183),(147,197),(215,229),(245,245),(245,275),(100,275)])); bagsR = prop(pm([(440,240),(448,228),(505,200),(512,186),(530,172),(565,180),(565,265),(440,265)]))
    crates = prop(pm([(334,189),(375,187),(375,222),(334,222)])); crate2 = prop(pm([(405,230.5),(421,219.5),(437,227),(437,252),(405,252)])); hose = prop(pm([(357,206),(372,202),(384,202),(394,203),(393,236),(372,270),(357,270)]))
    box = np.maximum(mask(pm([(279.5,237),(300,226),(322,216.5),(362,237),(362,290),(279.5,290)])), 0)*(old[..., 3] > 90); bagsF = (mask(pm([(250,268),(400,268),(400,325),(250,325)])) > .5)*(old[..., 3] > 60)
    mast = mask(pm([(298,15),(304.5,15),(304.5,160),(309,161),(310.5,163.5),(309,166),(305,167),(305,174.5),(309,175.5),(310.5,177.7),(309,180),(305,181),(305,189),(309,190),(310.5,192.3),(309,195),(305,196),(305,228),(312,231),(312,238),(290,238),(290,231),(297,228),(297,196),(293,195),(291.5,192.3),(293,190),(297,189),(297,181),(293,180),(291.5,177.7),(293,175.5),(297,174.5),(297,167),(293,166),(291.5,163.5),(293,161),(298,160)]))*(old[..., 3] > 60)
    ant = mask(pm([(471.5,98),(475.5,98),(475.5,131),(479,133),(479,138),(468,138),(468,133),(471.5,131)]))*(old[..., 3] > 60)
    # ---- build from the back: long module, pod, then everything in front
    C, A, ac = tunnel(sp)
    pod, pacc = rd('trial/CA0016_T0_paint'); pod = np.roll(pod, (52, -4), (0, 1)) if False else pod
    def place(a, dx, dy):
        r = np.zeros((H, WD)+a.shape[2:], np.float32); h, w = a.shape[:2]; y0, x0 = max(dy, 0), max(dx, 0); y1, x1 = min(dy+h, H), min(dx+w, WD); r[y0:y1, x0:x1] = a[y0-dy:y1-dy, x0-dx:x1-dx]; return r
    q = place(pod, -4, 52); qa = place(pacc, -4, 52); m4 = lambda L: mask(pm(L)); yy, xx = np.mgrid[0:H, 0:WD]
    # the pod: what CA0010 does not have goes (antenna, green roof windows), its blue skylight and hatch come
    mir = q[:, ::-1]; mir = place(mir, 480-WD+1, 0) if 480-WD+1 < 0 else mir                                     # mirrored about x = 240
    m = m4([(203,86),(232,86),(232,104),(230,121),(206,121),(203,112)])[..., None]; q = q*(1-m)+mir*m
    g = gf(np.random.default_rng(3).standard_normal((H, WD)), .6); g = g/g.std()
    for L in ([(251,165),(262,160),(281,146),(277,139),(305.5,124.5),(327,143.5),(271,173)],):
        w = (m4(L) > .02).astype(np.float32); keep = (1-w)*(q[..., 3] > 250)*((q[..., :3]@W) > 128)*((q[..., :3]@W) < 190)*m4([(240,118),(300,112),(330,146),(270,178),(246,150)]); k = gf(keep, 8)+1e-4
        fill = np.dstack([gf(q[..., c]*keep, 8)/k for c in range(3)]); fill = fill*.35+np.array([150, 151, 150])*.65; w = gf(w, .6)[..., None]; q[..., :3] = q[..., :3]*(1-w)+(fill*(1+.022*g[..., None]))*w
    for L in ([(273,143),(297,168-8)],):
        j = line(pm([(271.5,133),(298,158.5)]), 1.1); q[..., :3] = q[..., :3]*(1-.7*j[..., None])+45*.7*j[..., None]; j = off(j, 1., .9)*.35; q[..., :3] = q[..., :3]*(1-j[..., None])+205*j[..., None]
        for x, y in ((276,139.5),(294.5,157.5)): dd = line(pm([(x+3, y), (x+3, y)]), 2.0)*.8; q[..., :3] = q[..., :3]*(1-dd[..., None])+62*dd[..., None]
    Cq, Aq = q[..., :3], q[..., 3]/255
    def quad(L, col, frame=True):
        if frame: over(Cq, Aq, (88, 90, 92), line(pm(L+L[:1]), 2.6)); over(Cq, Aq, (206, 207, 208), line(pm([L[0], L[1], L[2]]), 1.)*.8)
        w = m4(L); t = 1+.12*((yy-L[1][1])/30.)-.16*ss(np.abs((xx-L[0][0])-(yy-L[0][1])*.2-14), 0, 5)*0; over(Cq, Aq, np.array(col)*t[..., None], w)
    sk = [(178,152.5),(194,133),(212,142),(196.5,162)]; quad(sk, (150, 164, 198)); over(Cq, Aq, (196, 206, 228), m4([(183,151),(194.5,136.5),(199,138.7),(187.5,153.3)])*.75)
    quad([(246,113),(257,107.5),(266,112),(255,117.5)], (158, 170, 200))
    clip = m4([(144.5,148),(146,143),(175,117),(237,85.5),(244,85.5),(305,117),(334,144),(335.5,150),(335.5,206),(329.5,206),(329.5,187),(270,226),(270,240),(263.5,240),(263.5,220),(240.5,240.5),(216,220),(216,240),(209.5,240),(209.5,225),(150.5,187),(150.5,206),(144.5,206)])
    Aq = Aq*clip; qa = qa*clip
    # ---- assemble
    sdw = gf(np.roll(np.roll((Aq > .5).astype(np.float32), 3, 1), 3, 0), 2.5); C *= (1-.35*sdw*(A > .5))[..., None]   # the pod stands before the long module
    over(C, A, Cq, Aq); ac = ac*(1-Aq)+qa*(Aq > 0)
    def keep(mk):
        mk = mk.astype(np.float32); over(C, A, old[..., :3], mk*old[..., 3]/255); ac[:] = ac*(1-mk)+oacc*mk
    keep(hose); keep(crates); keep(crate2); keep(box)
    def rod(x, y0, y1, w, v=178):                                                # mast and antenna, drawn: round, white-blue, lit from the left
        for dx, ww, c in ((0, w, (v*.50, v*.52, v*.58)), (-.35, w*.66, (v*.95, v*.98, v*1.06)), (-.6, w*.26, (v*1.28, v*1.30, v*1.34))): over(C, A, tuple(min(z, 244) for z in c), line(pm([(x+dx, y0), (x+dx, y1)]), ww))
        ac[:] = ac*(1-line(pm([(x, y0), (x, y1)]), w+.6))                         # no house colour on the metal
    def disc(x, y, rx, ry, v=190):
        e = lambda X, Y, a, b: mask(pm([(X+a*np.cos(t), Y+b*np.sin(t)) for t in np.linspace(0, 6.283, 40)]))
        over(C, A, (v*.42, v*.43, v*.47), e(x, y+1.1, rx, ry)); over(C, A, (v, v*1.01, v*1.06), e(x, y, rx, ry)); over(C, A, (236, 238, 242), e(x-rx*.25, y-ry*.2, rx*.5, ry*.42)*.8); ac[:] = ac*(1-np.maximum(e(x, y, rx+.4, ry+.4), e(x, y+1.1, rx+.4, ry+.4)))
    over(C, A, (20, 21, 23), off(gf(line(pm([(301, 120), (301, 205)]), 4), 1.2), 4, 2)*.35*(A > .95))
    disc(301, 235, 7, 3.2); rod(301, 18, 100, 2.6); rod(301, 98, 168, 3.6); rod(301, 166, 234, 5.2)
    for y in (163.5, 178, 192.5): disc(301, y, 9.6, 3.1); rod(301, y-5, y-1.2, 3.8 if y < 170 else 5.2)
    disc(473, 137, 4.2, 2.); rod(473, 101, 136, 2.0)
    for i in (1,): pass
    keep(bagsL); keep(bagsR); keep(bagsF)
    lg = line([(98.5, 46.5), (98.5, 54.8)], 4.2); over(C, A, (69,)*3, lg); over(C, A, (129, 130, 133), off(line([(98.5, 46.5), (98.5, 54.8)], 2.6), -.5, 0)); over(C, A, (177, 178, 181), off(line([(98.5, 46.5), (98.5, 54.8)], 1.), -.9, 0)*.9)
    t = G+'trial/CA0010_T0_mod'; os.makedirs(t, exist_ok=True)
    Image.fromarray(np.dstack([C, A*255]).clip(0, 255).round().astype(np.uint8)).save(t+'/master4x.png'); Image.fromarray(ac.clip(0, 255).round().astype(np.uint8)).save(t+'/accent4x.png')
    f['touched'] = 'ca0010_build.py: CA0016 pod + long module'; json.dump(f, open(t+'/fit.json', 'w'))
if __name__ == '__main__': main()
