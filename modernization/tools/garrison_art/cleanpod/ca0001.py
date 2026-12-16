"""CA0001 clean: four octagonal pods on a dark base. The pods are one module: the front pod's right side (behind the
barricade plate) is the right pod's, moved by (-95, 48); the same offset holds in the sprite."""
from kit135 import *
K = 'CA0001_T0'; old = load(K); s = pre(old); H, W = s.shape[:2]; sh = (H, W)
rect = lambda x0, y0, x1, y1: poly(sh, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)])
P = lambda *a: poly(sh, list(a))
yy, xx = np.mgrid[:H, :W].astype(np.float32) + .5
def under(n, lay, m): return lay * m[..., None] + n * (1 - m[..., None])
def put2(n, lay, m): return put(n, lay, m)
n = s.copy()
# --- what goes away
gL = P((148, 197), (166, 190), (177, 193), (187, 203), (196, 201), (206, 208), (218, 216), (232, 224), (243, 233), (257, 241), (270, 250), (271, 276), (262, 282), (238, 268), (215, 256), (150, 232))
gF = P((303, 285), (312, 279), (330, 275), (344, 284.6), (363, 284.6), (385, 276), (400, 284), (405, 300), (390, 309), (371, 318), (359.5, 309), (359.5, 307), (303, 307))
plank = P((300, 296.6), (325.8, 294.2), (327, 304), (300, 306)); gF = gF * (1 - plank)
column = P((296, 230), (305, 230), (305, 296), (296, 296)); gF = gF * (1 - column * 0)
gR = P((419, 268), (422, 258), (440, 246), (470, 232), (512, 208), (516, 202), (528, 193), (533, 192), (545, 199), (556, 212), (552, 224), (500, 252), (463, 270), (436, 283), (418, 273))
block = P((200, 270), (223.2, 255.6), (244.9, 266.6), (245.4, 268), (245.4, 282), (224, 293), (200, 282))
gL = gL * (1 - block)
gL = np.maximum(gL, P((178, 238), (200, 246), (220, 256), (222, 258), (206, 267), (196, 262), (180, 252)) * (1 - block))
gone = np.maximum(np.maximum(gL, gF), gR); n = n * (1 - gone[..., None])
gL, gF, gR = [(g > 0).astype(np.float32) for g in (gL, gF, gR)]
# --- dirt: the piles run on under the bags, darker and redder at the foot of the base
def soil(shifts, box, seed):
    d = tile(s, box, sh, seed)
    for dx, dy in shifts:
        l = shift(s, dx, dy); k = cv2.GaussianBlur((cv2.erode((l[..., 3] > .99).astype(np.float32), np.ones((5, 5)))), (0, 0), 1.5)
        l[..., 3] = np.maximum(l[..., 3], 1e-4); d = d * (1 - k[..., None]) + l * k[..., None]
    d[..., 3] = 1; return d
def rough(m, a=1.0, seed=3):
    "outline of loose earth"
    b = cv2.GaussianBlur(m, (0, 0), 1.6); return np.clip((b + (noise(sh, 3.3, seed) - .5) * .35 * a + (noise(sh, 1.5, seed + 1) - .5) * .25 * a - .5) * 3.2 + .5, 0, 1) * (b > .06)
sl = soil([(14, -26)], (165, 252, 195, 272), 0); sr = soil([(-34, -8)], (405, 290, 435, 310), 0); sr2 = soil([(30, -28)], (405, 290, 435, 310), 0)
box = (405, 290, 435, 310); up1 = soil([(-20, -33)], box, 0); up2 = soil([(0, -33)], box, 0)
w = lambda v, c: np.clip((v - c) / 5 + .5, 0, 1)[..., None]
up = up1 * (1 - w(xx, 408)) + up2 * w(xx, 408); up = up * (1 - w(xx, 440)) + sr2 * w(xx, 440)
t_ = np.maximum(w(yy, 287), 0) * (1 - w(xx, 425)); sr = up * (1 - t_) + sr * t_; sr2 = sr
DL = rough(P((150, 256), (158, 243), (168, 234), (179, 226), (192, 219), (206, 226), (213, 235), (216, 246), (217, 262), (200, 275), (160, 275)), .8)
def foot(lay, dist, span=12):
    "darker, redder earth right at the foot of the base"
    w = np.clip(1 - dist / span, 0, 1)[..., None]; o = lay.copy(); o[..., :3] *= 1 - w * np.array([.28, .34, .38], np.float32); return o
