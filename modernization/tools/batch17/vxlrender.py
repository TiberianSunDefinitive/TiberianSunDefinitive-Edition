"""vxlrender.py: minimal offline voxel preview renderer (single-frame HVA, all limbs).
Isometric-ish projection, z-buffered, simple face shading. For colour previews only."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import struct, math, sys
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import png


def read_vxl(path):
    d = open(path, 'rb').read()
    nlimbs, ntail, bodysz = struct.unpack_from('<III', d, 20)
    body = 32 + 2 + 768 + nlimbs * 28
    tail = body + bodysz
    limbs = []
    for L in range(ntail):
        t = tail + L * 92
        s_start, s_end, s_data, scale = struct.unpack_from('<IIIf', d, t)
        mn = struct.unpack_from('<3f', d, t + 64)
        mx = struct.unpack_from('<3f', d, t + 76)
        xs, ys, zs, nt = struct.unpack_from('<4B', d, t + 88)
        vox = {}
        for s in range(xs * ys):
            st = struct.unpack_from('<i', d, body + s_start + s * 4)[0]
            if st == -1:
                continue
            x, y = s % xs, s // xs
            p = body + s_data + st
            z = 0
            while z < zs:
                skip = d[p]; p += 1; z += skip
                num = d[p]; p += 1
                for k in range(num):
                    vox[(x, y, z + k)] = d[p]
                    p += 2
                z += num
                p += 1
        limbs.append(dict(size=(xs, ys, zs), mn=mn, mx=mx, scale=scale, vox=vox))
    return limbs


def read_hva(path):
    d = open(path, 'rb').read()
    nf, ns = struct.unpack_from('<II', d, 16)
    off = 24 + ns * 16
    return [struct.unpack_from('<12f', d, off + s * 48) for s in range(ns)]  # frame 0


def render(vxl, hva, pal, facing_deg, scale=3, size=96, bg=(255, 0, 255)):
    limbs = read_vxl(vxl)
    mats = read_hva(hva) if hva else [None] * len(limbs)
    a = math.radians(facing_deg)
    ca, sa = math.cos(a), math.sin(a)
    W = H = size * scale
    zb = [[-1e9] * W for _ in range(H)]
    cv = [[bg] * W for _ in range(H)]
    k = 0.72 * scale
    for L, m in zip(limbs, mats):
        xs, ys, zs = L['size']
        mn, mx = L['mn'], L['mx']
        sx = (mx[0] - mn[0]) / xs; sy = (mx[1] - mn[1]) / ys; sz = (mx[2] - mn[2]) / zs
        r = max(1, int(1.45 * max(sx, sy, sz) * k + 0.999))   # splat covers the voxel spacing
        vox = L['vox']
        for (x, y, z), c in vox.items():
            px = mn[0] + (x + .5) * sx; py = mn[1] + (y + .5) * sy; pz = mn[2] + (z + .5) * sz
            if m is not None:
                px, py, pz = (m[0] * px + m[1] * py + m[2] * pz + m[3] * L['scale'],
                              m[4] * px + m[5] * py + m[6] * pz + m[7] * L['scale'],
                              m[8] * px + m[9] * py + m[10] * pz + m[11] * L['scale'])
            top = (x, y, z + 1) not in vox
            side = any(n not in vox for n in ((x + 1, y, z), (x, y + 1, z), (x - 1, y, z), (x, y - 1, z)))
            sh = 1.08 if top else (0.86 if side else 0.7)
            rx = px * ca - py * sa
            ry = px * sa + py * ca
            X = (rx - ry) * k + W / 2
            Y = (rx + ry) * 0.5 * k - pz * 0.9 * k + H * 0.62
            zz = rx + ry + pz * 1.2
            col = tuple(max(0, min(255, int(v * sh))) for v in pal[c])
            for yy in range(int(Y) - r // 2, int(Y) + r // 2 + 1):
                if not 0 <= yy < H: continue
                for xx in range(int(X) - r // 2, int(X) + r // 2 + 1):
                    if 0 <= xx < W and zz > zb[yy][xx]:
                        zb[yy][xx] = zz; cv[yy][xx] = col
    return cv


def sheet(rows_of_tiles, path, gap=4):
    out = []
    for tiles in rows_of_tiles:
        h = max(len(t) for t in tiles)
        for y in range(h):
            line = []
            for t in tiles:
                line += t[y] if y < len(t) else [(0, 0, 0)] * len(t[0])
                line += [(0, 0, 0)] * gap
            out.append(line)
        out += [None] * gap
    w = max(len(r) for r in out if r)
    img = []
    for r in out:
        r = r or [(0, 0, 0)] * w
        r = r + [(0, 0, 0)] * (w - len(r))
        b = bytearray()
        for c in r: b += bytes(c)
        img.append(b)
    png(path, w, len(img), img)
    print('wrote', path, w, len(img))
