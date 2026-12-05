"""audit.py: measured checks and sheets for the garrison overlays designed in accent.py.

    py -I audit.py check [NAMES]            one line per type, theatre and frame: the measures below, and FAIL marks
    py -I audit.py sheets OUTDIR [NAMES]    work sheets: the design lines on the art, normal over damaged, 4x
    py -I audit.py held OUTDIR [NAMES]      the held look, normal beside damaged, a row per theatre, 3x
    py -I audit.py owner OUTDIR [NAMES]     per type: art beside the held look, both frames, every theatre, 3x
    py -I audit.py review OUTDIR [NAMES]    per type and theatre: design lines beside the held look, both frames, 3x
    py -I audit.py parity DEBUG.LOG         the engine's own figures of a [Benchmark] GarrisonShow run against this tool
    py -I audit.py view OUT.png NAME TH FRAME [SCALE]   one frame: the design lines beside the held look, and the check
    py -I audit.py fit NAME TH FRAME        snaps the outlines of that frame to the art's edges and prints them
    py -I audit.py box NAME TH FRAME        the lifts at which the body's plan, raised, lies on roof edges
    py -I audit.py zoom OUT.png NAME TH FRAME [x0,x1,y0,y1|-] [OUTLINE ...]   the art at 6x with the design lines

What is measured, on the art of the frame itself:
  band   on-edge: the share of the outline's length whose edges lie on an edge of the art. The art's mean brightness
         is read along lines parallel to each outline edge (air counts as dark, so the silhouette is an edge); the
         edge passes when that brightness steps by EDGE_STEP within 1.5 px of it. A failing edge is listed with its
         own step and the strongest step within 6 px. air: the share of the outline with no art just inside it.
         The short sides of a round outline are measured in runs.
  ridge  roof: the share of its columns with solid art under the skyline; teeth: the share of columns that stand
         more than 2 rows above or below the columns 1 or 2 either side. A clean ridge or verge passes; spars, fins and posts fail.
  round  a round roof is the top face of a drum, whose front rim the art shades without a step: the share of the
         ellipse's upper arc that lies within 2 px of the skyline.
  fixture on-art: the share of its area that lies on art.
  flag   solid: the pole foot stands on a block of opaque art (accent.flag_solid); for a tech structure, whose pole
         stands on the ground, ground: no art lies below the foot in its columns.
  bags   front: the drawn segments of the runs along the walls; gaps: those left out because a yard, forecourt,
         porch, fence or debris field of that frame stands in their way (accent.bag_front_blocked); on-art: drawn
         front segments whose ground point lies above the lowest art of their columns (they would stand on the
         building or its yard), which must be 0 on both frames. shown: the segments behind the body that this frame
         draws (accent.frame_bags leaves out those whose foot the art covers); covered-foot: shown ones with a covered
         foot, which must be 0.
"""
import sys, os, math
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))     # py -I leaves the script folder off the path
import accent
from accent import *

EDGE_STEP = 12          # an outline edge lies on an edge of the art when the mean brightness steps this much across it
EDGE_SHARE = 0.6        # the fit takes the nearest step at least this strong beside the strongest within its reach
EDGE_PASS = 0.85        # a band needs this share of its outline's length on edges of the art
AIR_PASS = 0.15         # an outline edge may have this share of its points over no art
GROUND_REACH = 4        # a tech structure's pole stands on the ground: at most this much art below its foot (the base's edge)
RED = (220, 32, 24)


