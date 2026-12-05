# Generates code/vehiclelamps_data.h: where each lit unit type's headlamp is, found in its art.
# Voxels: lamp voxels (white 32-34 or pale yellow 176-180 in the voxel palette) in the front quarter
# of the body (or turret), placed by the section bounds and HVA frame 0. SHP walkers: lamp pixels
# (a per-type palette index set) per facing, solved for one point (forward, side, height) by least
# squares through the isometric projection. Types with no lamp found get a height from their bounds.
# Usage: py -I scan_lamps.py <graphics dir> <vehiclelights_data.h> <out header> [art.ini ...]
import os, re, struct, sys

gfx, defs_path, out = sys.argv[1], sys.argv[2], sys.argv[3]
arts = sys.argv[4:]

LPV = 256.0 / 33.94            # Leptons per voxel model unit (one unit is one view pixel across).
ISO_X, ISO_Y = 24.0 / 256.0, 12.0 / 256.0
ZPIX = 0.866025 * 48.0 / (256.0 * 2 ** 0.5)   # Screen pixels per lepton of height (Tactical::Z_Lepton_To_Pixel).
VOX_LAMP = {32, 33, 34} | set(range(176, 181))
DEFAULT_SHARE = 0.6            # No lamp found: this share of the model's top height.
HULL_OVER = 24.0               # ... unless that stands this far above the body where the lamp is (Nod Artillery: the gun lies over a low hull).

# SHP walkers: art image, lamp palette indices (UNITTEM.PAL), body walk frames (start, per facing),
# turret frames (start; 32 facings, frame = start + (dir32 + 4) % 32).
# Titan: two white lamps on the front of its turret (torso), seen in the front 9 turret facings.
# Wolverine: no lamp is drawn; the orange highlight (185-189) on its head stands for one ('up' drops
# the same colour on its feet).
SHP = {
    'SMECH': dict(image='SMECH', lamp=set(range(185, 190)), body=(0, 12), up=8),
    'MMCH': dict(image='MMCH', lamp={34, 35, 36, 38, 40, 41, 42, 43, 64, 65, 66}, turret=120, body=(0, 15), pair=True),
    'JUGG': dict(image='JUGGER', lamp=set(), body=(0, 15)),
    'REAPER': dict(image='REAPER', lamp=set(), body=(8, 12)),
    'DEFENDER': dict(image='DEFENDER', lamp={178, 181, 182, 183, 186}, body=(8, 8)),
}
INFANTRY_SHARE = 0.85          # Infantry helmet lamp: this share of the standing sprite's height.

art = {}
for path in arts:
    cur = None
    for line in open(path, encoding='latin-1'):
        line = line.split(';')[0].strip()
        m = re.match(r'\[(.+?)\]', line)
        if m:
            cur = m.group(1).upper(); art.setdefault(cur, {}); continue
        if cur and '=' in line:
            k, v = [s.strip() for s in line.split('=', 1)]
            art[cur][k] = v


def vxl(path):
    d = open(path, 'rb').read()
    if d[:15] != b'Voxel Animation':
        return None
    nl = struct.unpack_from('<I', d, 20)[0]
    bsize = struct.unpack_from('<I', d, 28)[0]
    body = 802 + 28 * nl
    secs = []
    for i in range(nl):
        name = d[802 + 28 * i:802 + 28 * i + 16].split(b'\0')[0].decode('latin-1').strip()
        o = body + bsize + 92 * i
        ss, se, sd = struct.unpack_from('<3I', d, o)
        det = struct.unpack_from('<f', d, o + 12)[0]
        mn = struct.unpack_from('<3f', d, o + 64)
        mx = struct.unpack_from('<3f', d, o + 76)
        xs, ys, zs = struct.unpack_from('<3B', d, o + 88)
        vs = []
        for y in range(ys):
            for x in range(xs):
                st = struct.unpack_from('<i', d, body + ss + 4 * (x + y * xs))[0]
                if st == -1:
                    continue
                p = body + sd + st
                z = 0
                while z < zs:
                    z += d[p]; n = d[p + 1]; p += 2
                    for _ in range(n):
                        vs.append((x, y, z, d[p])); p += 2; z += 1
                    p += 1
        secs.append(dict(name=name, det=det, mn=mn, mx=mx, size=(xs, ys, zs), vox=vs))
    return secs


