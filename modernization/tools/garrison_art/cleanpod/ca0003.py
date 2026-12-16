"""CA0003 clean: five-bay tube-frame hull. Hidden bays are the same module as bay 1-2: posts at x 277, 326, 374, 414."""
from kit135 import *
K = 'CA0003_T0'; old = load(K); s = pre(old); n = s.copy(); H, W = s.shape[:2]; sh = (H, W)
rect = lambda x0, y0, x1, y1: poly(sh, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)])
# bay 3 behind the banner = bay 2
n = put(n, shift(s, 48, 0), rect(331, 89, 370, 140))
# without the rust of bay 2 on the rail: the bare rail of bay 1, laid over the middle
n = put(n, shift(s, 89, 0), rect(336, 122, 350, 133)); n = put(n, shift(s, 95, 0), rect(350, 122, 363, 133))
# bottom row, posts and rail
for dx, x0, x1 in ((48, 311, 359), (96, 359, 399), (136, 399, 420)): n = put(n, shift(s, dx, 0), rect(x0, 137, x1, 162))
# corner triangles
n = put(n, shift(s, 160, 0), cv2.GaussianBlur(poly(sh, [(405, 144), (438, 144), (438, 149), (421, 166), (405, 166)]), (0, 0), 1.6) * rect(419.5, 139, 440, 162))
cut = poly(sh, [(183.4, 77), (238, 36), (417, 36), (473.6, 76), (473.6, 127), (470, 129), (421, 157.3), (421, 161.2), (236, 161.2), (236, 157), (187, 128.4), (183.4, 127)])
hull = poly(sh, [(183.4, 77), (238, 36), (417, 36), (473.6, 76), (473.6, 131), (420.5, 161.2), (233.5, 161.2), (183.4, 130)])
# outer uprights: the bags left a tan rim on them
for x, c in ((183, 92), (184, 112)): n[82:131, x] = [c / 255.] * 3 + [1]
for x, c in ((472, 104), (473, 74)): n[84:131, x] = [c / 255.] * 3 + [1]
low = np.zeros(sh, bool); low[78:] = True
n = np.where(low[..., None], n * cut[..., None], n)
# lower corner joints: the upright's own end carried down; the foot joint of post 1 turned round from post 5 side
n = put(n, shift(n, 0, 9), rect(183, 126, 187.5, 131) * hull); n = put(n, shift(n, 0, 9), rect(469, 126, 474, 131) * hull)
n = put(n, shift(s, -38, 0), poly(sh, [(234.5, 157), (243, 157), (243, 161.2), (234.5, 161.2)]) * hull)
def bar(a, b, off, qa, qb, g):
    a, b = np.array(a, float), np.array(b, float); d = (b - a) / np.linalg.norm(b - a); o = np.array([-d[1], d[0]]) * off
    return gain(strip(s, a + o, b + o, qa, qb, 2.9), g)
n = over(n, bar((424, 93.2), (466, 114.6), -1.7, (187, 129.3), (236, 158), .86))
n = over(n, bar((188, 113.5), (230, 92), -.6, (470, 129.3), (419, 158.6), .86))
# the concrete block: its top comes to a corner behind the bag
bl = s * (rect(268, 162, 312, 200) * (s[..., 3] > 0))[..., None]
top = tile(s, (283, 168, 300, 174), sh)
m = poly(sh, [(287, 166.6), (293.5, 163.2), (312, 172.6), (310, 175), (303, 174)]); bl = bl * (1 - poly(sh, [(293.5, 160), (316, 160), (316, 174.4), (310, 174.4), (303, 173.4), (289, 167)]))[..., None]
bl = put(bl, top, m); n = over(n, bl)
ac = accent(K); ac[80:] = 0; n = worn_line(n, K, ac)
z = rect(331, 89, 370, 140) > 0
z |= rect(311, 137, 420, 268) > 0
z |= poly(sh, [(150, 60), (185, 78), (185, 127), (190, 127), (236, 152), (245, 162), (262, 200), (150, 200)]) > 0
z |= poly(sh, [(419, 139), (434, 139), (470, 126), (472, 126), (472, 80), (520, 80), (520, 200), (419, 200)]) > 0
z |= (ac > 0) | (m > 0) | (rect(293, 160, 312, 174) > 0)
save(K, n, old, z, 'ca0003.py')
