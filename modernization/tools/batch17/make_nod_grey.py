"""Batch 17: Nod grey art, recolours of Westwood art only (no invented shapes).
  NMCV.VXL/HVA  - MCV voxel: warm tan/ochre/orange -> greys (UNITTEM 32-63, as NLPST), with
                  charcoal blotches and a few lighter patches (urban camo) laid out by a fixed
                  3D blob pattern; each voxel's grey is derived from its own colour's luminance.
  NTDPSA/NADPSA.SHP, NTDPSAMK/NADPSAMK.SHP - Nod deployed sensor array body + buildup (deploy)
                  animation, from GTDPSA/GADPSA(+MK): warm -> grey exactly as NLPST was done,
                  per theater palette (UNITTEM for T, UNITSNO for A). Shadow frames untouched.
Outputs into ./out ; previews into modernization/assets/nod_grey/."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, struct, random, shutil
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp, write_shp, load_pal, vxl_colors, png
from vxlrender import render, sheet

R = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch12\\raw\\\\')
O = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out') + '\\'
P = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\nod_grey\\\\')
os.makedirs(O, exist_ok=True); os.makedirs(P, exist_ok=True)
ut = load_pal(R + 'UNITTEM.PAL'); us = load_pal(R + 'UNITSNO.PAL')
GREYS = list(range(32, 64))


def lum(c): return 0.30 * c[0] + 0.59 * c[1] + 0.11 * c[2]
def nearest(t, pal, cands): return min(cands, key=lambda i: sum((pal[i][k] - t[k]) ** 2 for k in range(3)))
def warm(c): return c[0] > c[2] + 25 and c[0] >= c[1]


def grey_map(pal, factor=1.08):
    """NLPST rule: every warm (tan / ochre / brown / orange) index outside the remap ramp -> grey."""
    m = {}
    for i in range(1, 256):
        if 16 <= i <= 31: continue
        if warm(pal[i]):
            L = min(255, lum(pal[i]) * factor)
            m[i] = nearest((L, L, L), pal, GREYS)
    return m


# ---------------------------------------------------------------- deployed sensor array
for th, pal in (('T', ut), ('A', us)):
    m = grey_map(pal)
    for src, dst in (('G%sDPSA' % th, 'N%sDPSA' % th), ('G%sDPSAMK' % th, 'N%sDPSAMK' % th)):
        W, H, fr = read_shp(R + src + '.SHP')
        half = len(fr) // 2           # second half = shadow frames
        n = 0
        for f in fr[:half]:
            pix = bytearray(f['pix'])
            for i, v in enumerate(pix):
                if v in m: pix[i] = m[v]; n += 1
            f['pix'] = pix
        write_shp(O + dst + '.SHP', W, H, fr)
        W2, H2, fr2 = read_shp(O + dst + '.SHP')
        assert (W2, H2, len(fr2)) == (W, H, len(fr)) and all(a['pix'] == b['pix'] for a, b in zip(fr, fr2)), dst
        print(dst, W, H, len(fr), 'pixels recoloured', n)

# ---------------------------------------------------------------- NMCV voxel (urban camo)
base = grey_map(ut, 1.0)
d = bytearray(open(R + 'MCV.VXL', 'rb').read())
nlimbs, ntail, bodysz = struct.unpack_from('<III', d, 20)
body = 32 + 2 + 768 + nlimbs * 28; tail = body + bodysz
rng = random.Random(1717)
counts = {'base': 0, 'dark': 0, 'light': 0}
for Lb in range(ntail):
    t = tail + Lb * 92
    s_start, s_end, s_data = struct.unpack_from('<III', d, t)
    xs, ys, zs, nt = struct.unpack_from('<4B', d, t + 88)
    # fixed blob layout in voxel space: charcoal blotches and a few light-grey patches
    print('MCV limb voxel grid', xs, ys, zs)
    dark = [(rng.uniform(0, xs), rng.uniform(0, ys), rng.uniform(0, zs), rng.uniform(4.0, 7.0)) for _ in range(int(xs * ys / 110) + 5)]
    light = [(rng.uniform(0, xs), rng.uniform(0, ys), rng.uniform(0, zs), rng.uniform(3.0, 4.5)) for _ in range(int(xs * ys / 300) + 3)]

    def inside(blobs, x, y, z):
        for bx, by, bz, r in blobs:
            # flattened in z so patches read as paint on the hull, not as layers
            if (x - bx) ** 2 + (y - by) ** 2 + ((z - bz) * 0.6) ** 2 <= r * r:
                return True
        return False

    for s in range(xs * ys):
        st = struct.unpack_from('<i', d, body + s_start + s * 4)[0]
        if st == -1: continue
        x, y = s % xs, s // xs
        p = body + s_data + st; z = 0
        while z < zs:
            skip = d[p]; p += 1; z += skip
            num = d[p]; p += 1
            for k in range(num):
                c = d[p]
                if c in base:
                    L = lum(ut[c])
                    if inside(dark, x, y, z + k):
                        L *= 0.55; kind = 'dark'
                    elif inside(light, x, y, z + k):
                        L = min(255, L * 1.28); kind = 'light'
                    else:
                        L *= 1.0; kind = 'base'
                    d[p] = nearest((L, L, L), ut, GREYS); counts[kind] += 1
                p += 2
            z += num; p += 1
open(O + 'NMCV.VXL', 'wb').write(d)
shutil.copyfile(R + 'MCV.HVA', O + 'NMCV.HVA')
print('NMCV voxels recoloured', counts, 'of', sum(vxl_colors(R + 'MCV.VXL').values()))
left = {k: v for k, v in vxl_colors(O + 'NMCV.VXL').items() if warm(ut[k]) and not 16 <= k <= 31}
print('warm voxels left:', left)

# ---------------------------------------------------------------- previews
G = (58, 66, 50)
facings = (0, 45, 90, 135, 180, 225, 270, 315)
sheet([[render(R + 'MCV.VXL', R + 'MCV.HVA', ut, f, scale=3, size=80, bg=G) for f in facings],
       [render(O + 'NMCV.VXL', O + 'NMCV.HVA', ut, f, scale=3, size=80, bg=G) for f in facings]],
      P + 'mcv_vs_nmcv_8facings.png')
sheet([[render(R + 'MCV.VXL', R + 'MCV.HVA', ut, f, scale=6, size=64, bg=G) for f in (20, 160, 290)],
       [render(O + 'NMCV.VXL', O + 'NMCV.HVA', ut, f, scale=6, size=64, bg=G) for f in (20, 160, 290)]],
      P + 'mcv_vs_nmcv_closeup.png')
sheet([[render(R + 'LPST.VXL', R + 'LPST.HVA', ut, f, scale=3, size=80, bg=G) for f in (20, 200)] +
       [render(r'C:\Westwood\SUN\NLPST.VXL', r'C:\Westwood\SUN\NLPST.HVA', ut, f, scale=3, size=80, bg=G) for f in (20, 200)] +
       [render(O + 'NMCV.VXL', O + 'NMCV.HVA', ut, f, scale=3, size=80, bg=G) for f in (20, 200)]],
      P + 'nod_family_lpst_nlpst_nmcv.png')


def shp_tiles(path, pal, idx, scale, bg):
    W, H, fr = read_shp(path)
    out = []
    for i in idx:
        f = fr[i]
        cv = [[bg] * (W * scale) for _ in range(H * scale)]
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy * f['w'] + xx]
                if v:
                    for a in range(scale):
                        for b in range(scale):
                            cv[(f['y'] + yy) * scale + a][(f['x'] + xx) * scale + b] = pal[v]
        out.append(cv)
    return out


for th, pal, bg in (('T', ut, (58, 66, 50)), ('A', us, (150, 156, 166))):
    rows = [shp_tiles(R + 'G%sDPSA.SHP' % th, pal, (0, 1, 2), 3, bg) + shp_tiles(O + 'N%sDPSA.SHP' % th, pal, (0, 1, 2), 3, bg)]
    mk = (0, 8, 16, 22, 26, 30, 33, 35)
    rows.append(shp_tiles(R + 'G%sDPSAMK.SHP' % th, pal, mk, 2, bg))
    rows.append(shp_tiles(O + 'N%sDPSAMK.SHP' % th, pal, mk, 2, bg))
    sheet(rows, P + 'dpsa_gdi_vs_nod_%s.png' % ('temperate' if th == 'T' else 'snow'))