d = foot(sl, yy - (221 + (xx - 192) * .5)); n = under(n, d, DL * gL)
DR = rough(P((364, 294), (436, 255), (441, 262), (452, 266), (462, 267.5), (466, 271), (465, 290), (430, 330), (382, 318), (372, 311), (375, 301)), .8)
d = foot(sr, yy - (254 + (436 - xx) * .54)); n = under(n, d, DR * np.maximum(gF, gR))
fr = rough(P((430, 257), (512, 221), (513, 226.5), (500, 231.5), (487, 237), (470, 245), (452, 254), (440, 262), (430, 264)), 1.5, 21)
fl = rough(P((224, 238), (238, 244), (262, 255), (272, 259), (275, 267), (262, 267), (254, 259), (236, 249), (226, 243)), 1.5, 23)
ff = rough(P((322, 286), (340, 294), (352, 299), (372, 290), (374, 297), (356, 303), (343, 302), (326, 296)), 1.4, 25)
dk = gain(tile(s, (405, 290, 435, 310), sh, 4), (.62, .55, .50))
for f, g in ((fr, gR), (fl, gL), (ff, gF)): n = under(n, dk, f * g)
# --- base under the pods
grain = (1 + (noise(sh, 6, 4) - .5) * .25 + (noise(sh, 1.1, 8) - .5) * .16)[..., None]
def plate(rgb, g=None):
    p = solid(sh, rgb); p[..., :3] *= grain
    if g is not None: p[..., :3] *= g[..., None]
    return np.clip(p, 0, 1)
baseL = P((191, 206), (247, 234), (272, 246), (272, 262.5), (221, 237.5), (191, 222.5))
dark = plate((31, 31, 30)); n = under(n, dark, baseL * gL)
baseR = P((350, 284), (363, 284), (519, 205), (512, 209), (512, 222.5), (436, 255), (352, 299.5)); black = plate((15, 15, 15))
n = under(n, black, baseR * np.maximum(gR, gF))
baseF = P((316, 266), (340, 279), (345, 283), (364, 281), (352, 290), (352, 299.8), (345, 299.5), (319, 287.5)); n = under(n, plate((32, 32, 31)), baseF * gF)
face = P((301.5, 262), (316, 270), (322, 277), (322, 285.6), (304, 295), (301.5, 295)); n = under(n, plate((46, 46, 44), 1.05 - .2 * np.clip((yy - 270) / 22, 0, 1)), face * gF)
# tips of the undersides behind the bags
und = plate((33, 33, 32), 1.1 - .25 * np.clip((yy - 190) / 25, 0, 1)); n = under(n, und, P((166, 186), (183, 206), (246, 237), (238, 228), (222, 214), (205, 205), (185, 196)) * gL)
tipR = P((541, 181.5), (519, 206), (505, 213), (500, 205), (530, 186)); n = under(n, plate((34, 34, 33), 1.08 - .3 * np.clip((yy - 190) / 18, 0, 1)), tipR * gR)
# faint plate edges of the base
for a, b in (((192, 221.2), (272, 261.2)), ((319.5, 286.6), (346, 298.6))): n = line(n, a, b, 1.2, (62, 62, 64), .8)
n = line(n, (305, 293.4), (321.6, 285), 1.5, (104, 104, 106)); n = line(n, (322, 277), (322, 285), .9, (24, 24, 25), .8)
for a, b in (((353, 298.2), (436, 254)), ((436, 254), (511.5, 221.3))): n = line(n, a, b, 1.1, (44, 43, 43), .8)
for x in (207, 238, 254): n = line(n, (x, 214 + (x - 192) * .5 + 1), (x, 221 + (x - 192) * .5 - 1), .8, (18, 18, 20), .7)
for x in (399, 452, 474, 494): y = 254 - (x - 436) * (.43 if x > 436 else .54); n = line(n, (x, y - 12), (x, y - 1), .8, (36, 36, 38), .8)
# --- front pod, right side: the right pod's
side = P((380, 247.6), (446.2, 213.5), (446.2, 229.5), (424, 254), (363.4, 284.6), (380.5, 262))
mod = shift(n, -95, 48)
hid = P((362, 284), (381, 262), (381, 249), (396, 240), (448, 213), (450, 260), (418, 278), (396, 290), (372, 292))
slot = P((362, 284.6), (381, 262), (381, 246), (425, 230), (437, 243), (437, 254), (430, 284), (404, 287), (394, 290), (372, 291))
line_ = 254 + (436 - xx) * .54
bk = solid(sh, (0, 0, 0)); bk = np.where((yy < line_)[..., None], black, foot(np.where((xx < 412)[..., None], sr, sr2), yy - line_))
sm = cv2.GaussianBlur(slot, (0, 0), .7) * (xx > 363); keep = ((yy > line_ + 13) & (xx < 404))
n = np.where(keep[..., None], n, put(n, bk.astype(np.float32), sm)); n = line(n, (362, 293.4), (436, 254), 1.1, (44, 43, 43), .8)
n = put(n, mod, side)
# --- legs: plain square steel
def leg(n, x, y0, y1, hw, g):
    n = over(n, gain(strip(s, (274.4, 230), (274.4, 264), (x, y0), (x, y1), 2.6, hw, True), g)); return line(n, (x - hw, y1), (x + hw, y1), .9, (30, 28, 26), .7)
