"""CA0005 clean: long hull with steel angle frame. Underside, posts and rails completed from the hull's own bars."""
from kit135 import *
K = 'CA0005_T0'; old = load(K); s = pre(old); H, W = s.shape[:2]; sh = (H, W)
rect = lambda x0, y0, x1, y1: poly(sh, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)])
P = lambda *a: poly(sh, list(a))
yy, xx = np.mgrid[:H, :W].astype(np.float32) + .5
B = lambda x: (x, 135.2 - (x - 340.5) * .505)      # centre of the bottom rail
R = lambda x: (x, 134.4 - (x - 312.5) * .5)        # centre of the lower rail with its shadow
n = s.copy()
# --- what goes away
gone = P((150, 131), (157.4, 131), (203, 155), (207, 158), (216, 170), (231, 181), (249, 180), (268, 160), (289, 150.5), (281, 163.6), (281, 170), (292, 215), (150, 215))
gone = np.maximum(gone, P((303, 142), (320, 134.5), (334, 141), (345, 160), (345, 190), (280, 190), (280, 165.5), (293, 159), (295, 151)))
gone = np.maximum(gone, P((369, 109.4), (402.6, 91.4), (407.4, 78.6), (430, 78), (430, 140), (340, 160), (339, 137.5), (358, 128), (369, 122)))
n = n * (1 - gone[..., None])
# --- underside plates: the hull's own dark plate
dk = solid(sh, np.median(s[124:130, 338:346, :3].reshape(-1, 3), 0) * 255 * 1.12)
dk[..., :3] *= (1 + (noise(sh, 7, 4) - .5) * .12 + (noise(sh, 1.1, 8) - .5) * .12)[..., None]
left = P((157.6, 130.5), (204, 154), (209, 157), (234, 184), (234, 188.4), (160, 138.5))
right = P((268, 157), (402.6, 91), (403.4, 94.6), (377.5, 117.6), (284, 164.4), (249, 187.8), (245, 186))
front = P((208, 157), (270, 157), (247, 187), (246, 188.4), (234, 188.4), (231, 183))
pl = gain(dk, (1.22, 1.3, 1.42)); g = 1.15 - .35 * np.clip((yy - 131 - (xx - 158) * .52) / 26, 0, 1); pl[..., :3] *= g[..., None]
def under(n, lay, m): return lay * m[..., None] + n * (1 - m[..., None])
n = under(n, pl, left * gone); n = under(n, dk, right * gone)
tri = gain(dk, (1.28, 1.36, 1.42)); g = 1.05 - .25 * np.clip((yy - 158) / 28, 0, 1); tri[..., :3] *= g[..., None]
mid = cv2.GaussianBlur(rect(228, 150, 251.5, 190), (0, 0), 1.2) * (yy > 156.5); mid = np.maximum(mid, rect(228.5, 156.5, 251, 190))
n = under(n, tri, front * np.maximum(gone, mid))
# --- bars
la, lb = B(340.5), B(356.5)
def low(n, qa, qb, g=1.0): return over(n, gain(strip(s, la, lb, qa, qb, 1.6, 1.7), g))
def bar(n, a, b, qa, qb, hw, hw2, g): return over(n, gain(strip(s, a, b, qa, qb, hw, hw2), g))
br = ((299.8, 146.2), (289.5, 159.6))
for qa, qb in (((277, 157.5), (263, 177)), ((394, 96), (384, 111))): n = over(n, gain(strip(s, *br, qa, qb, 1.7), .9))
n = over(n, gain(strip(s, *br, (326, 133.5), (316, 147), 1.7), .9) * np.maximum(gone, rect(326, 120, 338, 160))[..., None])
n = low(n, (247.5, 186.4), (266, 174.9)); n = low(n, (265, 175.5), (284.4, 163.5)); n = low(n, B(292.5), B(309)); n = low(n, B(308), B(325)); n = low(n, B(324), B(340))
n = low(n, B(357.5), B(378)); n = low(n, (377, 117), (402.6, 93.2))
n = line(n, (181, 143.2), (184, 154), 1.0, (16, 18, 20), .8); n = line(n, (182, 143.6), (185, 154.4), .7, (70, 75, 80), .6)
n = low(n, (159.6, 136.6), (197, 162), 1.2); n = low(n, (196, 161.3), (234.5, 186.6), 1.2)
# corner struts below the rail, from the two struts above it
n = bar(n, (244, 124), (266, 150.5), (207.5, 158), (235.5, 187), 2.6, 2.6, .60)
n = bar(n, (237, 126), (213, 150), (269, 158.5), (245.5, 187), 2.6, 2.6, .54)
n = low(n, (233.5, 186.8), (248.5, 186.8), 1.1)
n = rust(n, K, P((213, 161), (265, 161), (246, 185), (235, 185)) * (np.abs(xx - 240) > 6 - (yy > 176) * 6), (92, 55, 28), .55, 3)
# top rail behind the plate
n = put(n, shift(s, 14, 0), rect(227, 152.4, 241, 158)); n = put(n, shift(s, -12, 0), rect(241, 152.4, 251.5, 158))
# --- porch: wall behind the banner, in the shade of the grating
wall = gain(tile(s, (377, 86, 387, 92), sh, 5), .80); d = np.clip((yy - (105 - (xx - 336) * .53)) / 13, 0, 1); wall[..., :3] *= (.55 + .45 * d)[..., None]
pw = P((335.2, 105.2), (362.6, 90.2), (363.4, 90.2), (363.4, 106), (327, 125), (327, 112), (330, 100), (335, 100))
n = put(n, wall, pw)
n = over(n, strip(s, (309.5, 96.5), (321, 110.5), (319.5, 108.7), (331, 122.5), 3.0) * np.maximum(rect(325.6, 100, 340, 130), 0)[..., None])
pu = P((326, 128), (369.4, 106.4), (369.4, 120), (340, 135), (326, 142)) * np.maximum(np.maximum(rect(325, 100, 337.4, 160), rect(357.5, 90, 370, 160)), P((330, 122), (370, 102), (370, 112), (330, 133)))
n = put(n, dk, pu)
n = rust(n, K, pw * (yy > 112 - (xx - 336) * .5), (112, 72, 38), .6)
for a, b in ((325, 339.5), (339, 353.5), (353, 369.6)): n = over(n, strip(s, R(305.5), R(319), R(a), R(b), 4.4))
n = low(n, B(324), B(340)); n = low(n, B(357.5), B(372))
n = over(n, gain(strip(s, *br, (358.5, 118), (354, 124), 1.7), .9) * rect(357, 112, 362, 126)[..., None])
# posts: plain steel bars like the frame uprights
def post(n, x, y0, y1):
    n = over(n, strip(s, (302.1, 99), (302.1, 128), (x, y0), (x, y1), 3.2, 3.2))
    return n
