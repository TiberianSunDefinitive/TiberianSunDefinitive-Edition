"""gentable.py: prints the automatic wall-base V of every garrisonable type (and the snow-art V of CA
types), then the hand-placed SEGMENTS of slots.py snapped vertically onto the art's bottom edge."""
from vfit import *
import slots


def profile(b, th):
    W, H, fr = read_shp(RAW + theater_file(b['image'], th))
    pal = load_pal(RAW + ('ISOTEM.PAL' if th == 'T' else 'ISOSNO.PAL'))
    skip = set(i for i, (r, g, bb) in enumerate(pal) if min(r, g, bb) > 150 and bb >= r) if th == 'A' else set()
    return bottom_profile(W, H, fr[0], skip)


def snap(prof, seg, reach=8):
    best = None
    for dy in range(-reach, reach + 1):
        s = (seg[0], seg[1], seg[2] + dy, seg[3])
        n = 0
        for t in range(seg[3] + 1):
            x, y = slots.seg_point(s, t)
            if x in prof and abs(prof[x] - y) <= 1:
                n += 1
        if best is None or n > best[0] or (n == best[0] and abs(dy) < abs(best[1])):
            best = (n, dy)
    return (seg[0], seg[1], seg[2] + best[1], seg[3]), best[0]


if __name__ == '__main__':
    if 'auto' in sys.argv:
        for b in garrisonables():
            th = 'T' if theater_file(b['image'], 'T') else 'A'
            v = analyse(b, th)
            extra = ''
            if b['name'].startswith('CA'):
                extra = '   # snow art: %s' % (analyse(b, 'A'),)
            print("    '%s': (%d, %d, %d, %d),%s" % ((b['name'],) + tuple(v) + (extra,)))
    types = {b['name']: b for b in garrisonables()}
    for name, segs in slots.SEGMENTS.items():
        b = types[name]
        th = 'T' if theater_file(b['image'], 'T') else 'A'
        prof = profile(b, th)
        print(name, [snap(prof, s) for s in segs])