for a in ((222, 219.5, 237.5, 2.0, .68), (258.2, 243, 257.5, 1.8, .62), (385.8, 266, 292, 2.0, .58), (393.8, 262, 288, 2.0, .58), (420, 231, 276, 2.5, .62), (433.6, 243, 258, 1.7, .5)): n = leg(n, *a)
# --- door behind the banner: shear frame u, v with x = 275 + u, y = 227 + u / 2 + v
D = lambda u, v: (275.2 + u, 227.2 + u * .5 + v)
Q = lambda u0, v0, u1, v1: P(D(u0, v0), D(u1, v0), D(u1, v1), D(u0, v1))
banner = Q(-1.3, -2.2, 23.4, 42.5)
st = gain(tile(s, (336, 228, 362, 243), sh, 2), .92); st[..., :3] *= (1.06 - .16 * np.clip((yy - 230) / 45, 0, 1))[..., None]
dn = under(n, solid(sh, (30, 31, 33)), banner); dn = under(dn, st, Q(.6, .6, 21.6, 41.2))
def edge(n, a, b, c, w=.8, al=.9): return line(n, D(*a), D(*b), w, c, al)
for u0, v0, u1, v1 in ((2.8, 3.2, 19.4, 24.5), (2.8, 27.5, 19.4, 38.8)):
    dn = edge(dn, (u0, v0), (u1, v0), (48, 49, 50)); dn = edge(dn, (u0, v0), (u0, v1), (48, 49, 50))
    dn = edge(dn, (u0, v1), (u1, v1), (150, 151, 150), .7, .8); dn = edge(dn, (u1, v0), (u1, v1), (140, 141, 140), .7, .8)
dn = edge(dn, (.9, 1), (21.2, 1), (150, 151, 150), .7, .7); dn = edge(dn, (.9, 1), (.9, 41), (140, 141, 141), .7, .6)
dn = under(dn, solid(sh, (28, 29, 33)), Q(6, 8, 16.4, 17.6)); dn = under(dn, solid(sh, (66, 84, 138)), Q(7, 9, 15.4, 16.6)); dn = under(dn, solid(sh, (104, 124, 178)), P(D(8, 9), D(11, 9), D(8, 13.5), D(7, 13.5), D(7, 10)))
dn = under(dn, solid(sh, (34, 34, 36)), Q(17.2, 19.6, 19, 25.6)); dn = under(dn, solid(sh, (170, 171, 170)), Q(17.5, 20, 18.5, 24.6))
n = put(n, dn, banner)
# the block stands in front of the pile
n = put(n, s, P((201.8, 267.6), (223.2, 256.6), (244, 267), (244, 281), (223.5, 291), (201.8, 280)) * block)
# --- lips: the sprite's plain steel edge
ac = accent(K) * (1 - banner) * (1 - side) * (1 - slot); n = worn_line(n, K, ac, .70, .6)
m2 = side * 0; l2 = P((380, 247.6), (446.8, 213.2), (446.8, 216.6), (380, 251)); sc = worn_line(n, K, l2 * (n[..., :3].mean(2) > .5), .70, .6); n = sc
z = (gone > 0) | (slot > 0) | (side > 0) | (banner > 0) | (ac > 0) | (l2 > 0)
for a in ((222, 219.5, 237.5), (258.2, 243, 257.5), (385.8, 266, 292), (393.8, 262, 288), (420, 231, 276), (433.6, 243, 258)): z |= rect(a[0] - 3, a[1], a[0] + 3, a[2] + 1) > 0
# --- no seams in the dirt: brightness and grain are laid separately
def low(lay, ok, sg):
    "smooth colour of the dirt only"
    w = cv2.GaussianBlur(ok, (0, 0), sg); return cv2.GaussianBlur(lay[..., :3] * ok[..., None], (0, 0), sg) / np.maximum(w, 1e-4)[..., None], w