post_n = post(n, 333.2, 100.5, 155.5); post_n = post(post_n, 366.1, 80, 139.5); n = post_n
# corner of the grating, over the head of the near post
n = over(n, strip(s, (315, 93.6), (325, 98.7), (326, 99.2), (334.6, 103.6), 2.0)); n = over(n, strip(s, (352, 94.9), (343, 99.7), (340, 101.3), (333.6, 104.7), 1.7))
# the planks left a tan rim under the lip
t_ = (np.abs(yy - (131.6 + (xx - 158) * .5)) < 2.6) & (xx > 160) & (xx < 205); g = n[..., :3].mean(2, keepdims=True); tan = t_ & (n[..., 0] - n[..., 2] > .03)
n[..., :3] = np.where(tan[..., None], np.minimum(g * .8, .24), n[..., :3])
ac = accent(K) * ((xx < 203) & (yy > 118)); n = worn_line(n, K, ac, .56)
n = line(n, (157.4, 130.2), (202.6, 152.9), 1.9, (112, 114, 114)); n = line(n, (157.8, 131.6), (203, 154.3), 1.1, (34, 35, 37)); n = line(n, (158, 129.1), (201.6, 151), .8, (58, 58, 58), .8)
z = (P((156.5, 128), (160, 128), (203, 150), (203.5, 156), (156.5, 132.5)) > 0) | tan | (P((326, 96), (334, 94), (342, 100), (334, 107), (326, 104)) > 0) | (gone > 0) | (left > 0) & (yy > 132.6 + (xx - 158) * .5) | (ac > 0) | (rect(227, 152.4, 252, 190) > 0) | (pw > 0) | (pu > 0)
z |= (rect(325, 98, 338, 160) > 0) | (P((357, 128), (357, 100), (361, 86), (362, 80), (370, 80), (370, 145), (357, 145)) > 0) | (P((330, 119), (370, 99), (370, 117), (330, 130)) > 0)
save(K, n, old, z, 'ca0005.py')
