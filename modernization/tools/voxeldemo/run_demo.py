"""run_demo -- builds every sheet, the contact sheet and the difference readout.   python -I run_demo.py [KEY ...]"""
import os, sys, json, csv
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import scene, lighting as L

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'out')
os.makedirs(OUT, exist_ok=True)
UP = 4
CROP = (60, 58, 132, 116)          # x0, y0, x1, y1 on the 192 canvas
BODY_F = 0.40                       # hull faces down-right, toward the viewer
TURRET_F = 0.62                     # turret points elsewhere (down-left / away from hull)

# key, title, side, hull, turret, barrel, turret_offset
VEHICLES = [
    ('4TNK', 'Mammoth Tank', 'GDI', '4TNK', '4TNKTUR', '4TNKBARL', 0),
    ('HVR', 'Hover MLRS', 'GDI', 'HVR', 'HVRTUR', None, -64),
    ('SONIC', 'Sonic Tank', 'GDI', 'SONIC', 'SONICTUR', None, -64),
    ('HMEC', 'Mammoth Mk II', 'GDI', 'HMEC', None, None, 0),
    ('HARV', 'Harvester', 'GDI', 'HARV', None, None, 0),
    ('APC', 'APC', 'GDI', 'APC', None, None, 0),
    ('MCV', 'MCV', 'GDI', 'MCV', None, None, 0),
    ('TTNK', 'Tick Tank', 'Nod', 'TTNK', None, None, 0),
    ('ART2', 'Artillery', 'Nod', 'ART2', None, None, 0),
    ('BGGY', 'Buggy', 'Nod', 'BGGY', None, None, 0),
    ('STNK', 'Stealth Tank', 'Nod', 'STNK', None, None, 0),
    ('BIKE', 'Attack Cycle', 'Nod', 'BIKE', None, None, 0),
]
FONT = ImageFont.load_default()


def build_base(v):
    key, title, side, hull, tur, bar, off = v
    sp = scene.Spec(key, title, side, hull, tur, bar, off)
    return scene.draw_vehicle(sp, BODY_F, TURRET_F if tur else None)


def u8(a):
    return np.clip(np.rint(a), 0, 255).astype(np.uint8)


def crop(a):
    x0, y0, x1, y1 = CROP
    return a[y0:y1, x0:x1]


def cell_img(a, label=None, bg=(24, 26, 30)):
    c = crop(a)
    im = Image.fromarray(u8(c)).resize((c.shape[1] * UP, c.shape[0] * UP), Image.NEAREST)
    return im


def compose_cell(rgb, mask, bgcol, label):
    """paste lit pixels on a flat dark background so unlit transparency is visible but neutral."""
    c = np.where(crop(mask)[..., None], crop(rgb), np.array(bgcol, float)[None, None, :])
    im = Image.fromarray(u8(c)).resize((c.shape[1] * UP, c.shape[0] * UP), Image.NEAREST)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, im.width, 12], fill=(0, 0, 0))
    d.text((3, 1), label, fill=(255, 255, 255), font=FONT)
    return im


def compute_all(bases):
    """all model outputs for all vehicles / scenes, with gC calibrated so pooled mean added light of C matches B."""
    scs = L.scenes(BODY_F)
    lit_scs = [s for s in scs if s[3]]
    B = {}
    for k, b in bases.items():
        for key, lab, amb, lights in lit_scs:
            B[(k, key)] = L.model_B(b, lights, amb)

    def added(img, b, amb):
        m = b.mask
        base = L.ambient_rgb(b, amb)
        return float((img - base)[m].sum() / 3.0), int(m.sum())

    def pooled(model, gC):
        tot = n = 0.0
        for k, b in bases.items():
            for key, lab, amb, lights in lit_scs:
                a, c = added(model(b, lights, amb, gC), b, amb)
                tot += a; n += c
        return tot / n
    tb = n = 0.0
    for k, b in bases.items():
        for key, lab, amb, lights in lit_scs:
            a, c = added(B[(k, key)], b, amb)
            tb += a; n += c
    target = tb / n
    lo, hi = 0.05, 4.0
    for _ in range(30):
        mid = 0.5 * (lo + hi)
        if pooled(L.model_C, mid) < target:
            lo = mid
        else:
            hi = mid
    gC = 0.5 * (lo + hi)
    res = dict(gC=gC, target_pooled_added=target, C_pooled=pooled(L.model_C, gC), D_pooled=pooled(L.model_D, gC))
    return scs, B, gC, res


