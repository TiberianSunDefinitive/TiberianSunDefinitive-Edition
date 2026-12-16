"""CA0010 clean: ca0010_build.py run once as it is (check) and once without props, with the clean CA0016 pod; then the machine block completed."""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from podlib import *
K = 'CA0010_T0'; SRC = open('F:/SUN-DEV/modernization/tools/garrison_art/ca0010_build.py', encoding='utf-8').read(); TMP = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ['TEMP'], 'ca0010_clean')
def build(out, subs):
    s = SRC
    for a, b in [("t = G+'trial/CA0010_T0_mod'", 't = %r' % out)]+subs: assert s.count(a) == 1, a; s = s.replace(a, b)
    os.makedirs(out, exist_ok=True); exec(compile(s, 'build', 'exec'), {'__name__': '__main__'}); return np.asarray(Image.open(out+'/master4x.png'), np.float32)
def main():
    old, sp, f = load(K); TT = TMP.replace('\\', '/')
    ref = build(TT+'/ref', []); print('builder against fitted, largest difference', np.abs(ref-old).max())
    n = build(TT+'/clean', [("rd('trial/CA0016_T0_paint')", "(rd('clean/CA0016_T0')[0] if 0 else (np.asarray(Image.open(G+'clean/CA0016_T0/master4x.png').convert('RGBA'), np.float32), np.zeros((380, 488), np.float32)))"),
        ("dn(F[4], .3+e)])*(A > .5)", "dn(F[4], .3+e)])*0"), ("keep(hose); keep(crates); keep(crate2); keep(box)", "keep(hose); keep(box)"), ("keep(bagsL); keep(bagsR); keep(bagsF)", "pass")])
    p = Pic(n)
    if os.environ.get('RAW') != '1': block(p, old, sp); recess(p)
    save(K, p, old, f, 'cleanpod/ca0010.py')
def block(p, old, sp):
    """the machine block without the crate and bags before it; hose and block alone on the ground"""
    yy, xx = np.mgrid[0:p.h, 0:p.w].astype(np.float32); p.clear(p.mask([(356.4, 199), (375, 199), (373.4, 211), (371, 216), (356.4, 216)]))
    g = (1+.022*noise(p.A.shape, 71, .7)+.02*noise(p.A.shape, 72, 4))[..., None]; med = lambda y0, y1, x0, x1: np.median(old[y0:y1, x0:x1, :3].reshape(-1, 3), 0)
    L, R = med(258, 268, 286, 296), med(262, 272, 327, 332); print('block left, right', L, R); lb = lambda x: 272+(x-280)*18/43; rb = lambda x: 290-(x-323)*20/38.5
    p.clear(p.mask([(270, 271.5), (280, 271.8), (323, 289.8), (361.5, 269.8), (361.5, 264), (364, 262), (372, 264), (372, 300), (270, 300)]))
    sh = lambda a: (1-.10*a)[..., None]
    # left face: lower part behind the bags; the front edge and the joint run on
    m = gf(p.mask([(270, 271-4), (296, 271), (308, 277), (321.4, 281), (321.4, 300), (270, 300)]), 1.)*p.mask([(280, 260), (321.4, 260), (321.4, lb(321.4)), (280, lb(280))]); p.over(L*g*sh(ss(yy-(255+(xx-280)*.42), 0, 26)), m)
    p.over(L*g*1.10, p.mask([(321.2, 274), (323.6, 274), (323.6, 290), (321.2, lb(321.2))]))
    # right face, whole, under its lit upper edge
    e = lambda x, v: (x, 256.6-(x-323.4)*19.2/38+v); r = p.mask([e(323.8, 3.2), e(361.4, 3.2), (361.4, rb(361.4)), (323.4, 290)]); p.over(np.maximum(R, 40)*g*(1.10-.22*ss(yy-(256-(xx-323)*.5), 4, 34))[..., None], r)
    chips(p, sp, p.mask([e(326, 4), e(360.5, 4), e(360.5, 26), e(326, 26)]), seed=73, tone=1.05, amt=1.0, thr=(14, 40)); p.over((24, 24, 25), p.line([e(342.6, 4), (342.6, rb(342.6)-.5)], .9)*.7); p.over((72, 72, 73), p.line([e(343.5, 4), (343.5, rb(343.5)-.5)], .6)*.5)
    def bolt(x, y, c): p.over((c*.45,)*3, p.line([(x-.7, y+.3), (x+.7, y+.3)], 1.9)*.9); p.over((c*1.5,)*3, p.line([(x-.6, y-.3), (x+.2, y-.3)], 1.)*.8)
    for x in (282.6, 318.4): bolt(x, lb(x)-4.5, L[0])
    for x in (326.8, 339.6, 346.6, 358.6): bolt(x, rb(x)-4.5, 52); bolt(x, e(x, 7)[1], 52)
    p.mul(.72, p.mask([(280, lb(280)-1.3), (323, 288.7), (361.4, rb(361.4)-1.3), (361.4, rb(361.4)), (323, 290), (280, lb(280))]))
def recess(p):
    """the boxy dark underside at the front end of the long module (sprite x 114-123, y 50-57): two recessed panels, a thin worn steel post between them"""
    top = lambda x: 210-(x-434)*2.8/50 if x < 484 else 207.2-(x-484)*23.2/41.6; bot = lambda x: 230.9-(x-461)*15.5/35             # lower edge of the wall; the sprite's outline
    g = (1+.03*noise(p.A.shape, 81, .7)+.02*noise(p.A.shape, 82, 4))[..., None]; leg = 1-p.line([(484, 180), (484, 217.4)], 4.4); col = lambda *c: np.array(c, np.float32)*g
    q = lambda a, b, u, d: [(a, top(a)+u)]+([(484, top(484)+u)] if a < 484 < b else [])+[(b, top(b)+u), (b, bot(b)-d)]+([(461, bot(461)-d)] if a < 461 < b else [])+[(a, (bot(a) if a >= 461 else 230.9-(461-a)*.567)-d)]
    p.over(col(41, 42, 43), p.mask(q(455.4, 496, .4, 0))*leg)                                                                       # frame of the box
    for a, b in ((456.6, 468.2), (472., 494.8)):
        m = p.mask(q(a, b, 1.2, 1.3))*leg; p.over(col(22, 22.5, 23), m); p.over((13, 13, 14), (m-off(m, 1.2, 1.4)).clip(0)*.8)         # shadow of wall and frame on the recess
    post = p.mask(q(468.4, 471.8, .4, 0))*leg; p.over(col(74, 74, 73), post); p.over((104, 104, 103), p.mask(q(468.6, 469.5, .6, .4))*.8); n = noise(p.A.shape, 83, .8)+noise(p.A.shape, 84, 2.2)
    yy = np.mgrid[0:p.h, 0:p.w][0]; p.over(col(112, 78, 38), post*ss(n+.9-(yy-208)/9., .0, .35)*.85); p.mul(.62, p.mask(q(468.4, 471.8, .4, 0))*ss(212.-yy, 0, 4))
if __name__ == '__main__': main()
