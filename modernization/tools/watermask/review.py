import sys; sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from classify import *
P = np.load('pal_sno.npy')
def panel(n, srcdir):
    idx, part, sub, x0, y0, recs = composite(n)
    art = np.where((idx >= 0)[..., None], P[np.maximum(idx, 0)], np.array([40, 40, 40], np.uint8)).astype(np.float64)
    mk = np.array(Image.open('%s/%s.png' % (srcdir, n)).convert('RGBA')).astype(np.float64)
    a = mk[..., 3:4] / 255.0 * 0.55
    ov = art * (1 - a) + mk[..., :3] * a
    return np.concatenate([art, np.full((art.shape[0], 3, 3), 20.0), ov], 1).astype(np.uint8)
srcdir = sys.argv[1]; out = sys.argv[2]; names = sys.argv[3:]; S = 3
ims = [panel(n, srcdir) for n in names]
H = max(i.shape[0] for i in ims); W = sum(i.shape[1] + 8 for i in ims)
o = np.full((H, W, 3), 90, np.uint8); x = 0
for i in ims: o[:i.shape[0], x:x+i.shape[1]] = i; x += i.shape[1] + 8
Image.fromarray(o).resize((W*S, H*S), Image.NEAREST).save(out)