def hva(path, count):
    if not os.path.exists(path):
        return [None] * count
    d = open(path, 'rb').read()
    nf, ns = struct.unpack_from('<2I', d, 16)
    base = 24 + 16 * ns
    return [struct.unpack_from('<12f', d, base + 48 * i) for i in range(min(ns, count))] + [None] * max(0, count - ns)


def model_points(image):
    """Every voxel of the model as (x, y, z, colour) in leptons, x forward, y left, z up."""
    p = os.path.join(gfx, 'voxels', image, image + '.VXL')
    if not os.path.exists(p):
        return None
    secs = vxl(p)
    if not secs:
        return None
    mats = hva(p[:-4] + '.HVA', len(secs))
    pts = []
    for sec, m in zip(secs, mats):
        xs, ys, zs = sec['size']
        sc = [(sec['mx'][a] - sec['mn'][a]) / max(1, (xs, ys, zs)[a]) for a in range(3)]
        for (x, y, z, c) in sec['vox']:
            v = [sec['mn'][0] + (x + 0.5) * sc[0], sec['mn'][1] + (y + 0.5) * sc[1], sec['mn'][2] + (z + 0.5) * sc[2]]
            if m is not None:
                v = [m[r * 4] * v[0] + m[r * 4 + 1] * v[1] + m[r * 4 + 2] * v[2] + m[r * 4 + 3] * sec['det'] for r in range(3)]
            pts.append((v[0] * LPV, v[1] * LPV, v[2] * LPV, c))
    return pts


def lamps_in(pts):
    xs = [p[0] for p in pts]
    lo, hi = min(xs), max(xs)
    lit = [p for p in pts if p[3] in VOX_LAMP and p[0] >= lo + 0.75 * (hi - lo)]
    return lit if len(lit) >= 2 else []


def place(lit):
    fwd = sum(p[0] for p in lit) / len(lit)
    hgt = sum(p[2] for p in lit) / len(lit)
    left = [p for p in lit if p[1] > 8.0]
    right = [p for p in lit if p[1] < -8.0]
    if left and right:
        half = (sum(p[1] for p in left) / len(left) - sum(p[1] for p in right) / len(right)) * 0.5
        return fwd, half, hgt, True
    side = -sum(p[1] for p in lit) / len(lit)      # Positive: right of the facing.
    return fwd, side, hgt, False


def shp(image):
    p = os.path.join(gfx, 'units', image, image + '.SHP', image + '.SHP.SHP')
    if not os.path.exists(p):
        p = os.path.join(gfx, 'infantry', image, image + '.SHP', image + '.SHP.SHP')
    if not os.path.exists(p):
        return None
    d = open(p, 'rb').read()
    _, W, H, n = struct.unpack_from('<4H', d, 0)
    frames = []
    for i in range(n):
        x, y, w, h, flags = struct.unpack_from('<4HI', d, 8 + 24 * i)
        off = struct.unpack_from('<I', d, 8 + 24 * i + 20)[0]
        px = {}
        if w and h and off:
            q = off
            comp = flags & 3
            for row in range(h):
                if comp in (2, 3):
                    ln = struct.unpack_from('<H', d, q)[0]
                    end = q + ln; q += 2; col = 0
                    while q < end and col < w:
                        b = d[q]; q += 1
                        if comp == 3 and b == 0:
                            col += d[q]; q += 1
                        else:
                            if b:
                                px[(x + col - W / 2.0 + 0.5, y + row - H / 2.0 + 0.5)] = b
                            col += 1
                    q = end
                else:
                    for col in range(w):
                        b = d[q]; q += 1
                        if b:
                            px[(x + col - W / 2.0 + 0.5, y + row - H / 2.0 + 0.5)] = b
        frames.append(px)
    return frames