class Art:
    """One art frame on its whole canvas: palette indices, opacity and brightness, addressed from the draw point."""

    def __init__(self, name, th, fi):
        b = TYPES[name]
        W, H, fr = art(b, th)
        f = fr[fi]
        self.name, self.th, self.fi, self.b, self.f = name, th, fi, b, f
        self.W, self.H, self.ox, self.oy = W, H, W // 2, H // 2
        idx = np.zeros((H, W), np.uint8)
        idx[f['y']:f['y'] + f['h'], f['x']:f['x'] + f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w'])
        self.idx = idx
        self.op = idx > 0
        self.pal = art_pal(name, th)
        lum, _ = luma_table(self.pal)
        self.lum = np.array(lum, np.float32)[idx]
        cols = np.where(self.op.any(axis=0))[0]
        self.top = {int(c) - self.ox: int(np.argmax(self.op[:, c])) - self.oy for c in cols}
        self.bottom = {int(c) - self.ox: int(H - 1 - np.argmax(self.op[::-1, c])) - self.oy for c in cols}

    def opaque(self, x, y):
        ax, ay = int(math.floor(x + 0.5)) + self.ox, int(math.floor(y + 0.5)) + self.oy
        return 0 <= ax < self.W and 0 <= ay < self.H and bool(self.op[ay, ax])

    def luma(self, x, y):
        ax, ay = int(math.floor(x + 0.5)) + self.ox, int(math.floor(y + 0.5)) + self.oy
        return float(self.lum[ay, ax])

    def low(self, x, reach=2):
        """The lowest art row in the columns round x, or None."""
        rows = [self.bottom[c] for c in range(x - reach, x + reach + 1) if c in self.bottom]
        return max(rows) if rows else None


# ---------------------------------------------------------------- band: outline on roof edges
PROFILE_REACH = 6       # the art is read this far either side of an outline edge
AIR_VALUE = -60.0       # the brightness a transparent pixel counts as, so the silhouette is the strongest edge


def edge_profile(A, a, b, nx, ny):
    """{d: mean brightness of the art along the edge a-b moved d px into the outline}, and the share of the points
    one pixel inside the edge with no art."""
    return run_profile(A, [(a, b, nx, ny)])


def run_profile(A, run):
    """edge_profile over a run of edges [(a, b, nx, ny)] taken as one: the short sides of a round outline."""
    prof = {d: 0.0 for d in range(-PROFILE_REACH - 1, PROFILE_REACH + 2)}
    air = count = 0
    total = 0.0
    for a, b, nx, ny in run:
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy)
        total += ln
        ends = 2 if len(run) == 1 else 0
        ts = [t for t in range(int(ln) + 1) if ends <= t <= ln - ends] or [ln / 2]
        count += len(ts)
        for d in prof:
            for t in ts:
                px, py = a[0] + dx * t / ln + nx * d, a[1] + dy * t / ln + ny * d
                if A.opaque(px, py):
                    prof[d] += A.luma(px, py)
                else:
                    prof[d] += AIR_VALUE
                    if d == 1:
                        air += 1
    return {d: v / count for d, v in prof.items()}, air / count, total


def edge_fit(A, a, b, nx, ny):
    """(contrast at the edge, strongest contrast near it, where that lies, air share, length). Contrast is the step
    in mean brightness between neighbouring lines parallel to the edge; 'at the edge' is within 1.5 px of it."""
    return run_fit(A, [(a, b, nx, ny)])


def run_fit(A, run):
    prof, air, ln = run_profile(A, run)
    steps = {d - 0.5: abs(prof[d] - prof[d - 1]) for d in range(-PROFILE_REACH, PROFILE_REACH + 2)}
    here = max(v for d, v in steps.items() if abs(d) <= 1.5)
    where = max(steps, key=lambda d: (steps[d], -abs(d)))
    return here, steps[where], where, air, ln


RUN_LENGTH = 14         # sides shorter than this are measured together with their neighbours, up to about this length
RUN_TURN = 50           # ... while the outline turns less than this many degrees over the run


def outline_edges(A, pts, paint):
    """[(index, on edge?, contrast here, strongest, where, air, length)] for each painted edge of the outline, or for
    each run of short edges of a round one."""
    n = len(pts)
    area = sum(pts[i][0] * pts[(i + 1) % n][1] - pts[(i + 1) % n][0] * pts[i][1] for i in range(n))
    sides = []
    for i in range(n):
        a, b = pts[i], pts[(i + 1) % n]
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy)
        if ln == 0 or not paint[i]:
            sides.append(None)
            continue
        nx, ny = (-dy / ln, dx / ln) if area > 0 else (dy / ln, -dx / ln)      # into the outline
        sides.append((a, b, nx, ny, ln, math.degrees(math.atan2(dy, dx))))
    out = []
    i = 0
    while i < n:
        if sides[i] is None:
            i += 1
            continue
        run = [sides[i]]
        j = i + 1
        while (j < n and sides[j] is not None and sum(e[4] for e in run) < RUN_LENGTH and sides[j][4] < RUN_LENGTH
               and abs((sides[j][5] - run[0][5] + 180) % 360 - 180) < RUN_TURN and run[0][4] < RUN_LENGTH):
            run.append(sides[j])
            j += 1
        here, best, where, air, ln = run_fit(A, [e[:4] for e in run])
        ok = here >= EDGE_STEP and air <= AIR_PASS
        out.append((i, ok, here, best, where, air, ln))
        i = j
    return out


