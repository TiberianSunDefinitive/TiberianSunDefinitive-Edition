import sys, json, os; sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from classify import *
from PIL import ImageDraw
corr = json.load(open('corrections.json'))
def region(spec, part, shape):
    if spec == 'all':
        return np.ones(shape, bool)
    m = np.ones(shape, bool)
    if 'poly' in spec:
        im = Image.new('L', (shape[1], shape[0]), 0)
        ImageDraw.Draw(im).polygon([tuple(p) for p in spec['poly']], fill=1, outline=1)
        m &= np.array(im) > 0
    if 'part' in spec:
        m &= part == spec['part']
    return m
def final(n):
    cls, idx, part, sub, x0, y0, recs, tw = auto(n)
    a = cls.copy(); out = cls.copy()
    ops = corr.get(n, [['ice', 'all']])     # WCliff: ice cliffs over frozen water (checked by eye, all 28)
    live = out != NONE
    for op, spec in ops:
        r = region(spec, part, out.shape) & live
        if op == 'ice': out[r & (out != ROCK)] = ICE
        elif op == 'fall': out[r & (out != ROCK)] = FOAM
        elif op == 'water': out[r & (out != ROCK)] = WATER
        elif op == 'rock': out[r] = ROCK
        elif op == 'auto': out[r] = a[r]
        elif op == 'flow':
            out[r] = np.where(a[r] == ICE, FOAM, a[r])
        elif op == 'flownear':
            from scipy.ndimage import binary_closing, binary_fill_holes
            near = binary_fill_holes(binary_closing(np.pad(a == WATER, 4), iterations=3)[4:-4, 4:-4]) & r
            out[near] = np.where(a[near] == ICE, FOAM, a[near])
        elif op == 'calm':
            out[r] = np.where(a[r] == FOAM, ICE, a[r])
        else: raise ValueError(op)
    return out
if __name__ == '__main__':
    d = sys.argv[1] if len(sys.argv) > 1 else 'final'
    os.makedirs(d, exist_ok=True)
    for n in TILES:
        out = final(n)
        Image.fromarray(colorize(out)).save('%s/%s.png' % (d, n))
        c = np.bincount(out.ravel(), minlength=5)
        print(n, 'rock %d ice %d water %d foam %d' % tuple(c[1:]))