def relax(f, hole, it=1500):
    "f carried smoothly across the hole"
    f = f.copy(); h = hole > 0
    for _ in range(it): f[h] = cv2.blur(f, (3, 3), borderType=cv2.BORDER_REPLICATE)[h]
    return f
# left heap: the lit ridge runs on up to the top (190, 221) and darkens to the right edge, as in the sprite
oldL = (cv2.erode(((s[..., 3] > .99) & (gL < .01) & (block < .01)).astype(np.uint8), np.ones((5, 5))) * rect(138, 225, 222, 300)).astype(np.float32)
base_ = 221 + (xx - 192) * .5
heap = (n[..., 3] > .02) * rect(150, 218, 222, 285) * (block < .01) * ((xx < 191) | (yy > base_ + 1.7)) * ((DL > .02) | (oldL > .5) | (xx < 200))
grow = cv2.GaussianBlur(1 - oldL, (0, 0), 2.2) + (noise(sh, 3.1, 31) - .5) * .35
new = np.clip((grow - .42) * 3 + .5, 0, 1); new[oldL < .5] = 1; new = new * heap * cv2.GaussianBlur(cv2.dilate(gL, np.ones((13, 13))), (0, 0), 1.2)
sp = cv2.resize(sprite(K)[..., :3].astype(np.float32) / 255, (W, H), interpolation=cv2.INTER_NEAREST)
so = cv2.resize((sprite(K)[..., 3] > 0).astype(np.float32), (W, H), interpolation=cv2.INTER_NEAREST) * (sp[..., 0] > sp[..., 2] * 1.25) * rect(138, 220, 216, 285)
ls, ws = low(sp, so, 5.5); lo, wo = low(s, oldL, 4.5)
hole = (oldL < .5) & (xx > 138) & (xx < 225) & (yy > 212) & (yy < 290)
rt = lo / np.maximum(ls, .02); fl_ = np.median(rt[oldL > .5], 0); rt = np.where(oldL[..., None] > .5, rt, fl_)
L = np.clip(ls * relax(rt, hole), 0, 1)
det, wd = np.ones((H, W, 3), np.float32), np.zeros(sh, np.float32); gr = np.where(oldL[..., None] > .5, s[..., :3] / np.maximum(lo, .02), 1)
for dx, dy in ((12, -20), (20, -26), (28, -39), (34, -20), (26, 4), (-4, -13), (4, -10)):                                # nearest grain first, the rest fills what is still open
    M = np.float32([[1, 0, dx], [0, 1, dy]]); g = cv2.warpAffine(gr, M, (W, H), borderValue=(1, 1, 1)); k = cv2.warpAffine(oldL, M, (W, H))
    k = np.clip(cv2.GaussianBlur(cv2.erode(k, np.ones((3, 3))), (0, 0), 1.2) * 2 - 1, 0, 1) * (1 - wd); det = det * (1 - k[..., None]) + g * k[..., None]; wd += k
lay = n.copy(); a_ = n[..., 3:]; lay[..., :3] = np.clip(L * det, 0, 1) * a_
ft = np.clip(1 - (yy - base_) / 7, 0, 1) * (xx > 190); lay[..., :3] *= 1 - ft[..., None] * np.array([.22, .27, .30], np.float32)
n = put(n, lay, new); z |= new > 0
# right heap: the copied fold beside the two posts ends nowhere in the old dirt: plain dirt instead
post = np.maximum(rect(382, 260, 390, 294), rect(390, 260, 398, 290)); okR = ((n[..., 3] > .99) & (post < .01) & (yy > line_ + 3)).astype(np.float32)
fold = rough(P((387, 293.5), (397, 284), (404, 283), (411, 297), (411, 304), (403, 306), (391, 299)), .8, 41); lf, _ = low(n, okR, 2.2)
flat_ = relax(lf, fold); w = cv2.GaussianBlur(fold, (0, 0), .8)[..., None] * okR[..., None]
g = shift(np.where(okR[..., None] > 0, n[..., :3] / np.maximum(lf, .02), 1), -10, -18)
n[..., :3] = np.clip(n[..., :3] * (1 - w) + g * flat_ * w, 0, 1); z |= w[..., 0] > 0
save(K, n, old, z, 'ca0001.py')