def band_measure(A, pts, paint):
    """(share of the outline's length that lies on an edge of the art, share over air, the edges that do not)."""
    edges = outline_edges(A, pts, paint)
    total = sum(e[6] for e in edges) or 1.0
    on = sum(e[6] for e in edges if e[1]) / total
    air = sum(e[6] * e[5] for e in edges) / total
    return on, air, [e for e in edges if not e[1]]


RIDGE_SOLID = 4         # a ridge column is roof when this many of its top RIDGE_ROWS rows are art (not a spar or a post)
RIDGE_ROWS = 6
RIDGE_STEP = 2          # a tooth: a column whose top stands this many rows clear of the columns 1 or 2 either side
RIDGE_PASS = 0.9        # share of a ridge's columns that must be roof
FIX_PASS = 0.7          # share of a fixture's area that must be art


def ridge_measure(A, x0, x1, skips=()):
    """(share of the ridge's columns that are solid roof, share where the skyline jumps): a clean ridge or verge has
    art under every column and a skyline without teeth; burnt spars, fins and posts fail."""
    tops = column_tops(A.name, A.fi, A.th, x0, x1, skips)
    cols = [x for x in range(x0, x1 + 1) if tops[x] is not None]
    skipped = set(x for s0, s1 in skips for x in range(s0, s1 + 1))
    solid = jag = n = 0
    for x in cols:
        if x in skipped:
            continue
        n += 1
        solid += sum(1 for r in range(RIDGE_ROWS) if A.opaque(x, tops[x] + r)) >= RIDGE_SOLID
        for reach in (1, 2):
            a, c = tops.get(x - reach), tops.get(x + reach)
            if a is not None and c is not None and ((a - tops[x] > RIDGE_STEP and c - tops[x] > RIDGE_STEP) or (tops[x] - a > RIDGE_STEP and tops[x] - c > RIDGE_STEP)):
                jag += 1
                break
    return solid / max(1, n), jag / max(1, n)


def round_measure(A, cx, cy, rx, ry, span=None):
    """A round roof is the top face of a drum: the share of the ellipse's painted upper arc that lies on the art's skyline."""
    on = n = 0
    for x in range(int(cx - rx) + 2, int(cx + rx) - 1):
        if span is not None and not span[0] <= x <= span[1]:
            continue
        y = cy - ry * math.sqrt(max(0.0, 1 - ((x - cx) / rx) ** 2))
        n += 1
        on += x in A.top and abs(A.top[x] - y) <= 2
    return on / max(1, n)


def fix_measure(A, pts):
    """The share of a fixture's area that lies on art."""
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    total = on = 0
    for y in range(min(ys), max(ys) + 1):
        for x in range(min(xs), max(xs) + 1):
            if inside(pts, x, y):
                total += 1
                on += A.opaque(x, y)
    return on / max(1, total)


