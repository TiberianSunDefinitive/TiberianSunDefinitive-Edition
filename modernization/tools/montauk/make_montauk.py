"""make_montauk -- build MNTK.VXL / MNTK.HVA, the drivable Montauk, from the shape of the NAMNTK structure sprite.

py -I make_montauk.py OUTDIR [SHEET.png]

Stock art has the Montauk only as a one-facing structure (NTMNTK.SHP). This builds the same machine as a voxel so it
can turn, pitch over to dig and surface. Grid axes: x forward, y left, z up; one grid unit is one stock voxel.
Fins and claw edges use the house ramp (16..31), as on the structure. Single section, normal set 4.
"""
import os, sys, struct, math
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(MOD, 'tools', 'voxeldemo'))
sys.path.insert(0, os.path.join(MOD, 'graphics', 'voxel_remodel', 'tools'))
import voxcore as vc  # noqa: E402
vc.ROOT = os.path.dirname(MOD)         # voxcore still names the folders from before the cleanup
vc.GFX = os.path.join(MOD, 'graphics')
vc.ENGINE = os.path.join(os.path.dirname(MOD), 'OpenTS-src', 'code')
import vxlio  # noqa: E402
import remodel as rm  # noqa: E402

XS, YS, ZS = 88, 43, 39         # on screen this is the size of the NAMNTK structure, 80 x 58 pixels at its facing
DSHP = os.path.join(MOD, 'assets', 'abandoned', 'vehicles', 'DSHP', 'DSHP.VXL')
CY = YS // 2                    # middle row: the model is symmetric about it
BODY0, BODY1, TIP = 4, 55, 85   # hull rear, collar, point of the beak

# materials
NONE, HULL, STEEL, TRACK, WHEEL, DARK, RED, LAMP, HATCH, RAMP = range(10)
BASE_LUM = {HULL: 19, STEEL: 17, TRACK: 20, WHEEL: 50, DARK: 5, HATCH: 30, RAMP: 62}