def category(b):
    n = b.nview
    up = np.array([0.0, L.S3, 0.5])
    nu = n @ up
    cat = np.full(b.mask.shape, 3)                       # 3 front/other
    cat = np.where(n[..., 0] > 0.3, 2, cat)              # right-facing
    cat = np.where(n[..., 0] < -0.3, 1, cat)             # left-facing
    cat = np.where(nu > 0.6, 0, cat)                     # top
    return cat


CATN = ['top-facing', 'left-facing', 'right-facing', 'front/other']


def main():
    keys = sys.argv[1:]
    vs = [v for v in VEHICLES if not keys or v[0] in keys]
    bases = {}
    for v in vs:
        bases[v[0]] = build_base(v)
        b = bases[v[0]]
        print('base', v[0], b.bbox, int(b.mask.sum()), flush=True)
    scs, B, gC, cal = compute_all(bases)
    print('calibration', cal, flush=True)
    rows = []
    summary = {}
    allcells = []
    for v in vs:
        k = v[0]
        b = bases[k]
        cats = category(b)
        cells = {}
        stats = {}
        for key, lab, amb, lights in scs:
            if not lights:
                cells[key] = (L.ambient_rgb(b, amb), None, None)
                continue
            Bi = B[(k, key)]
            Ci = L.model_C(b, lights, amb, gC)
            Di = L.model_D(b, lights, amb, gC)
            cells[key] = (Bi, Ci, Di)
            m = b.mask
            for nm, X in (('C', Ci), ('D', Di)):
                d = np.abs(X - Bi)
                mean_c = d[m].mean(0)
                max_c = d[m].max(0)
                dd = d.max(-1)
                dd = np.where(m, dd, -1)
                yy, xx = np.unravel_index(np.argmax(dd), dd.shape)
                percat = [float(d.max(-1)[m & (cats == i)].mean()) if (m & (cats == i)).any() else 0.0 for i in range(4)]
                x0, y0, x1, y1 = b.bbox
                stats[(key, nm)] = dict(mean=mean_c.tolist(), max=max_c.tolist(), at=(int(xx - x0), int(yy - y0)),
                                        cat=CATN[int(cats[yy, xx])], percat=percat,
                                        addB=float((Bi - L.ambient_rgb(b, amb))[m].mean()),
                                        addX=float((X - L.ambient_rgb(b, amb))[m].mean()))
                rows.append([k, key, nm] + ['%.2f' % x for x in mean_c] + ['%.1f' % x for x in max_c] +
                            [CATN[int(cats[yy, xx])], int(xx - x0), int(yy - y0)])
        # ---------------- sheet
        cw = (CROP[2] - CROP[0]) * UP
        ch = (CROP[3] - CROP[1]) * UP
        nrow = 5
        sheet = Image.new('RGB', (cw * len(scs) + 110, ch * nrow + 20), (10, 10, 12))
        sd = ImageDraw.Draw(sheet)
        sd.text((4, 4), '%s (%s %s)  hull facing %.2f%s   gC=%.3f' % (
            v[1], v[2], v[3], BODY_F, '  turret facing %.2f' % TURRET_F if v[4] else '', gC), fill=(255, 255, 255), font=FONT)
        rl = ['B today', 'C per-pixel', 'D C+AO+spec', '|C-B| x4', '|D-B| x4']
        for r in range(nrow):
            sd.text((4, 20 + r * ch + ch // 2), rl[r], fill=(220, 220, 120), font=FONT)
        bg = (28, 30, 34)
        for ci, (key, lab, amb, lights) in enumerate(scs):
            x = 110 + ci * cw
            Bi, Ci, Di = cells[key]
            if lights is None:
                sheet.paste(compose_cell(Bi, b.mask, bg, lab), (x, 20))
                t = ImageDraw.Draw(sheet)
                t.text((x + 4, 20 + ch + 20), 'same in B, C and D', fill=(160, 160, 160), font=FONT)
                continue
            sheet.paste(compose_cell(Bi, b.mask, bg, 'B ' + lab), (x, 20))
            sheet.paste(compose_cell(Ci, b.mask, bg, 'C ' + lab), (x, 20 + ch))
            sheet.paste(compose_cell(Di, b.mask, bg, 'D ' + lab), (x, 20 + 2 * ch))
            for r, (nm, X) in enumerate((('C', Ci), ('D', Di))):
                d = np.abs(X - Bi) * 4.0
                st = stats[(key, nm)]
                lab2 = '%s-B x4 mean %.1f max %.0f' % (nm, float(np.mean(st['mean'])), float(np.max(st['max'])))
                sheet.paste(compose_cell(d, b.mask, (0, 0, 0), lab2), (x, 20 + (3 + r) * ch))
        sheet.save(os.path.join(OUT, '%s.png' % k))
        summary[k] = stats
        # contact sheet cell: night scene (warm + second light), most informative
        Bn, Cn, Dn = cells['night']
        allcells.append((v, cells['A_night'][0], Bn, Cn, Dn, b))
        print('sheet', k, flush=True)
    # ---------------- contact sheet
    cw = (CROP[2] - CROP[0]) * UP // 2 * 1
    UPA = 3
    w = (CROP[2] - CROP[0]) * UPA
    h = (CROP[3] - CROP[1]) * UPA
    sheet = Image.new('RGB', (130 + 4 * w, 20 + h * len(allcells)), (10, 10, 12))
    sd = ImageDraw.Draw(sheet)
    for i, hdr in enumerate(['A unlit (night)', 'B today', 'C per-pixel', 'D C+AO+spec']):
        sd.text((130 + i * w + 4, 4), hdr, fill=(255, 255, 255), font=FONT)
    for r, (v, A, Bn, Cn, Dn, b) in enumerate(allcells):
        sd.text((4, 20 + r * h + h // 2), '%s %s' % (v[2], v[1]), fill=(220, 220, 120), font=FONT)
        for i, X in enumerate((A, Bn, Cn, Dn)):
            c = np.where(crop(b.mask)[..., None], crop(X), np.array((28, 30, 34), float)[None, None, :])
            im = Image.fromarray(u8(c)).resize((w, h), Image.NEAREST)
            sheet.paste(im, (130 + i * w, 20 + r * h))
    sheet.save(os.path.join(OUT, '_all.png'))
    # ---------------- readout
    with open(os.path.join(OUT, 'diff_stats.csv'), 'w', newline='') as f:
        wr = csv.writer(f)
        wr.writerow(['vehicle', 'scene', 'model_vs_B', 'meanR', 'meanG', 'meanB', 'maxR', 'maxG', 'maxB', 'max_at_surface', 'x_in_bbox', 'y_in_bbox'])
        wr.writerows(rows)
    lines = ['gC (calibration for C and D) = %.4f' % gC,
             'pooled mean added light per channel, 0..255: B %.3f  C %.3f  D %.3f' % (cal['target_pooled_added'], cal['C_pooled'], cal['D_pooled']),
             '']
    lines.append('%-6s %-3s  mean|X-B| (avg over the 8 lit scenes; per-channel mean of means)  worst-scene max   worst surface   top/left/right/front mean(max-channel)' % ('veh', 'X'))
    for v in vs:
        st = summary[v[0]]
        for nm in 'CD':
            means = np.mean([np.mean(st[(s[0], nm)]['mean']) for s in scs if s[3]])
            mx = max(((max(st[(s[0], nm)]['max']), s[0]) for s in scs if s[3]))
            pc = np.mean([st[(s[0], nm)]['percat'] for s in scs if s[3]], 0)
            wh = st[(mx[1], nm)]
            addr = np.mean([st[(s[0], nm)]['addX'] / max(st[(s[0], nm)]['addB'], 1e-6) for s in scs if s[3]])
            lines.append('%-6s %-3s  mean %5.2f   max %5.1f (%s) at %s %s   add/addB %.2f   %s' % (
                v[0], nm, means, mx[0], mx[1], wh['at'], wh['cat'], addr,
                ' / '.join('%.1f' % x for x in pc)))
    open(os.path.join(OUT, 'diff_summary.txt'), 'w').write('\n'.join(lines))
    json.dump(cal, open(os.path.join(OUT, 'calibration.json'), 'w'))
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
