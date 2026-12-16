"""CA0015 clean: one module on the ground. Its own wall style (three framed bays left, two right), front panel of CA0016's module."""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from podlib import *
import ca0016 as M16
K = 'CA0015_T0'
def main():
    old, sp, f = load(K); o16, _, _ = load('CA0016_T0'); p = Pic(old); yy, xx = np.mgrid[0:p.h, 0:p.w].astype(np.float32)
    LE = lambda x, v: (x, 92+(x-157)*.5+v); wl = yy-(92+(xx-157)*.5)                       # left wall: v = 0 under the rim at x = 157, bottom edge at v = 32
    RE = lambda x, v: (x, 92+(331-x)*.5+v)
    # --- ground
    body = p.mask([(147, 0), (341, 0), (341, 144), (331.6, 144), (331.6, 127), (318.5, 138.3), (309, 143.6), (274.5, 160.4), (274.5, 176), (212.8, 176), (212.8, 161.2), (180, 144.6), (168, 137), (156.4, 127), (156.4, 144), (147, 144)]); p.clear(np.where(yy > 60, 1-body, 0)*(p.mask([(149, 60), (338, 60), (338, 100), (149, 100)]) < .5))
    p.clear(p.mask([(155, 132), (170, 136), (212.8, 157), (212.8, 180), (155, 180)])); p.clear(p.mask([(274.4, 154), (309, 137), (318.5, 134), (318.5, 180), (274.4, 180)]))
    for q in ([(144, 100), (148.4, 100), (148.4, 150), (144, 150)], [(339.2, 100), (344, 100), (344, 150), (339.2, 150)], [(154.8, 127.5), (158.5, 127.5), (158.5, 150), (154.8, 150)], [(329, 129), (332, 127), (332, 150), (329, 150)], [(209, 163), (212.9, 163), (212.9, 180), (209, 180)], [(262, 169), (266.9, 166), (266.9, 180), (262, 180)]): p.clear(p.mask(q))
    # --- undersides
    dark(p, [(156, 124), (213.5, 152.5), (213.5, 161.2), (180, 144.6), (168, 137), (156, 126.5)], (157, 124, .5), 41)
    uu = p.mask([(274, 150), (309, 133), (318.5, 130), (318.5, 138.3), (309, 143.6), (274, 160.4)]); v = 31-5*ss(yy-(150-(xx-276)*.5), 0, 10); v = v*(1+.03*noise(p.A.shape, 44, .7)); p.over(np.dstack([v, v, v]), uu)
    # --- left wall: metal of the panels, bays stay framed by the posts that are there
    wall = p.mask([(155.4, 92), (213, 121), (213, 152.6), (155.4, 124)]); metal = np.array([119, 119, 116.])*(1+.011*noise(p.A.shape, 50, .7)+.012*noise(p.A.shape, 51, 5))[..., None]*(1-.06*ss(wl, 12, 30))[..., None]
    GL = np.array([92, 93, 178.]); YE = np.array([196, 168, 40.]); bays = ((154.8, 177.7), (179.4, 194.4), (197., 212.8))
    def window(x0, x1, v0, h, posts, whole=True):
        if whole: p.over((44, 45, 48), p.mask([LE(x0, v0-1.6), LE(x1, v0-1.6), LE(x1, v0+h), LE(x0, v0+h)]))
        g = p.mask([LE(x0+1, v0), LE(x1, v0), LE(x1, v0+h), LE(x0+1, v0+h)]); t = ((wl-v0)/h).clip(0, 1)[..., None]; p.over(GL*(1.06-.16*t)*(1+.03*noise(p.A.shape, 60, 1.2))[..., None], g)
        for x in posts: p.over(YE, p.line([LE(x, v0), LE(x, v0+h)], 1.3)); p.over((70, 62, 30), p.line([LE(x+1., v0), LE(x+1., v0+h)], .6)*.7)
        p.over((196, 186, 168), p.line([LE(x0, v0+h+.7), LE(x1+.4, v0+h+.7)], 1.2)); p.over((62, 62, 62), p.line([LE(x0, v0+h+1.8), LE(x1+.4, v0+h+1.8)], .8)*.6)
    def tick(x, v): p.over(YE, p.line([LE(x-2.6, v), LE(x+2.6, v)], 1.9))
    a, b = bays[0]; m = p.mask([LE(a, 4.5), LE(b, 4.5), LE(b, 29.6), LE(a, 29.6)])*(wl > 4.2); hole = p.mask([(150, 94), (157, 97.5), (177.7, 108.5), (177.7, 130), (150, 119)]); p.over(metal, m*hole)
    for a, b in bays[1:]: p.over(metal, p.mask([LE(a, 14.6 if a < 190 else 14.8), LE(b, 14.6), LE(b, 29.6), LE(a, 29.6)]))
    # foot rail of the wall, as it is in the first bay
    for a, b in bays:
        for v0, v1, c in ((29.2, 30.1, 58), (30.1, 31.3, 112), (31.3, 32.3, 138)): p.over((c, c, c*.97), p.mask([LE(a-.2, v0), LE(b+.2, v0), LE(b+.2, v1), LE(a-.2, v1)]))
        for x in (a, b): p.over((66, 66, 64), p.line([LE(x, 15), LE(x, 29.2)], .9)*.7)
    MAIN(p, sp, old, o16, f, yy, xx, window, tick, RE)