def facing_axes(facing):
    import math
    a = (facing - 16383) * -(2.0 * math.pi / 65534.0)
    fwd = (math.cos(a), -math.sin(a))
    r = (facing + 0x3FFF - 16383) * -(2.0 * math.pi / 65534.0)
    right = (math.cos(r), -math.sin(r))
    return fwd, right


def solve(obs):
    """obs: (facing, sx, sy, weight). Least squares for forward, side (right), height."""
    A = [[0.0] * 3 for _ in range(3)]
    b = [0.0] * 3
    for facing, sx, sy, w in obs:
        (fx, fy), (rx, ry) = facing_axes(facing)
        rows = [([ISO_X * (fx - fy), ISO_X * (rx - ry), 0.0], sx), ([ISO_Y * (fx + fy), ISO_Y * (rx + ry), -ZPIX], sy)]
        for coef, val in rows:
            for i in range(3):
                b[i] += w * coef[i] * val
                for j in range(3):
                    A[i][j] += w * coef[i] * coef[j]
    for i in range(3):
        A[i][i] += 1e-6
    # Gaussian elimination.
    M = [A[i] + [b[i]] for i in range(3)]
    for c in range(3):
        piv = max(range(c, 3), key=lambda r: abs(M[r][c]))
        M[c], M[piv] = M[piv], M[c]
        for r in range(3):
            if r != c:
                f = M[r][c] / M[c][c]
                M[r] = [M[r][k] - f * M[c][k] for k in range(4)]
    return [M[i][3] / M[i][i] for i in range(3)]


def project(facing, f, s, h):
    (fx, fy), (rx, ry) = facing_axes(facing)
    x, y = f * fx + s * rx, f * fy + s * ry
    return ISO_X * (x - y), ISO_Y * (x + y) - ZPIX * h


def solve_pair(pix):
    """pix: (facing, sx, sy) per lamp pixel. Grid fit of two lamps at (forward, +-half, height)."""
    def err(f, half, h):
        e = 0.0
        for facing, sx, sy in pix:
            ax, ay = project(facing, f, -half, h)
            bx, by = project(facing, f, half, h)
            e += min((sx - ax) ** 2 + (sy - ay) ** 2, (sx - bx) ** 2 + (sy - by) ** 2)
        return e
    best = min((err(f, half, h), f, half, h) for f in range(-160, 161, 8) for half in range(0, 97, 8) for h in range(0, 321, 8))
    _, f0, s0, h0 = best
    best = min((err(f, half, h), f, half, h) for f in range(f0 - 8, f0 + 9) for half in range(max(0, s0 - 8), s0 + 9) for h in range(h0 - 8, h0 + 9))
    return best[1], best[2], best[3]


def shp_lamp(cfg):
    frames = shp(cfg['image'])
    if frames is None:
        return None
    start, walk = cfg['body']
    tops = [min(y for (_, y) in frames[start + k * walk]) for k in range(8) if frames[start + k * walk]]
    top_h = -min(tops) / ZPIX if tops else 160.0
    obs = []
    up = -cfg.get('up', -1000)
    if cfg.get('pair'):
        pix = []
        for t in range(32):
            pts = [(x, y) for (x, y), c in frames[cfg['turret'] + t].items() if c in cfg['lamp']]
            pix += [(((t - 4) % 32) * 2048, x, y) for (x, y) in pts]
            obs += [t] if pts else []
        if len(obs) >= 2:
            f, s, h = solve_pair(pix)
            return f, s, h, True, True, len(obs), True
        return 0.0, 0.0, DEFAULT_SHARE * top_h, False, False, 0, False
    if 'turret' in cfg:
        for t in range(32):
            pts = [(x, y) for (x, y), c in frames[cfg['turret'] + t].items() if c in cfg['lamp']]
            if pts:
                obs.append((((t - 4) % 32) * 2048, sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts), len(pts)))
    else:
        for k in range(8):
            pts = []
            for s in range(walk):
                pts += [(x, y) for (x, y), c in frames[start + k * walk + s].items() if c in cfg['lamp'] and y < up]
            if pts:
                obs.append((((k - 1) % 8) * 8192, sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts), len(pts)))
    if len(obs) >= 2:
        f, s, h = solve(obs)
        return f, s, h, 'turret' in cfg, True, len(obs), False
    return 0.0, 0.0, DEFAULT_SHARE * top_h, False, False, 0, False


