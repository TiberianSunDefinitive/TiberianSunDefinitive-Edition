"""Family share masks of the stock transition pieces, measured from the art the way the engine's blend does
(latblend.h Piece_Scores / Piece_Shares)."""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata

SCORE_LIMIT, SCORE_SOFT, SCORE_SEEN = 3.0, 1.5, 2.0e-4
RY, RX = 2, 4


def in_diamond(x, y):
    hs = tsdata.half_span(y)
    return 24 - hs <= x < 24 + hs


def plain_counts(names):
    counts = [0] * 256
    for n in names:
        d = tsdata.read(n)
        if d is None:
            continue
        t = tsdata.Tmp(d)
        for c in t.cells:
            if c is not None and c['ramp'] == 0:
                for v in c['pix']:
                    counts[v] += 1
    return counts


def scores(fam, clear, pal):
    ft, ct = float(sum(fam)), float(sum(clear))
    def mean(cnt, tot):
        return [sum(cnt[i] * pal[i][k] for i in range(256)) / tot for k in range(3)]
    mf, mc = mean(fam, ft), mean(clear, ct)
    axis = [mf[k] - mc[k] for k in range(3)]
    len2 = max(sum(a * a for a in axis), 1e-6)
    out = []
    for i in range(256):
        f, c = fam[i] / ft, clear[i] / ct
        if f + c > SCORE_SEEN:
            v = math.log((f + 1e-3) / (c + 1e-3))
        else:
            t = sum((pal[i][k] - mc[k]) * axis[k] for k in range(3))
            v = (t / len2 - 0.5) * 2.0 * SCORE_LIMIT
        out.append(max(-SCORE_LIMIT, min(SCORE_LIMIT, v)))
    return out


def shares(pix, sc):
    """48 x 24 list of family share 0..1 (None outside the diamond)."""
    rect = tsdata.diamond_to_rect(pix)
    out = [[None] * 48 for _ in range(24)]
    for y in range(24):
        for x in range(48):
            if not in_diamond(x, y):
                continue
            s, n = 0.0, 0
            for dy in range(-RY, RY + 1):
                for dx in range(-RX, RX + 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < 48 and 0 <= ny < 24 and in_diamond(nx, ny):
                        s += sc[rect[ny][nx]]; n += 1
            out[y][x] = max(0.0, min(1.0, 0.5 + (s / n) / (2.0 * SCORE_SOFT)))
    return out


def edge_shares(sh):
    """Mean family share near each edge: N (upper right), E (lower right), S (lower left), W (upper left)."""
    acc = {'N': [0, 0], 'E': [0, 0], 'S': [0, 0], 'W': [0, 0]}
    for y in range(24):
        for x in range(48):
            if sh[y][x] is None:
                continue
            px, py = x + 0.5 - 24.0, y + 1.0
            u = 0.5 * (py / 12.0 + px / 24.0)
            v = 0.5 * (py / 12.0 - px / 24.0)
            for name, d in (('N', v), ('E', 1 - u), ('S', 1 - v), ('W', u)):
                if d < 0.22:
                    acc[name][0] += sh[y][x]; acc[name][1] += 1
    return {k: a[0] / max(a[1], 1) for k, a in acc.items()}


if __name__ == '__main__':
    pal = tsdata.palette('TEM')
    clear = plain_counts(['CLEAR01.TEM'] + ['CLEAR01%s.TEM' % c for c in 'ABCDEFG'])
    for fam, plain, pre in (('rough', 'RUFF01', 'CLAT'), ('sand', 'SANDY01', 'DLAT'), ('green', 'GREEN01', 'GLAT')):
        fc = plain_counts([plain + '.TEM'] + ['%s%s.TEM' % (plain, c) for c in 'ABCDEFG'])
        sc = scores(fc, clear, pal)
        for i in range(16):
            t = tsdata.Tmp(tsdata.read('%s%02d.TEM' % (pre, i + 1)))
            e = edge_shares(shares(t.cells[0]['pix'], sc))
            bits = sum((1 << k) for k, n in enumerate('NESW') if e[n] < 0.5)
            print(fam, 'file %02d offset %2d' % (i + 1, i), ' '.join('%s=%.2f' % (n, e[n]) for n in 'NESW'), 'measured mask', bits, 'OK' if bits == i else '')
