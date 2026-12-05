import sys, os, pickle, struct
sys.path.insert(0, 'C:/Westwood/SUN-dev/modernization/tools/graphics')
sys.path.insert(0, 'C:/Westwood/SUN-dev/modernization/tools/upscale/pilot')
sys.path.insert(0, 'C:/Westwood/SUN-dev/modernization/snapshots/pre-buildanim2/tools')
import gcommon, maplib
from mixread import tsid
_idx = None
def store():
    global _idx
    if _idx is None:
        _idx = pickle.load(open('C:/Westwood/SUN-dev/modernization/tools/mix/index.pkl', 'rb'))
    return _idx
def get(name, prefer=('EXPAND01', 'PATCH', 'TIBSUN')):
    index, st = store()
    i = tsid(name)
    if i not in index: return None
    ents = index[i]
    for p in prefer:
        for path, ln in ents:
            if path.startswith(p):
                return st[path][i]
    path, ln = ents[0]
    return st[path][i]

PAT = [4 * (r + 1) for r in range(12)] + [4 * (11 - r) for r in range(11)] + [0]
def read_tmp(d):
    """Tiles of a TMP: dicts with height, ramp, land, diamond pix/z (24 rows of 48, 0 outside), extra (x, y, w, h, pix, z)."""
    bx, by, cx, cy = struct.unpack_from('<4i', d, 0)
    offs = struct.unpack_from('<%di' % (bx * by), d, 16)
    out = []
    for o in offs:
        if o == 0:
            out.append(None); continue
        x, y, extra_ofs, z_ofs, extra_z_ofs, x_extra, y_extra, cx_extra, cy_extra, flags = struct.unpack_from('<9iI', d, o)
        height, land, slope = d[o + 40], d[o + 41], d[o + 42]
        pix = [[0] * 48 for _ in range(24)]
        zz = [[0] * 48 for _ in range(24)]
        p = o + 52
        has_z = bool(flags & 2)
        zp = o + z_ofs
        for r in range(23):
            w = 4 * (r + 1) if r < 12 else 4 * (23 - r)
            x0 = 24 - w // 2
            pix[r][x0:x0 + w] = d[p:p + w]; p += w
            if has_z:
                zz[r][x0:x0 + w] = d[zp:zp + w]; zp += w
        ex = None
        if flags & 1:
            ep = o + extra_ofs; ezp = o + extra_z_ofs
            epx = [list(d[ep + r * cx_extra: ep + (r + 1) * cx_extra]) for r in range(cy_extra)]
            ez = [list(d[ezp + r * cx_extra: ezp + (r + 1) * cx_extra]) for r in range(cy_extra)] if has_z else None
            ex = dict(x=x_extra - x, y=y_extra - y, w=cx_extra, h=cy_extra, pix=epx, z=ez)
        out.append(dict(x=x, y=y, height=height, land=land, ramp=slope, pix=pix, z=zz if has_z else None, extra=ex, flags=flags))
    return bx, by, out