rows = []
for line in open(defs_path):
    m = re.match(r'\s*\{ "([^"]+)", (-?\d+), (-?\d+), .*?, (\d+) \},\s*// (\S+)', line)
    if not m:
        continue
    name, head_fwd, head_half, flags, image = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), m.group(5)
    if flags & (1 | 16):
        continue
    if name in SHP:
        r = shp_lamp(SHP[name])
        if r is None:
            continue
        f, s, h, tur, found, n, pair = r
        rows.append((name, f if found else head_fwd, s, h, tur, found, pair, 0, 'shp %s, %d facings' % (SHP[name]['image'], n) if found else 'shp bounds'))
        continue
    if image == 'infantry':
        frames = shp(name)
        if frames:
            tops = [min(y for (_, y) in frames[k]) for k in range(8) if frames[k]]
            h = -min(tops) / ZPIX * INFANTRY_SHARE
        else:
            h = 70.0
        rows.append((name, head_fwd, 0.0, h, False, False, False, 0, 'infantry sprite height'))
        continue
    pts = model_points(image)
    if not pts:
        rows.append((name, head_fwd, head_half, 90.0, False, False, head_half > 0, 0, 'no art, old height'))
        continue
    lit = lamps_in(pts)
    tur = False
    pivot = 0
    if not lit:
        tpts = model_points(image + 'TUR')
        if tpts:
            tl = lamps_in(tpts)
            if tl:
                lit, tur = tl, True
                pivot = int(art.get(image, {}).get('TurretOffset', '0'))
    if lit and place(lit)[2] < 10.0:
        lit = []        # Below the hull's floor (JEEP's two-section model): not a lamp.
    if lit:
        f, s, h, pair = place(lit)
        rows.append((name, f, s, h, tur, True, pair, pivot, '%d lamp voxels%s' % (len(lit), ' on turret' if tur else '')))
    else:
        top = max(p[2] for p in pts)
        h = DEFAULT_SHARE * top
        near = [p[2] for p in pts if head_fwd - 40.0 <= p[0] <= head_fwd + 16.0 and abs(abs(p[1]) - head_half) <= 20.0]
        if near and h > max(near) + HULL_OVER:
            rows.append((name, head_fwd, head_half, max(near), False, False, head_half > 0, 0, 'voxel bounds, hull top at the lamp'))
        else:
            rows.append((name, head_fwd, head_half, h, False, False, head_half > 0, 0, 'voxel bounds'))

with open(out, 'w', newline='\n') as fo:
    fo.write('// Generated by modernization/tools/lightscan/scan_lamps.py (lamp voxels and lamp pixels in the art).\n')
    fo.write('// Leptons from the object centre: forward along its facing, side to its right (a pair: half the\n')
    fo.write('// spacing), height above the ground. Do not edit by hand; rerun the script.\n#pragma once\n\n')
    fo.write('enum { VLAMP_FOUND = 1, VLAMP_TURRET = 2, VLAMP_PAIR = 4 };\n\n')
    fo.write('struct VehicleLampDef\n{\n\tchar const * Name;\n\tshort Fwd, Side, Height, Pivot;\n\tunsigned char Flags;\n};\n\n')
    fo.write('static VehicleLampDef const VehicleLampDefs[] = {\n')
    for (name, f, s, h, tur, found, pair, pivot, src) in rows:
        fl = (1 if found else 0) | (2 if tur else 0) | (4 if pair else 0)
        fo.write('\t{ "%s", %d, %d, %d, %d, %d },\t// %s\n' % (name, round(f), round(s), round(h), pivot, fl, src))
    fo.write('};\n')
for r in rows:
    print('%-10s fwd %5d side %5d height %5d turret %-5s found %-5s pair %-5s %s' % (r[0], round(r[1]), round(r[2]), round(r[3]), r[4], r[5], r[6], r[8]))