def smooth(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def build():
    """material grid and a paint grid (a factor on the shaded brightness: seams, rivets, plate tones)."""
    X, Y, Z = np.meshgrid(np.arange(XS), np.abs(np.arange(YS) - CY), np.arange(ZS), indexing='ij')
    X, Y, Z = X.astype(float), Y.astype(float), Z.astype(float)
    mat = np.zeros((XS, YS, ZS), np.uint8); paint = np.ones((XS, YS, ZS), float)

    def lay(mask, m, k=1.0):
        mat[mask] = m; paint[mask] = k

    # hull: a long loaf, highest a third from the front, falling to the rear
    t = (X - BODY0) / (BODY1 - BODY0)
    top = 24.0 + 5.0 * np.sin(np.pi * np.clip(0.18 + 0.62 * t, 0, 1))
    hw = 12.8 + 1.0 * np.sin(np.pi * np.clip(t, 0, 1)) - 1.6 * (1 - smooth(0, 0.12, t))
    z0 = 12.0
    loaf = (Y / hw) ** 2.5 + (np.maximum(Z - z0, 0) / (top - z0)) ** 2.5 <= 1
    body = (X >= BODY0) & (X <= BODY1) & (Z >= 4) & loaf
    lay(body, HULL)
    # collar, one step proud of the hull, and the dark joint the head turns in
    ring = (Y / (hw + 1.5)) ** 2.5 + (np.maximum(Z - z0, 0) / (top + 1.4 - z0)) ** 2.5 <= 1
    lay((X >= BODY1 - 3) & (X <= BODY1) & (Z >= 6) & ring, STEEL)
    joint = (Y / (hw - 1.2)) ** 2.5 + (np.maximum(Z - z0, 0) / (top - 1.5 - z0)) ** 2.5 <= 1
    lay((X > BODY1) & (X <= BODY1 + 2) & (Z >= 5) & joint, DARK)

    # head: a beak drawn down to a point
    u = np.clip((X - BODY1 - 3) / (TIP - BODY1 - 3), 0, 1)
    htop = 27.5 - 17.0 * u ** 1.7
    hbot = 13.0 - 5.0 * u ** 1.3
    hmid = hbot + 0.30 * (htop - hbot)
    hhw = 13.4 * (1 - u ** 1.9) ** 0.72 + 0.5
    up = np.where(Z >= hmid, (Z - hmid) / np.maximum(htop - hmid, 0.6), (hmid - Z) / np.maximum(hmid - hbot, 0.6))
    head = (X >= BODY1 + 3) & (X <= TIP) & ((Y / hhw) ** 2.2 + np.abs(up) ** 2.2 <= 1)
    throat = (X >= BODY1) & (X <= BODY1 + 13) & (Y <= 8) & (Z >= 5) & (Z < 14)
    lay(throat, DARK)
    lay(head, HULL)
    # eye slit either side of the beak
    lay(head & (X >= TIP - 13) & (X <= TIP - 3) & (np.abs(Z - (hmid + 1.6)) < 1.1) & (Y > hhw * 0.55), RED)

    # cheeks and jaws: a heavy block below the collar, then a curved blade in to a point
    lay((X >= BODY1 - 3) & (X <= BODY1 + 9) & (Y >= 8) & (Y <= 15) & (Z >= 2) & (Z <= 13 - 0.5 * np.maximum(X - BODY1 - 2, 0)), STEEL)
    j = np.clip((X - BODY1 - 5) / (XS - 2 - BODY1 - 5), 0, 1)
    mid = 12.5 + 5.5 * np.sin(np.pi * np.clip(j * 1.05, 0, 1) ** 0.9) - 10.5 * j ** 2.6
    wid = 3.6 * (1 - j) ** 0.62 + 0.4
    zc, zh = 5.2 - 1.2 * j, 3.6 * (1 - j) ** 0.7 + 0.5
    jaw = (X >= BODY1 + 5) & (X <= XS - 2) & ((np.abs(Y - mid) / wid) ** 2.2 + (np.abs(Z - zc) / zh) ** 2.2 <= 1)
    lay(jaw, STEEL)
    lay(jaw & (j > 0.22) & (Y < mid + 0.2) & (Z > zc - 0.6), RED)
    lay(jaw & (j > 0.93), RED)
    # lamps under the brow
    lay((np.abs(X - (BODY1 + 13)) <= 2) & (Y >= 8) & (Y <= 11) & (Z >= 11) & (Z <= 14), DARK)
    lay((np.abs(X - (BODY1 + 14)) <= 1.2) & (Y >= 9) & (Y <= 11) & (Z >= 12) & (Z <= 13), LAMP)

    # running gear: belt with lugs, recessed wheels, a ledge above
    ends = np.minimum(X - 2, BODY1 - 4 - X)
    lo = np.clip(4 - ends, 0, 3.5); hi = 8 - np.clip(3 - ends, 0, 3)
    run = (ends >= 0) & (Z >= lo) & (Z <= hi)
    lay(run & (Y >= 11) & (Y <= 18), TRACK)
    rim = run & ((Z < lo + 1) | (Z > hi - 1) | (ends < 1))
    lug = rim & (Y >= 11) & (Y <= 18) & (X % 3 == 0)
    paint[lug] = 2.3; paint[rim & ~lug & (Y >= 11)] = 0.75
    hub = (X - 6.5) % 8.0 - 4.0
    r = np.sqrt(hub ** 2 + (Z - 4.0) ** 2)
    inner = run & ~rim & (Y >= 17)
    mat[inner & (Y == 18)] = NONE                      # wheels sit one voxel inside the belt
    lay(inner & (Y == 17), DARK)
    on = (Y == 17) & (ends > 4)
    lay(inner & on & (r <= 3.2), WHEEL); paint[inner & on & (r <= 2.1)] = 0.45
    paint[inner & on & (r <= 1.0)] = 1.8
    ledge = (X >= 5) & (X <= BODY1 - 4) & (Y >= 10) & (Y <= 17) & (Z == 9)
    lay(ledge, STEEL); paint[ledge & (Y == 17)] = 1.5

    # side fins: pairs of thick swept plates, the lower one set back
    for n in range(6):
        x0 = BODY1 - 5 - n * 8.0
        for dz, back, out, k in ((0, 0.0, 19.5, 1.0), (-2, 3.0, 21.0, 0.72)):
            v = np.clip((Y - 10.5) / (out - 10.5), 0, 1)
            lead, trail = x0 - back - 4.5 * v ** 1.4, x0 - back - 5.6 - 2.6 * v
            z = 13.0 + dz + 0.8 * v
            lay((X <= lead) & (X >= trail) & (Y >= 9) & (Y <= out) & (np.abs(Z - z) <= 0.95), RED, k)

    # spine: a dark trough with seven separate blades leaning to the rear
    trough = body & (Y <= 2) & (Z >= top - 2.2) & (X < BODY1 - 4)
    lay(trough, DARK); mat[trough & (Z >= top - 1.2)] = NONE
    for n in range(7):
        x0 = BODY1 - 6 - n * 6.7
        base = 24.0 + 5.0 * math.sin(math.pi * min(1, 0.18 + 0.62 * max(0, (x0 - 3 - BODY0) / (BODY1 - BODY0))))
        v = (Z - base + 2.5) / 10.5
        blade = (v >= 0) & (v <= 1 - 0.16 * np.clip((x0 - 3.2 * v - X) / 5, 0, 1)) & (Y <= 1) & \
                (X <= x0 - 3.2 * v - 1.8 * np.clip(v - 0.72, 0, 1) / 0.28) & (X >= x0 - 3.9 - 3.4 * v)
        lay(blade, RED)

    # rear: framed double door in a recess, lit ramp, tail lamps
    lay((X >= BODY0 - 1) & (X < BODY0) & (Y <= 9) & (Z >= 4) & (Z <= 19) & ((Y >= 8) | (Z >= 18)), STEEL, 1.5)
    door = (X == BODY0) & (Y < 8) & (Z >= 5) & (Z < 18)
    mat[door] = HATCH; paint[door] = np.where((Y == 0) | (Z % 5 == 2), 0.35, np.where(Z % 5 == 1, 1.5, 1.0))[door]
    lay((X < BODY0) & (Y <= 7) & (Z >= np.floor(X / 2)) & (Z <= np.floor(X / 2) + 1), RAMP)
    paint[(mat == RAMP) & (X % 2 == 1)] = 0.55
    lay((X == BODY0 - 2) & (np.abs(Y - 8.5) <= 0.5) & (np.abs(Z - 15) <= 1), RED)

    # plates on the hull: thin dark seams, each with a lit lip behind it, set by plate rather than by voxel
    h = np.clip((Z - 4) / (top - 4), 0, 1)
    hull = (mat == HULL) & body
    for sx in (14, 26, 38):
        paint[hull & (X == sx)] *= 0.50; paint[hull & (X == sx + 1)] *= 1.25
    for sh, x_lo, x_hi in ((0.60, 4, 26), (0.66, 26, 38), (0.60, 38, 55)):
        line = hull & (np.abs(Z - np.round(4 + sh * (top - 4))) < 0.5) & (X > x_lo) & (X < x_hi) & (Y > 3)
        paint[line] *= 0.5
    beak = (mat == HULL) & head
    for sx in (67, 75):
        paint[beak & (X == sx) & (Z > hmid)] *= 0.45; paint[beak & (X == sx + 1) & (Z > hmid)] *= 1.3
    paint[beak & (Y == 0) & (X < TIP - 6)] *= 0.55
    rivets = hull & (((X - 14) % 12 == 2) | ((X - 14) % 12 == 10)) & (Z % 4 == 1) & (h < 0.9)
    paint[rivets] *= 1.45
    # vents and an access hatch low on the flank
    for vx in (18, 42):
        g = hull & (X >= vx) & (X <= vx + 4) & (Z >= 15) & (Z <= 19) & (Y > 8)
        paint[g] = np.where(Z % 2 == 0, 0.25, 1.5)[g]
    g = hull & (X >= 29) & (X <= 34) & (Z >= 15) & (Z <= 19) & (Y > 8)
    edge = g & ((X == 29) | (X == 34) | (Z == 15) | (Z == 19)); paint[edge] *= 0.45
    return mat, paint


def field_noise(scale, seed):
    """smooth noise over the hull, mirrored left to right is avoided so wear is not symmetric."""
    rng = np.random.RandomState(seed)
    return (lambda n: (n - n.mean()) / n.std())(rm.blur3(rng.rand(XS, YS, ZS).astype(np.float32), scale))


def finish(mat, paint):
    """normals from the form, then brightness from it: sheen, contact shadow, bevel light, wear; then the palette."""
    occ = mat > 0
    solid = ~rm.exterior(occ)
    sf = solid.astype(np.float32)

    def direction(sigma):
        g = -np.stack(np.gradient(rm.blur3(sf, sigma)), -1)
        return g / np.maximum(np.linalg.norm(g, axis=-1, keepdims=True), 1e-6)
    wide, tight = direction(2.2), direction(1.0)
    broad = ((mat == HULL) | (mat == STEEL))[..., None]
    nrm_v = np.where(broad, wide, tight)
    nz, nx = nrm_v[..., 2], nrm_v[..., 0]

    # how much solid lies in the half space the surface looks into: 0 open, 1 buried
    X, Y, Z = np.nonzero(occ)
    near, far = rm.blur3(sf, 1.6), rm.blur3(sf, 4.0)

    def look(field, d):
        q = [np.clip(np.round(c + nrm_v[X, Y, Z, i] * d).astype(int), 0, n - 1) for i, (c, n) in enumerate(((X, XS), (Y, YS), (Z, ZS)))]
        return field[tuple(q)]
    buried = np.zeros(occ.shape); buried[X, Y, Z] = 0.55 * look(near, 2.0) + 0.45 * look(far, 4.0)
    shade = np.clip(1.18 - 1.75 * np.maximum(buried - 0.10, 0), 0.22, 1.18)
    convex = np.clip((0.50 - rm.blur3(sf, 0.9)) / 0.22, 0, 1)       # 1 on a sharp outer edge

    lum = np.zeros(occ.shape)
    for m, v in BASE_LUM.items():
        lum[mat == m] = v
    Zg = np.arange(ZS)[None, None, :] * np.ones(occ.shape)
    lift = 0.72 + 0.5 * np.clip(Zg / 26.0, 0, 1)                     # the belly is darker than the back
    sheen = np.exp(-((nz - 0.60) / 0.15) ** 2) + 0.22 * np.clip(nz, 0, 1)                       # one broad light along the shoulder
    front = np.clip(nx, 0, 1)
    metal = (mat == HULL) | (mat == STEEL) | (mat == HATCH)
    lum = np.where(metal, lum * lift * (0.75 + 0.35 * np.clip(nz, 0, 1)) + (64 * sheen + 12 * front) * np.where(mat == STEEL, 0.45, 1.0), lum * lift)
    lum = lum * shade * paint + np.where(metal, 24 * convex, 18 * convex)
    wear = field_noise(2.2, 5); lum *= 1 + 0.07 * np.clip(wear, -2, 2) * metal

    pal = rm.PAL; allowed = rm._NONREMAP; grid = np.array(sorted(allowed)); gp = pal[grid]
    col = np.zeros(occ.shape, np.uint8)
    moss = field_noise(3.0, 11) + 0.9 * np.clip(nz, 0, 1)            # old patina on the upper plates
    soil = field_noise(1.5, 3) + 1.5 * (1 - np.clip(Zg / 9.0, 0, 1))
    L = lum[X, Y, Z]; M = mat[X, Y, Z]
    cool = np.clip((L - 60) / 80, 0, 1)[:, None]
    rgb = L[:, None] * ((1 - cool) * np.array([1.0, 1.0, 1.0]) + cool * np.array([0.97, 1.0, 1.02]))
    mo = ((moss[X, Y, Z] > 1.75) & (M == HULL))[:, None]
    rgb = np.where(mo, L[:, None] * np.array([1.12, 1.05, 0.62]), rgb)
    so = ((soil[X, Y, Z] > 1.9) & np.isin(M, (TRACK, STEEL, WHEEL)))[:, None]
    rgb = np.where(so, np.maximum(L, 34)[:, None] * np.array([1.30, 1.0, 0.66]), rgb)
    c = np.empty(len(X), np.uint8)
    for i in range(0, len(X), 4096):
        d = ((gp[None] - rgb[i:i + 4096, None]) ** 2).sum(-1); c[i:i + 4096] = grid[np.argmin(d, 1)]
    # house colour: the whole ramp, light along the upper edges, deep at the roots
    red = M == RED
    k = np.clip(0.50 * shade[X, Y, Z] * paint[X, Y, Z] + 0.16 * nz[X, Y, Z] + 0.42 * convex[X, Y, Z] - 0.04, 0, 1)
    c[red] = np.clip(np.round(30.5 - 10.5 * k[red]), 16, 31).astype(np.uint8)
    c[M == LAMP] = rm.light_index()
    col[X, Y, Z] = c

    tab = vc.normal_tables()[4].astype(np.float64)
    tab = tab / np.maximum(np.linalg.norm(tab, axis=1, keepdims=True), 1e-9)
    nrm = np.zeros(occ.shape, np.uint8); nrm[X, Y, Z] = np.argmax(nrm_v[X, Y, Z] @ tab.T, axis=1)
    inner = occ.copy()                  # keep a shell three deep: a single layer shows the far side through its steps
    for _ in range(3):
        core = inner.copy()
        for ax in range(3):
            core &= rm.shift(inner, 1, ax) & rm.shift(inner, -1, ax)
        inner = core
    return occ & ~inner, col, nrm


def main():
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    shell, col, nrm = finish(*build())
    # header, palette block and section transform are the Subterranean APC's; the turning point is the hull's middle
    src = os.path.join(MOD, 'graphics', 'voxels', 'SAPC', 'SAPC.VXL')
    mid = (BODY0 + TIP) / 2.0
    vxl, hva = os.path.join(out, 'MNTK.VXL'), os.path.join(out, 'MNTK.HVA')
    vxlio.write_vxl(vxl, src, shell, col, nrm, 4, minb=(-mid, -YS / 2.0, 0.0), maxb=(XS - mid, YS / 2.0, float(ZS)))
    open(hva, 'wb').write(open(src[:-3] + 'HVA', 'rb').read())
    m = vc.Model('MNTK', vxl=vxl, hva=hva); s = m.section(0)
    print("size", (s.xs, s.ys, s.zs), "voxels", len(s.vx), "parse mismatch", s.parse_mismatch,
          "house", int(((s.vc >= 16) & (s.vc < 32)).sum()))
    if len(sys.argv) > 2:
        sheet(m, sys.argv[2])


def picture(model, f, side, w, h):
    iso = vc.iso_view_matrix(); spin = vc.M3.identity(); spin.rotate_z(math.pi / 2.0 - f * 2.0 * math.pi)
    vpl = vc.get_vpl(); tc = vpl.scale_table(); pal = vc.house_palette(vc.load_palette(), vc.HOUSES[side])
    r = vc.render_object(model, iso * spin, 0, vpl)
    mask = r.vid >= 0; gi = np.maximum(r.vid, 0)
    code = np.minimum(r.G['code'][gi], vc.SHADE_UNITY - 1)
    rgb = np.minimum(pal[r.G['col'][gi]] * (tc[code].astype(float) / vc.SHADE_ONE)[..., None], 255)
    rgb = np.where(mask[..., None], rgb, np.array([104, 94, 74.]))
    cx, cy = 128 - int(r.center[0]), 128 - int(r.center[1]) - 10
    rgb = np.pad(rgb, ((128, 128), (128, 128), (0, 0)), constant_values=0)
    pm = np.pad(mask, 128)
    rgb[~pm] = [104, 94, 74]
    return rgb[cy + 128 - h // 2:cy + 128 + h // 2, cx + 128 - w // 2:cx + 128 + w // 2].astype(np.uint8)


def sheet(m, path):
    from PIL import Image
    sapc, ship = vc.Model('SAPC'), vc.Model('DSHP', vxl=DSHP, hva=DSHP[:-3] + 'HVA')
    W, H, Z = 136, 104, 4
    im = Image.new('RGB', (4 * (W * Z + 6), 3 * (H * Z + 6)), (20, 20, 22))
    cells = [(m, i / 8.0, 'Nod') for i in range(8)] + [(m, 0.625, 'GDI'), (sapc, 0.625, 'Nod'), (ship, 0.625, 'GDI'), (vc.Model('MCV'), 0.625, 'Nod')]
    for i, (mod, f, side) in enumerate(cells):
        tile = Image.fromarray(picture(mod, f, side, W, H)).resize((W * Z, H * Z), Image.NEAREST)
        im.paste(tile, ((i % 4) * (W * Z + 6), (i // 4) * (H * Z + 6)))
    im.save(path)


if __name__ == '__main__':
    main()
