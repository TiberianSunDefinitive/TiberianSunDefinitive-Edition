"""Batch 11 asset generation: recolours of existing Westwood assets (no invented art).
Outputs into ./out_assets ; copying into the game dir is done separately (with backups)."""
from tslib import *
import os, shutil, struct
R = 'raw/'; O = 'out_assets/'
os.makedirs(O, exist_ok=True)
an = load_pal(R + 'ANIM.PAL'); cam = load_pal(R + 'CAMEO.PAL'); ut = load_pal(R + 'UNITTEM.PAL')

def lum(c): return 0.30*c[0] + 0.59*c[1] + 0.11*c[2]
def nearest(target, pal, cands):
    return min(cands, key=lambda i: sum((pal[i][k]-target[k])**2 for k in range(3)))

# 1. WEEDGUY.SHP = Elite Cadre sprite (ELCAD Image=SLAV -> SLAV.SHP, E1Sequence)
shutil.copyfile(R + 'SLAV.SHP', O + 'WEEDGUY.SHP')

# 2. green liquid stream / splash from FLAMEALL / TWLT026 (ANIM.PAL)
greens = list(range(208, 228)) + list(range(240, 254))
def to_green(c):
    L = lum(c)
    return (min(255, int(L*0.55)), min(255, int(L*1.12 + 12)), min(255, int(L*0.45)))
def green_map(frames):
    m = {}
    for v in hist(frames):
        m[v] = nearest(to_green(an[v]), an, greens)
    return m
for src, dst in (('FLAMEALL', 'CHEMFLAM'), ('TWLT026', 'CHEMSPLT')):
    W, H, fr = read_shp(R + src + '.SHP')
    m = green_map(fr)
    for f in fr:
        f['pix'] = bytearray(m.get(v, v) if v else 0 for v in f['pix'])
    write_shp(O + dst + '.SHP', W, H, fr)
    W2, H2, fr2 = read_shp(O + dst + '.SHP')
    assert len(fr2) == len(fr) and all(a['pix'] == b['pix'] for a, b in zip(fr, fr2)), dst
    frames_png('chk_' + dst + '.png', W, H, fr2, an, list(range(0, len(fr2), max(1, len(fr2)//12)))[:12], scale=2)

# 3. Nod light tower cameo: gold tip (top rows) -> Nod red
W, H, fr = read_shp(R + 'SPOTICON.SHP')
f = fr[0]
reds = [i for i in range(1, 256) if cam[i][0] > cam[i][1] + 40 and cam[i][0] > cam[i][2] + 40 and abs(cam[i][1]-cam[i][2]) < 30]
changed = 0
for i, v in enumerate(f['pix']):
    x, y = i % f['w'], i // f['w']
    if y > 20 or v == 0: continue
    r, g, b = cam[v]
    if r > b + 30 and g > b + 12 and r > 70:
        L = lum((r, g, b))
        t = (min(255, int(L*1.3)), int(L*0.55), int(L*0.5))
        f['pix'][i] = nearest(t, cam, reds); changed += 1
print('NSPTICON pixels recoloured', changed)
write_shp(O + 'NSPTICON.SHP', W, H, fr)
frames_png('chk_NSPTICON.png', W, H, read_shp(O + 'NSPTICON.SHP')[2], cam, [0], scale=3)

# 4. Nod mobile sensor array voxel: warm tan/ochre -> neutral grey (UNITTEM greys 32-63)
greys = list(range(32, 64))
vm = {}
for i in range(1, 256):
    if 16 <= i <= 31: continue  # house remap ramp untouched
    r, g, b = ut[i]
    if r > b + 25 and r >= g:   # warm (tan / ochre / brown)
        L = lum(ut[i]) * 1.08
        vm[i] = nearest((L, L, L), ut, greys)
d = bytearray(open(R + 'LPST.VXL', 'rb').read())
nlimbs, ntail, bodysz = struct.unpack_from('<III', d, 20)
body = 32 + 2 + 768 + nlimbs*28; tail = body + bodysz
n = 0
for Lb in range(ntail):
    t = tail + Lb*92
    s_start, s_end, s_data = struct.unpack_from('<III', d, t)
    xs, ys, zs, nt = struct.unpack_from('<4B', d, t + 88)
    for s in range(xs*ys):
        st = struct.unpack_from('<i', d, body + s_start + s*4)[0]
        if st == -1: continue
        p = body + s_data + st; z = 0
        while z < zs:
            skip = d[p]; p += 1; z += skip
            num = d[p]; p += 1
            for k in range(num):
                if d[p] in vm: d[p] = vm[d[p]]; n += 1
                p += 2
            z += num; p += 1
open(O + 'NLPST.VXL', 'wb').write(d)
shutil.copyfile(R + 'LPST.HVA', O + 'NLPST.HVA')
print('NLPST voxels recoloured', n, 'of', sum(vxl_colors(R + 'LPST.VXL').values()))
print('after:', sorted(vxl_colors(O + 'NLPST.VXL').items(), key=lambda kv: -kv[1])[:12])
