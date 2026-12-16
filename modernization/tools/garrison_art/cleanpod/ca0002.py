"""Clean CA0002: lower corners of the hull, the bay behind the banner, the bay behind the plate, drum, dirt and bale."""
from cp_lib import *
RUST = (88, 60, 38)
DIM = scaled(STEEL, .5, (1, 1, .96))

def ca0002():
    a = Art('CA0002_T0', (170, 100, 500, 310), 3); F = a.full
    # lower left corner
    L = [(190, 150), (236, 152), (250, 184), (218, 172), (200, 163), (191.5, 156.5)]
    a.panel(L, (40, 35, 29), (27, 25, 23), (205, 155), (240, 175), 2)
    a.rust(L, 5, 1.15, RUST, 2, ((226, 173), 14), .8); a.rust(L, 6, 1.1, RUST, 1.7, ((206, 162), 6), .8)
    a.dark([(200, 157), (222, 168), (239, 175)], 1, .7)
    a.dark([(234, 154), (247, 183)], 6, .6); a.line([(234, 153), (247, 183)], 4.2, scaled(STEEL, .52, (1, 1, .96)))
    a.line([(191.5, 155.5), (200, 162), (218, 171), (247, 182.6)], 3, scaled(STEEL, .6, (1, 1, .96)))
    # lower right corner
    R = [(431, 152), (480, 148), (466, 159), (438, 174), (425, 183)]
    a.panel(R, (19, 18, 16), (13, 12, 12), (440, 155), (440, 172), 2)
    a.rust(R, 8, 1.0, (60, 42, 28), 2, ((446, 166), 12), .7)
    a.line([(477.5, 150.5), (466, 159), (437.5, 173.6), (425.5, 181.6)], 3, scaled(STEEL, .62, (1, 1, .96)))
    # bay behind the banner
    a.panel([(268, 112), (316, 112), (316, 150), (268, 150)], (46, 47, 42), (42, 42, 38), (268, 118), (300, 148), 2)
    a.dark([(268, 117), (316, 117)], 3, .5)
    a.panel([(268, 150), (316, 150), (316, 186), (268, 186)], (14, 14, 13), (19, 19, 18), (290, 160), (290, 172), 1.5)
    a.line([(282.3, 152), (285.2, 173)], 4, scaled(STEEL, .34, (1, 1, .96)))
    # bay behind the plate
    P = [(380, 150), (422, 150), (422, 183), (380, 183)]
    a.panel(P, (15, 15, 14), (27, 26, 25), (384, 168), (414, 160), 1.8)
    a.rust(P, 21, 1.0, (56, 40, 27), 2, ((400, 178), 9), .7)
    a.line([(380, 181.6), (424, 181.6)], 2.4, scaled(STEEL, .42, (1, 1, .96)))

    def also(p, al):
        al = al.copy(); p = p.copy(); H, W = al.shape
        fa = F[..., 3] / 255; fp = F[..., :3] * fa[..., None]
        def lay(c, dx, dy, k=1., tex=None):
            """copy the accepted picture from (x - dx, y - dy) through the cover c"""
            s = np.roll(fp if tex is None else tex, (dy, dx), (0, 1)) * k; sa = np.roll(fa, (dy, dx), (0, 1)) if tex is None else np.ones((H, W))
            t = c * sa; p[:] = p * (1 - t[..., None]) + s * c[..., None] if tex is None else p * (1 - c[..., None]) + s * c[..., None]
            al[:] = al * (1 - t) + t
        # post between the two bays (same as the one to its left), rail, yellow brace (same as the one to its left)
        lay(cover(W, H, [(279.3, 114), (285.6, 114), (285.6, 149), (279.3, 149)]), 39, 0)
        prof = fp[143:157, 264:269].mean(1); rng = np.random.default_rng(4)
        for x in range(266, 314): p[147:154, x] = prof[4:11] * (1 + .04 * rng.normal())
        lay(cover(W, H, [(263, 135.4), (270, 135.4), (281, 116), (271.5, 116)]), 9, -11)
        lay(cover(W, H, [(293, 149.6), (301.6, 149.6), (324, 116), (318, 116)]), 45, 0)
        return p, al
    out = a.finish([
        # left bags, ground and lower left corner
        [(100, 150), (186, 150), (190.5, 157.6), (196.5, 162.2), (204, 161), (210, 157), (222, 156), (232, 159.5), (237.5, 163.5), (242, 170.5), (246, 178), (247.6, 183), (249.4, 188), (249.4, 195.2), (237, 196.6), (231.2, 199.5), (231.2, 216),
         (212.5, 217), (212.5, 226), (221, 235), (225.8, 239), (226, 262), (230, 266.9), (238, 270), (244, 275), (284, 286), (250, 300), (250, 350), (100, 350)],
        [(270.6, 120.6), (272, 118.6), (312.6, 118.6), (312.6, 172), (270.6, 172)],
        [(386, 153.4), (417.4, 153.4), (417.4, 190), (386, 190)],
        # right bags, crate, wire posts
        [(480, 151.5), (467.3, 156.5), (456.5, 152.6), (447, 154.6), (439.5, 160), (434.5, 166), (432, 172), (430, 176), (424.5, 184), (425, 192), (446, 195), (446, 230), (437, 238), (435, 250), (434.6, 270), (640, 360), (640, 120), (500, 120)],
    ], also)
    ground(out, F)
    import repair_a; repair_a.ca0002(out, F)
    a.save(out)