def fit_outline(A, pts, paint, rounds=3, reach=3.5):
    """The outline with every edge moved along its normal onto the nearest clear edge of the art within reach."""
    pts = [(float(p[0]), float(p[1])) for p in pts]
    n = len(pts)
    for _ in range(rounds):
        area = sum(pts[i][0] * pts[(i + 1) % n][1] - pts[(i + 1) % n][0] * pts[i][1] for i in range(n))
        lines = []
        for i in range(n):
            a, b = pts[i], pts[(i + 1) % n]
            dx, dy = b[0] - a[0], b[1] - a[1]
            ln = math.hypot(dx, dy) or 1.0
            nx, ny = (-dy / ln, dx / ln) if area > 0 else (dy / ln, -dx / ln)
            prof, air, _ = edge_profile(A, a, b, nx, ny)
            steps = {d - 0.5: abs(prof[d] - prof[d - 1]) for d in range(-PROFILE_REACH, PROFILE_REACH + 2) if abs(d - 0.5) <= reach}
            top = max(steps.values())
            near = [d for d, v in steps.items() if v >= max(EDGE_STEP, EDGE_SHARE * top)]
            move = min(near, key=abs) if (paint[i] and near) else 0.0
            move = move - 0.5 if move > 0 else move + 0.5      # the outline runs along the first row inside the step
            lines.append(((a[0] + nx * move, a[1] + ny * move), (dx, dy)))
        new = []
        for i in range(n):
            (p1, d1), (p2, d2) = lines[i - 1], lines[i]
            m = line_meet(p1, d1, p2, d2)
            new.append(p2 if m is None else m)
        pts = new
    return [(rnd(x), rnd(y)) for x, y in pts]


def box_lifts(A, name):
    """[(edge share, lift)] for the body's plan (the ring corners) raised by each lift, best first."""
    b = TYPES[name]
    pts, nfront = ring_points(name, b['fw'], b['fh'])
    if len(pts) != 4 or nfront != 3:
        return []
    L, F, R, T = pts
    res = []
    for lift in range(4, A.oy + F[1]):
        pts = [(p[0], p[1] - lift) for p in (L, T, R, F)]
        e, air, _ = band_measure(A, pts, [True] * 4)
        res.append((round(e, 2), lift))
    res.sort(reverse=True)
    return res[:5]


# ---------------------------------------------------------------- flag and bags
def flag_measure(A):
    """(foot or None, 'solid'/'ground'/'none'/FAIL text)."""
    b = A.b
    foot = flag_foot(A.name, A.th, A.fi)
    if foot is None:
        return None, 'none'
    x, y = foot
    if b['maxocc'] <= 0:
        low = A.low(x, 1)
        return foot, 'ground' if low is None or low <= y + GROUND_REACH else 'FAIL art %d px below the ground foot' % (low - y)
    f = A.f
    c, row = x + A.ox - f['x'], y + A.oy - f['y']
    if not (0 <= c < f['w'] and 0 <= row < f['h']) or not f['pix'][row * f['w'] + c]:
        return foot, 'FAIL foot in the air'
    return foot, 'solid' if flag_solid(f, c, row) else 'FAIL foot on thin art'


