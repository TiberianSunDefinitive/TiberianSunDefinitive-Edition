"""CA0016 clean: upper and lower module are the same module 94 px apart, so each completes the other."""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from podlib import *
K = 'CA0016_T0'; DY = 94
WL = [(154.5, 99), (214.5, 129), (214.5, 170), (154.5, 136)]; WR = [(333, 99), (273.5, 129), (273.5, 170), (333, 136)]     # upper wall areas, generous
def dark(p, ps, top, seed=8, v0=66, v1=50, reach=34):
    """underside in shadow: lit a little under the wall, darker to the ground; top = (x0, y0, slope) of the wall's lower edge"""
    yy, xx = np.mgrid[0:p.h, 0:p.w]; d = yy-(top[1]+(xx-top[0])*top[2]); v = v0+(v1-v0)*ss(d, 0, reach); v = v*(1-.30*np.exp(-(d/1.6)**2)); v = v*(1+.018*noise(p.A.shape, seed, .7)+.02*noise(p.A.shape, seed+1, 5)); p.over(np.dstack([v, v, v*.98]), p.mask(ps))
def leftwall(old):
    """upper left wall without its wear; the joint at x = 198 runs on through the place of the wear"""
    z = Pic(old); q = derust(old, z.mask([(180, 119), (195, 119), (195, 137), (180, 137)]), lo=8); j = mv(old, 0, 10); z = Pic(q); z.replace(j, gf(z.mask([(196, 133.5), (200, 133.5), (200, 140), (196, 140)]), .5)); return z.im()
def rightwall(old):
    """the same wall mirrored, in the tone of the right side"""
    m = mv(leftwall(old)[:, ::-1], 2*244-old.shape[1], 0); m[..., :3] *= np.array([.645, .645, .650]); return m
def facet(p, old, sp):
    """front wall of the upper module without banner: the lower module's front panel, with the wear the sprite has up here"""
    reg = p.mask([(219.5, 226.5), (268.3, 226.5), (268.3, 261), (219.5, 261)]); d = mv(derust(old, reg, lo=13), 0, -DY); t = p.mask([(219.6, 132.4), (268.2, 132.4), (268.2, 166.4), (219.6, 166.4)]); p.replace(d, t)
    u = p.mask([(221, 166.4), (266.6, 166.4), (262, 171), (226, 171)]); q = mv(old, 0, -DY).copy(); q[:, 244:] = q[:, ::-1][:, 244:]; q[..., :3] *= .80; p.replace(q, u)
    chips(p, sp, p.mask([(246, 133.5), (267, 133.5), (267, 164), (246, 164)]), seed=11, amt=.95)
def leg(p, old, x0, x1, y0, y1, foot):
    """leg completed down to the ground: straight piece of the same leg, foot of a front leg"""
    d = mv(old, 0, 70).copy(); yy = np.mgrid[0:p.h, 0:p.w][0]; d[..., :3] *= (1-.10*ss(yy, y0, y1))[..., None]; box = lambda a, b: p.mask([(x0, a), (x1, a), (x1, b), (x0, b)]); p.clear(p.mask([(x0, y0), (x1, y0), (x1, y1+9), (x0, y1+9)])*0); im = d; m = box(y0, y1)*im[..., 3]/255; p.over(im[..., :3], m)
def main():
    old, sp, f = load(K); p = Pic(old); yy, xx = np.mgrid[0:p.h, 0:p.w]
    facet(p, old, sp)
    # --- ground: everything outside the building goes
    body = p.mask([(148, 0), (340, 0), (340, 252), (332, 252), (332, 234), (325, 238), (304, 254), (275, 267.5), (275, 290), (212, 290), (212, 267), (183, 254), (163, 238), (156, 233), (156, 252), (148, 252)]); low = (yy > 190)
    p.clear(np.where(low, 1-body, 0)); p.clear((yy >= 284).astype(np.float32)); p.clear(p.mask([(0, 190), (147.6, 190), (147.6, 380), (0, 380)]))
    # --- lower module, left underside, then both walls
    p.clear(p.mask([(148, 200), (154.6, 200), (214, 229.6), (214, 290), (148, 290)])); p.clear(p.mask([(333.4, 205), (345, 205), (345, 290), (333.4, 290)]))
    dark(p, [(154.6, 226), (214.5, 256), (214.5, 268.2), (184, 253.5), (170, 244.5), (154.6, 231.5)], (154.6, 228, .5)); p.over((34, 34, 34), p.line([(199, 251), (204, 262)], 1.)*.6)
    p.clear(p.mask([(274, 267.2), (290, 259.8), (306, 252.6), (306, 290), (274, 290)])); p.clear(p.mask([(273.9, 275), (280, 275), (280, 290), (273.9, 290)]))
    e = [(274, 258), (290, 251), (304.5, 247), (308.5, 246), (308.5, 250.9), (304.5, 253.1), (290, 260.2), (274, 267.6)]; em = gf(p.mask(e), .5)*(p.mask([(274, 240), (308.5, 240), (308.5, 250.9), (304.5, 253.1), (290, 260.2), (274, 267.6)])); p.over(np.array([42, 42, 41.])*(1+.03*noise(p.A.shape, 9, .7))[..., None], em)
    for s, sd in ((1, 21), (-1, 31)):
        d = mv(leftwall(old) if s > 0 else rightwall(old), 0, DY); fx = (lambda x: x) if s > 0 else (lambda x: 488-x)
        t = p.mask([(fx(154.6), 197.4), (fx(214.4), 226.8), (fx(214.4), 258.6), (fx(154.6), 228.6)]); p.replace(d, t)
        chips(p, sp, t if s > 0 else p.mask([(333, 197.4), (274, 226.8), (274, 253), (333, 224)]), seed=sd)
    # --- the two flush windows of the sprite in the left wall
    for x0, x1 in ((158.5, 166.5), (176.5, 193.5)):
        e = lambda x, v: (x, 204+(x-158.5)*.5+v); h = 8.2
        p.over((150, 150, 147), p.mask([e(x0-1.6, -1.6), e(x1+1.6, -1.6), e(x1+1.6, h+1.7), e(x0-1.6, h+1.7)])); p.over((188, 188, 184), p.line([e(x0-1.6, h+1.2), e(x1+1.6, h+1.2)], 1.)*.8)
        p.over((46, 47, 50), p.mask([e(x0-.3, -.5), e(x1+.3, -.5), e(x1+.3, h+.2), e(x0-.3, h+.2)])); g = p.mask([e(x0+.8, 1.6), e(x1, 1.6), e(x1, h), e(x0+.8, h)]); v = ((yy-(204+(xx-158.5)*.5))/h).clip(0, 1)[..., None]
        p.over(np.array([98, 104, 124])*(1-v)+np.array([140, 146, 170])*v, g)
    # --- legs at the corners
    leg(p, old, 148, 156, 196, 252, None); leg(p, old, 332, 340, 204, 252, None)
    for x0, x1 in ((148, 156), (332, 340)): p.mul(.55, p.mask([(x0, 250.8), (x1, 250.8), (x1, 252), (x0, 252)]))
    save(K, p, old, f, 'cleanpod/ca0016.py')
if __name__ == '__main__': main()