def ground(out, F):
    """drum, dirt and bale: 1:1 copies of the parts beside them"""
    H, W = out.shape[:2]; o = out.astype(float)
    def blend(c, rgb, alpha=1.):
        A = o[..., 3] / 255; nA = A * (1 - c) + alpha * c
        o[..., :3] = np.where(c[..., None] > 0, (o[..., :3] * (A * (1 - c))[..., None] + rgb * (alpha * c)[..., None] if np.ndim(alpha) else o[..., :3] * (A * (1 - c))[..., None] + rgb * c[..., None]) / np.maximum(nA, 1e-6)[..., None], o[..., :3]); o[..., 3] = nA * 255
    # drum at the left = the drum in front of it, one place up
    c = cover(W, H, [(186, 225.5), (187.6, 223), (191, 221.4), (195, 220.9), (199, 221.4), (202.4, 223), (203.9, 225.5), (203.6, 246.5), (202, 249), (198.5, 250.8), (195, 251.3), (191, 250.8), (188, 249), (186.6, 246.5)])
    blend(c, np.roll(F[..., :3], (-16, -40), (0, 1)))
    # foot of the pile: everything of the front bags, the wire and its posts goes
    cut = cover(W, H, [(240, 284), (284, 286), (288, 293.4), (300, 296), (343, 294), (345, 289), (349, 288.5), (359, 289), (372, 290), (379.5, 281), (388, 283.5), (396, 280.5), (404, 277.5), (412, 273.5), (419, 270), (426, 266), (434, 262.5), (434.2, 250), (470, 250), (470, 360), (240, 360)])
    o[..., 3] *= 1 - cut
    # dirt
    d = cover(W, H, [(287.5, 292.5), (300, 293), (318, 292), (333, 288), (340, 286), (350, 290), (349, 298), (346.5, 303.6), (342.5, 305), (340.5, 309.6), (334, 311.5), (323, 311), (319, 308), (309, 307.4), (305, 304), (296, 303.4), (291.5, 300), (290.5, 296)])
    tex = np.roll(F[..., :3], (58, 12), (0, 1)) * np.array([.9, .9, .92]); blend(d * (cut > 0), tex)
    # bale: the front face runs on down; on the long side the wire is replaced by the face just above it, mirrored and pressed together
    front = cover(W, H, [(334.2, 270), (359, 280), (359, 298.6), (345, 290.5), (334.2, 283.4)])
    lx, ly = [359, 372, 379.5, 388, 396, 404, 412, 419, 426, 434], [289, 290, 281, 283.5, 280.5, 277.5, 273.5, 270, 266, 262.5]
    side = cover(W, H, [(x, y - 1) for x, y in zip(lx, ly)] + [(433.6, 270.8), (420, 277.4), (405, 283.6), (388, 289.6), (376, 293.6), (359, 298.8)])
    yy, xx = np.mgrid[0:H, 0:W].astype(float); c0 = np.interp(xx + .5, lx, ly)
    q = np.stack([ni.map_coordinates(F[..., i], [c0 - 1.2 - (yy + .5 - c0) * .42, xx], order=1) for i in range(3)], -1)
    blend(side, q * (1 - .018 * (yy + .5 - c0).clip(0, 12))[..., None])
    e0 = np.interp(xx, [334, 345, 359], [282, 288.4, 288.4]); q = np.stack([ni.map_coordinates(F[..., i], [e0 - .5 - (yy - e0) * .5, xx], order=1) for i in range(3)], -1); blend(front * (cut > 0), q)
    sh = cover(W, H, [(343, 289.4), (345, 288.6), (359.2, 297.2), (359.2, 299.4)]); blend(sh * .75, np.full((H, W, 3), (24, 18, 14.)))
    out[:] = o.round().clip(0, 255).astype('uint8'); out[out[..., 3] < 3] = 0

if __name__ == '__main__': ca0002()
