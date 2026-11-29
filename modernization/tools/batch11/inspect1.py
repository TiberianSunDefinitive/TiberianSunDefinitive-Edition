from tslib import *
R = 'raw/'
ut = load_pal(R + 'UNITTEM.PAL'); cam = load_pal(R + 'CAMEO.PAL'); an = load_pal(R + 'ANIM.PAL')
c = vxl_colors(R + 'LPST.VXL')
tot = sum(c.values())
print('LPST voxels', tot, 'remap(16-31):', sum(v for k, v in c.items() if 16 <= k <= 31))
print(sorted(c.items(), key=lambda kv: -kv[1])[:30])
print('unittem 16-31', ut[16:32])
for n in ('LPSTICON', 'SPOTICON', 'SBAGICON', 'WEATICON'):
    W, H, fr = read_shp(R + n + '.SHP')
    frames_png('out_' + n + '.png', W, H, fr, cam, [0], scale=3)
    print(n, W, H, len(fr), fr[0]['flags'], sorted(hist(fr).items(), key=lambda kv: -kv[1])[:12])
W, H, fr = read_shp(R + 'FLAMEALL.SHP')
print('FLAMEALL', W, H, len(fr), set(f['flags'] for f in fr))
h = hist(fr); print(sorted(h.items(), key=lambda kv: -kv[1])[:40])
frames_png('out_FLAMEALL.png', W, H, fr, an, list(range(0, min(len(fr), 20))), scale=2)
for n in ('SLAV', 'E2'):
    W, H, fr = read_shp(R + n + '.SHP')
    print(n, W, H, len(fr))
    frames_png('out_' + n + '.png', W, H, fr, ut, [0, 1, 2, 3, 8, 16, 24], scale=3)
W, H, fr = read_shp(R + 'GASAND.SHP'); print('GASAND', W, H, len(fr))
print('anim pal greens:', [(i, an[i]) for i in range(256) if an[i][1] > an[i][0] + 40 and an[i][1] > an[i][2] + 20])