def bag_cover(A, x, y, frm, upper=False):
    """(pixels of the segment, those over art); upper=True counts only the rows above the ground point."""
    SW_, SH_, sand = SAND[A.th]
    s = sand[frm]
    total = hidden = 0
    for yy in range(s['h']):
        py = y + BAG_ANCHOR[1] - SH_ // 2 + s['y'] + yy
        if upper and py > y - 4:
            continue
        for xx in range(s['w']):
            if s['pix'][yy * s['w'] + xx]:
                total += 1
                if A.opaque(x + BAG_ANCHOR[0] - SW_ // 2 + s['x'] + xx, py):
                    hidden += 1
    return total, hidden


def bag_measure(A):
    """(front segments drawn, front gaps, of the drawn ones on art, back segments, of them shown, of those with a
    covered foot, [(x, y, what)]). on-art: a drawn front segment whose ground point lies above the lowest art of its
    columns: it would stand on the building or its yard instead of in front of it. A shown back segment has a free
    foot by the rule that picks them; the count of covered feet proves it on the art of this frame."""
    b = A.b
    if b['maxocc'] <= 0:
        return 0, 0, 0, 0, 0, 0, []
    W, H, fr = art(b, A.th)
    marks = []
    nf = ng = nb = on = ns = bad = 0
    for x, y, frm, back, shown in frame_segments(A.name, A.th, A.fi):
        if not back:
            if not shown:
                ng += 1
                marks.append((x, y, 'gap'))
                continue
            nf += 1
            low = A.low(x)
            if low is not None and low > y + 3:
                on += 1
                marks.append((x, y, 'on-art %d' % (low - y)))
        else:
            nb += 1
            if shown:
                ns += 1
                if bag_foot_hidden(W, H, fr[A.fi], x, y):
                    bad += 1
                    marks.append((x, y, 'foot covered'))
    return nf, ng, on, nb, ns, bad, marks


def check(names):
    fails = 0
    for name in names:
        b = TYPES[name]
        for th in theatres(name):
            for fi in (0, 1):
                A = Art(name, th, fi)
                parts = roof_parts(name, fi, th)
                bits = []
                bad = False
                source = [(k, d.get(th) if isinstance(d, dict) else d) for k, d in ROOFS.get(name, {}).get(fi, [])]
                source = [(k, d) for k, d in source if d is not None]
                for (kind, pts, paint), (skind, sdata) in zip(parts, source):
                    if skind == 'ridge':
                        solid, jag = ridge_measure(A, *sdata)
                        ok = solid >= RIDGE_PASS and jag <= 1 - RIDGE_PASS
                        bad |= not ok
                        bits.append('ridge %d..%d roof %.2f teeth %.2f%s' % (sdata[0], sdata[1], solid, jag, '' if ok else ' FAIL'))
                        continue
                    if skind == 'ellipse':
                        arc = round_measure(A, *sdata)
                        bad |= arc < EDGE_PASS
                        bits.append('round roof arc on skyline %.2f%s' % (arc, '' if arc >= EDGE_PASS else ' FAIL'))
                        continue
                    if kind != 'band':
                        on = fix_measure(A, pts)
                        bad |= on < FIX_PASS
                        bits.append('fixture on-art %.2f%s' % (on, '' if on >= FIX_PASS else ' FAIL'))
                        continue
                    e, air, off = band_measure(A, pts, paint)
                    ok = e >= EDGE_PASS
                    bad |= not ok
                    bits.append('band on-edge %.2f air %.2f%s%s' % (e, air, '' if ok else ' FAIL', ''.join(
                        ' [edge %d: %.0f here, %.0f at %+.1f, air %.2f]' % (i, here, best, where, a) for i, _, here, best, where, a, _ in off)))
                if not parts:
                    bits.append('no band')
                foot, what = flag_measure(A)
                bad |= what.startswith('FAIL')
                bits.append('flag %s %s' % ('%d,%d' % foot if foot else '-', what))
                if b['maxocc'] > 0:
                    nf, ng, on, nb, ns, cov, marks = bag_measure(A)
                    bad |= on > 0 or cov > 0
                    bits.append('bags front %d gaps %d on-art %d%s back %d shown %d covered-foot %d%s' % (nf, ng, on, ' FAIL' if on else '', nb, ns, cov, ' FAIL' if cov else ''))
                fails += bad
                print('%s %s f%d: %s' % (name, th, fi, '; '.join(bits)))
    print('frames with a FAIL: %d' % fails)


# ---------------------------------------------------------------- sheets
def to_image(cv, scale):
    a = np.array(cv.px, np.uint8)
    return Image.fromarray(a, 'RGB').resize((cv.w * scale, cv.h * scale), Image.NEAREST)


def overlay_tile(name, th, fi, S=3, grid=True):
    """The art with the design lines: band outlines (magenta), fixtures (cyan), the body's ground contact (green),
    the sandbag ground points (white in front, yellow behind, a grey cross for one left out, red where a check fails), the pole foot (red cross)."""
    b = TYPES[name]
    A = Art(name, th, fi)
    cv = tile(b, th, RED, damaged=(fi == 1), overlay=True)
    im = to_image(cv, S)
    d = ImageDraw.Draw(im)
    P = cv.P

    def X(x, y):
        return ((P[0] + x) * S + S // 2, (P[1] + y) * S + S // 2)

    if grid:
        for gx in range(-200, 201, 10):
            if 0 <= P[0] + gx < cv.w:
                d.line([X(gx, -P[1] + 10)[0], 30, X(gx, 0)[0], 30 + (6 if gx % 50 else 12)], fill=(255, 255, 255))
                if gx % 50 == 0:
                    d.text((X(gx, 0)[0] + 2, 40), str(gx), fill=(255, 255, 255))
        for gy in range(-200, 201, 10):
            if 9 <= P[1] + gy < cv.h:
                d.line([0, X(0, gy)[1], 6 if gy % 50 else 12, X(0, gy)[1]], fill=(255, 255, 255))
                if gy % 50 == 0:
                    d.text((14, X(0, gy)[1] - 5), str(gy), fill=(255, 255, 255))
    if b['maxocc'] > 0:
        pts, nfront = ring_points(name, b['fw'], b['fh'])
        d.line([X(*p) for p in pts] + [X(*pts[0])], fill=(0, 255, 0))
        marks = {(x, y): what for x, y, what in bag_measure(A)[6] if what != 'gap'}
        for x, y, frm, back, shown in frame_segments(name, th, fi):
            px, py = X(x, y)
            col = (255, 0, 0) if (x, y) in marks else ((255, 255, 0) if back else (255, 255, 255))
            if shown:
                d.rectangle([px - 2, py - 2, px + 2, py + 2], outline=col)
            else:
                cross = (140, 140, 140) if back else (255, 150, 0)      # hidden behind the body / a gap in front
                d.line([px - 2, py - 2, px + 2, py + 2], fill=cross)
                d.line([px - 2, py + 2, px + 2, py - 2], fill=cross)
    for kind, pts, paint in roof_parts(name, fi, th):
        col = (255, 0, 255) if kind == 'band' else (0, 255, 255)
        for i in range(len(pts)):
            if paint[i]:
                d.line([X(*pts[i]), X(*pts[(i + 1) % len(pts)])], fill=col)
    foot, what = flag_measure(A)
    if foot:
        px, py = X(*foot)
        col = (255, 0, 0)
        d.line([px - 9, py, px + 9, py], fill=col, width=3)
        d.line([px, py - 9, px, py + 9], fill=col, width=3)
    d.rectangle([0, 0, im.width, 26], fill=(20, 20, 24))
    d.text((3, 2), '%s %s %s  design' % (name, th, 'damaged' if fi else 'normal'), fill=(235, 235, 235))
    return im


def held_tile(name, th, fi, S=3, bare=False, rgb=RED):
    cv = tile(TYPES[name], th, rgb, damaged=(fi == 1), bare=bare)
    im = to_image(cv, S)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, im.width, 26], fill=(20, 20, 24))
    d.text((3, 2), '%s %s %s  %s' % (name, th, 'damaged' if fi else 'normal', 'art' if bare else 'held'), fill=(235, 235, 235))
    return im