def MAIN(p, sp, old, o16, f, yy, xx, window, tick, RE):
    LE = lambda x, v: (x, 92+(x-157)*.5+v)
    window(156.2, 176.6, 2.0, 8.6, (163.4, 170.6)); tick(167, 15)
    window(181.2, 194.2, 16.6, 7.4, (187.6,)); tick(187.6, 27.3)
    chips(p, sp, p.mask([LE(197.4, 15.5), LE(212.6, 15.5), LE(212.6, 29), LE(197.4, 29)]), seed=71, amt=1.0); chips(p, sp, p.mask([(176, 137), (213.4, 155), (213.4, 162), (176, 145)])*(p.A > .5), seed=75, tone=.62, st=.7)
    # --- right wall: plank cross and plate off
    m = np.array([74, 74, 72.])*(1+.013*noise(p.A.shape, 82, .7)+.014*noise(p.A.shape, 83, 5))[..., None]*(1-.07*ss(yy-(92+(331-xx)*.5), 12, 28))[..., None]
    for a, b, c in ((276.4, 300.6, 3.6), (305.4, 330.2, 2.2)):
        p.over(m, gf(p.mask([RE(a, c), RE(b, c), RE(b, 28.6), RE(a, 28.6)]), .4))
        for x in (a+2, b-2):
            for v in (7, 26): q = RE(x, v); p.over((40, 40, 40), p.line([(q[0]-.6, q[1]), (q[0]+.6, q[1])], 1.5)*.8); p.over((104, 104, 102), p.line([(q[0]-.5, q[1]-.7), (q[0]+.3, q[1]-.7)], .8)*.7)
    chips(p, sp, p.mask([RE(275.5, 3), RE(330.8, 3), RE(330.8, 28), RE(275.5, 28)]), seed=81, tone=.80, thr=(22, 50), amt=1.25)
    # --- front panel with the sprite's three windows
    reg = p.mask([(219.5, 226.5), (268.3, 226.5), (268.3, 261), (219.5, 261)]); r = 0
    d = derust(o16, p16(reg, o16), lo=13); d = fit(mv(d, 0, -105), p); d[..., :3] *= 1.09; p.replace(d, p.mask([(220.2, 121.2), (267.2, 121.2), (267.2, 154.6), (220.2, 154.6)])); tri = (np.array([72, 70, 67.])+(np.array([92, 88, 84.])-np.array([72, 70, 67.]))*ss(yy, 155, 161)[..., None])*(1+.03*noise(p.A.shape, 91, .7))[..., None]; p.over(tri, gf(p.mask([(221, 154.6), (266.6, 154.6), (261, 160), (226.5, 160)]), .3)); p.over((40, 40, 40), p.line([(220.4, 155.2), (267, 155.2)], 1.1)); chips(p, sp, p.mask([(224, 156), (264, 156), (261, 160), (227, 160)]), seed=92, tone=.9)
    p.over((70, 71, 72), p.line([(220.2, 121.6), (267.2, 121.6)], 1.2)*.8)
    GL = np.array([104, 112, 160.])
    for x0, y0, x1, y1 in ((228, 124.6, 243.6, 131.8), (251.6, 124.6, 265.6, 131.8), (243.6, 137, 265.6, 144.2)):
        q = lambda a, b, c, e: p.mask([(a, b), (c, b), (c, e), (a, e)]); p.over((168, 169, 167), q(x0-1.4, y0-1.2, x1+1.4, y1+1.5)); p.over((206, 206, 202), q(x0-1.4, y1+.7, x1+1.4, y1+1.5)); p.over((44, 46, 52), q(x0-.2, y0-.1, x1+.2, y1+.2)); t = ((yy-y0)/(y1-y0)).clip(0, 1)[..., None]; p.over(GL*(.86+.34*t), q(x0+.8, y0+1.3, x1, y1)); p.over((48, 62, 122), q(x1-3.6, y0+3.2, x1, y1))
    # --- legs to the ground, as in the sprite: sides 144, front 176
    for x0, x1, r0, r1, y0 in ((148, 156, 129, 133, 88), (332, 340, 128, 132, 90)):      # side legs: the leg's own cross-section, carried down
        c = old[r0:r1, x0:x1].mean(0); c = np.repeat(c[None], 144-y0, 0); c[..., :3] *= (1+.012*noise((144-y0, x1-x0), x0, 1.))[..., None]; c[-1, :, :3] *= .6; im = np.zeros_like(old); im[y0:144, x0:x1] = c
        m = np.zeros(p.A.shape, np.float32); m[y0:144, x0:x1] = 1; m *= ss(np.mgrid[0:p.h, 0:p.w][0], y0, y0+17)
        if x0 < 200: p.clear(p.mask([(x0-4, 104), (x0+1, 104), (x0+1, 150), (x0-4, 150)]))
        else: p.clear(p.mask([(x1-1, 104), (x1+4, 104), (x1+4, 150), (x1-1, 150)]))
        p.clear(m*(np.mgrid[0:p.h, 0:p.w][0] > 127)); p.over(im[..., :3], m*im[..., 3]/255)
    for x0, x1 in ((213, 220.4), (266.9, 274.4)):
        m = p.mask([(x0, 168), (x1, 168), (x1, 176), (x0, 176)]); d = mv(old, 0, 12); p.over(d[..., :3], m*d[..., 3]/255); p.mul(.6, p.mask([(x0, 174.9), (x1, 174.9), (x1, 176), (x0, 176)]))
    save(K, p, old, f, 'cleanpod/ca0015.py')
def p16(reg, o): r = np.zeros(o.shape[:2], np.float32); r[227:261, 220:268] = 1; return r
def fit(im, p): return im[:p.h, :p.w]
def dark(p, ps, top, seed):
    yy, xx = np.mgrid[0:p.h, 0:p.w]; d = yy-(top[1]+(xx-top[0])*top[2]); v = 48-10*ss(d, 0, 18); v = v*(1-.30*np.exp(-(d/1.6)**2))*(1+.02*noise(p.A.shape, seed, .7)); p.over(np.dstack([v, v, v*.98]), p.mask(ps))
if __name__ == '__main__': main()
