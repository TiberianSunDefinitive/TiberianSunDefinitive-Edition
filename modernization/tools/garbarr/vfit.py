"""vfit.py: finds the base line of the two camera-facing walls ("V": left corner -> bottom corner -> right
corner, slopes -/+ 1/2) of every garrisonable building from its art, relative to the draw point."""
from common import *


def bottom_profile(W, H, f, skip=()):
    prof = {}
    for xx in range(f['w']):
        for yy in range(f['h'] - 1, -1, -1):
            v = f['pix'][yy * f['w'] + xx]
            if v and v not in skip:
                prof[f['x'] + xx - W // 2] = f['y'] + yy - H // 2
                break
    return prof


def fit_v(prof, fw, fh, tol=2, maxmiss=3):
    """Best V (bx, by, lenL, lenR) on the bottom profile. x,y relative to the draw point."""
    fbx, fby = (fw - fh) * 24, (fw + fh) * 12          # foundation bottom vertex
    best = None
    for bx in range(min(prof), max(prof) + 1):
        for by in range(fby - 50, fby + 7):
            ext = []
            n = 0
            for sgn in (-1, 1):
                miss, last = 0, 0
                x = bx
                while miss <= maxmiss:
                    exp = by - abs(x - bx) / 2.0
                    y = prof.get(x)
                    if y is not None and abs(y - exp) <= tol:
                        n += 1
                        last = abs(x - bx)
                        miss = 0
                    elif y is not None and y > exp:
                        miss = 0          # something stands in front of the wall here; keep walking
                    else:
                        miss += 1
                    x += sgn
                ext.append(last)
            score = n - 0.1 * abs(bx - fbx)
            if best is None or score > best[0]:
                best = (score, bx, by, ext[0], ext[1])
    return best[1:] if best else None


def analyse(b, th):
    W, H, fr = read_shp(RAW + theater_file(b['image'], th))
    pal = load_pal(RAW + ('ISOTEM.PAL' if th == 'T' else 'ISOSNO.PAL'))
    # snow drifts / pale ground skirts hide the wall base: ignore near-white bluish pixels
    skip = set(i for i, (r, g, bb) in enumerate(pal) if min(r, g, bb) > 150 and bb >= r) if th == 'A' else set()
    return fit_v(bottom_profile(W, H, fr[0], skip), b['fw'], b['fh'])


if __name__ == '__main__':
    for b in garrisonables():
        th = 'T' if theater_file(b['image'], 'T') else 'A'
        print(b['name'], b['fw'], b['fh'], 'V =', analyse(b, th), 'foundation bottom', ((b['fw'] - b['fh']) * 24, (b['fw'] + b['fh']) * 12))