def grid_image(rows, gap=6):
    w = max(sum(t.width + gap for t in r) for r in rows)
    h = sum(max(t.height for t in r) + gap for r in rows)
    out = Image.new('RGB', (w, h))
    y = 0
    for r in rows:
        x = 0
        for t in r:
            out.paste(t, (x, y))
            x += t.width + gap
        y += max(t.height for t in r) + gap
    return out


def sheets(out, names, S=4):
    """Work sheets: per type and theatre the design lines on the normal art over those on the damaged art."""
    os.makedirs(out, exist_ok=True)
    for name in names:
        for th in theatres(name):
            grid_image([[overlay_tile(name, th, 0, S)], [overlay_tile(name, th, 1, S)]]).save(os.path.join(out, 'design_%s_%s.png' % (name.lower(), th.lower())))
        print(name)


def held(out, names, S=3):
    """Per type: the held look, normal beside damaged, a row per theatre."""
    os.makedirs(out, exist_ok=True)
    for name in names:
        grid_image([[held_tile(name, th, 0, S), held_tile(name, th, 1, S)] for th in theatres(name)]).save(os.path.join(out, 'held_%s.png' % name.lower()))
        print(name)


def compact(out, names, S=2, per=3):
    """The held look of every type, normal beside damaged, a row per theatre, `per` rows to a sheet."""
    os.makedirs(out, exist_ok=True)
    rows = [[held_tile(name, th, 0, S), held_tile(name, th, 1, S)] for name in names for th in theatres(name)]
    for k in range(0, len(rows), per):
        grid_image(rows[k:k + per]).save(os.path.join(out, 'compact_%02d.png' % (k // per)))


def zooms(out, items, S=5, cols=2):
    """One sheet of enlarged frames: items are (name, theatre, frame, (x0, x1, y0, y1))."""
    tiles = []
    for name, th, fi, box in items:
        tmp = out + '.tmp.png'
        zoom(tmp, name, th, fi, box, S=S)
        im = Image.open(tmp).convert('RGB')
        ImageDraw.Draw(im).text((30, 18), '%s %s %d' % (name, th, fi), fill=(255, 255, 0))
        tiles.append(im)
        os.remove(tmp)
    grid_image([tiles[i:i + cols] for i in range(0, len(tiles), cols)]).save(out)


def review(out, names, S=3):
    """Per type and theatre: the design lines beside the held look, normal over damaged."""
    os.makedirs(out, exist_ok=True)
    for name in names:
        for th in theatres(name):
            grid_image([[overlay_tile(name, th, fi, S), held_tile(name, th, fi, S)] for fi in (0, 1)]).save(os.path.join(out, 'review_%s_%s.png' % (name.lower(), th.lower())))
        print(name)


def zoom(out, name, th, fi, box=None, S=6, extra=()):
    """The art of one frame, enlarged, with the outlines of the design (magenta) and of `extra` (yellow)."""
    A = Art(name, th, fi)
    ys, xs = np.nonzero(A.op)
    x0, x1, y0, y1 = box or (xs.min() - A.ox - 4, xs.max() - A.ox + 4, ys.min() - A.oy - 4, ys.max() - A.oy + 4)
    pal = np.array(A.pal, np.uint8)
    img = np.zeros((y1 - y0 + 1, x1 - x0 + 1, 3), np.uint8)
    img[:] = THEATER[th]['ground']
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if A.opaque(x, y):
                img[y - y0, x - x0] = pal[A.idx[y + A.oy, x + A.ox]]
    im = Image.fromarray(img, 'RGB').resize(((x1 - x0 + 1) * S, (y1 - y0 + 1) * S), Image.NEAREST)
    d = ImageDraw.Draw(im)

    def X(x, y):
        return ((x - x0) * S + S // 2, (y - y0) * S + S // 2)

    for gx in range(-300, 301, 10):
        if x0 <= gx <= x1:
            d.line([X(gx, y0)[0], 0, X(gx, y0)[0], 5 if gx % 50 else 12], fill=(255, 255, 255))
            d.text((X(gx, y0)[0] + 2, 6), str(gx), fill=(255, 255, 255))
    for gy in range(-300, 301, 10):
        if y0 <= gy <= y1:
            d.line([0, X(x0, gy)[1], 5 if gy % 50 else 12, X(x0, gy)[1]], fill=(255, 255, 255))
            d.text((8, X(x0, gy)[1] - 5), str(gy), fill=(255, 255, 255))
    for parts, cols in ((roof_parts(name, fi, th), ((255, 0, 255), (0, 255, 255))), ([('band', list(p), [True] * len(p)) for p in extra], ((255, 255, 0), (255, 255, 0)))):
        for kind, pts, paint in parts:
            for i in range(len(pts)):
                if paint[i]:
                    d.line([X(*pts[i]), X(*pts[(i + 1) % len(pts)])], fill=cols[0] if kind == 'band' else cols[1])
    foot, what = flag_measure(A)
    if foot and x0 <= foot[0] <= x1 and y0 <= foot[1] <= y1:
        px, py = X(*foot)
        d.line([px - 9, py, px + 9, py], fill=(255, 0, 0))
        d.line([px, py - 9, px, py + 9], fill=(255, 0, 0))
    im.save(out)


def owner(out, names):
    os.makedirs(out, exist_ok=True)
    for name in names:
        rows = []
        for th in theatres(name):
            rows.append([held_tile(name, th, 0, bare=True), held_tile(name, th, 0), held_tile(name, th, 1, bare=True), held_tile(name, th, 1)])
        grid_image(rows).save(os.path.join(out, '%s.png' % name.lower()))
        print(name)


def parity(log):
    """Compares the engine's "[GARRISONLOOK]" and "[GARRISONBAG]" lines of a [Benchmark] GarrisonShow run with this
    tool: the pole foot and the sandbag segments drawn, for every art frame of every garrisonable type of that
    theatre. Prints the differences and their count."""
    import re
    looks, bags = {}, {}
    for line in open(log, encoding='latin-1'):
        m = re.search(r'\[GARRISONLOOK\] type=(\S+) image=(\S+) snow=(\d) frame=(\d) flag=(\d),(-?\d+),(-?\d+) bags=(\d+)', line)
        if m:
            looks[(m.group(1).upper(), int(m.group(4)))] = (m.group(3) == '1', m.group(5) == '1', int(m.group(6)), int(m.group(7)), int(m.group(8)))
            bags.setdefault((m.group(1).upper(), int(m.group(4))), [])
        m = re.search(r'\[GARRISONBAG\] type=(\S+) frame=(\d) at=(-?\d+),(-?\d+) shape=(\d+) back=(\d)', line)
        if m:
            bags.setdefault((m.group(1).upper(), int(m.group(2))), []).append((int(m.group(3)), int(m.group(4)), int(m.group(5)), m.group(6) == '1'))
    bad = 0
    for (name, fi), (snow, shown, x, y, total) in sorted(looks.items()):
        th = 'A' if snow else 'T'
        if name not in TYPES or TYPES[name]['maxocc'] <= 0 or th not in theatres(name):
            print('%s f%d: not a type of this tool in theatre %s' % (name, fi, th))
            continue
        b = TYPES[name]
        foot = flag_foot(name, th, fi)
        mine = frame_bags(name, th, fi)
        ok = (foot is not None) == shown and (foot is None or foot == (x, y)) and mine == bags[(name, fi)] and total == len(wall_bags(name, b['fw'], b['fh']))
        bad += not ok
        if not ok:
            print('%s %s f%d DIFFERS: flag engine %s tool %s; bags engine %d tool %d of %d/%d' % (name, th, fi, (x, y) if shown else None, foot, len(bags[(name, fi)]), len(mine), total, len(wall_bags(name, b['fw'], b['fh']))))
    print('frames compared: %d, differing: %d' % (len(looks), bad))


if __name__ == '__main__':
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode == 'check':
        check(sys.argv[2].split(',') if len(sys.argv) > 2 else sorted(TYPES))
    elif mode in ('sheets', 'owner', 'held', 'review'):
        names = sys.argv[3].split(',') if len(sys.argv) > 3 else sorted(TYPES)
        {'sheets': sheets, 'owner': owner, 'held': held, 'review': review}[mode](sys.argv[2], names)
    elif mode == 'parity':
        parity(sys.argv[2])
    elif mode == 'fit':
        name, th, fi = sys.argv[2], sys.argv[3], int(sys.argv[4])
        A = Art(name, th, fi)
        for kind, pts, paint in roof_parts(name, fi, th):
            if kind == 'band':
                new = fit_outline(A, pts, paint)
                print(kind, pts, '%.2f' % band_measure(A, pts, paint)[0], '->', new, '%.2f' % band_measure(A, new, paint)[0])
    elif mode == 'view':
        name, th, fi = sys.argv[3], sys.argv[4], int(sys.argv[5])
        S = int(sys.argv[6]) if len(sys.argv) > 6 else 5
        grid_image([[overlay_tile(name, th, fi, S), held_tile(name, th, fi, 3)]]).save(sys.argv[2])
        check([name])
    elif mode == 'zoom':
        name, th, fi = sys.argv[3], sys.argv[4], int(sys.argv[5])
        box = tuple(int(v) for v in sys.argv[6].split(',')) if len(sys.argv) > 6 and sys.argv[6] != '-' else None
        extra = [eval(a) for a in sys.argv[7:]]
        zoom(sys.argv[2], name, th, fi, box, extra=extra)
    elif mode == 'box':
        name, th, fi = sys.argv[2], sys.argv[3], int(sys.argv[4])
        print(box_lifts(Art(name, th, fi), name))
