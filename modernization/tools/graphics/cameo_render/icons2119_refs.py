"""icons2119_refs -- in-game reference pictures for the selection icons of wave 2100 lane icons-2119.

For every icon of the plan (icons2119_plan.py) it writes, into graphics/_cameo_study/hd/full/_inputs/icons2119/:
  <STEM>_sprite.png   the game's own art at 4x, hard pixels, on flat mid grey: buildings with every layer the game
                      draws over them (bib, active and idle animations, frame 0), temperate art left and snow art right
                      when they differ; infantry the eight standing facings; voxel vehicles a voxel render; SHP units
                      their first frames.
  <STEM>_layout.png   512x384 layout guide: the main view placed on the faction backdrop at cameo framing and blurred on
                      purpose (the run 10 convention for icons that have no original cameo).
Reads the archives through tools/mix/index.pkl plus the loose and project files. No generative step.

    py -I icons2119_refs.py [STEM ...]
"""
import json
import math
import os
import pickle
import sys

import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2119_inventory as inv  # noqa: E402
import icons2119_plan as plan  # noqa: E402

MOD = inv.MOD
sys.path.insert(0, MOD + '/tools/graphics')
sys.path.insert(0, MOD + '/snapshots/pre-buildanim2/tools')
import gcommon as gc  # noqa: E402
from mixread import tsid  # noqa: E402

OUT = MOD + '/graphics/_cameo_study/hd/full/_inputs/icons2119'
BG = MOD + '/graphics/_cameo_study/hd/full/_inputs'
PALDIR = MOD + '/graphics/palettes'
GREY = (96, 96, 100)
# Container preference when a file is in several archives: project and patch first, then expansion, then base.
PREF = ['PATCH.MIX', 'EXPAND01.MIX', 'E01SC', 'SIDECD', 'TIBSUN.MIX']

_INDEX = None

# SHP units drawn with the exact remap of the house that owns them in play. Visceroids are created for the Neutral house
# (infantry.cpp, death in Tiberium) and rules [Neutral] Color=Grey -> [Colors] Grey=0,0,190. Their art is the unit
# palette's grey remap ramp plus its orange-brown ramp (182..191); the green in play is the shader goo glow (spritefx GOO).
EXACT_SCHEME = {'VISSMLICON': (0, 0, 190), 'VISLRGICON': (0, 0, 190)}


def index():
    global _INDEX
    if _INDEX is None:
        _INDEX = pickle.load(open(MOD + '/tools/mix/index.pkl', 'rb'))
    return _INDEX


TEMPERATE_MIX = 'BCCC4D97'
SNOW_MIX = '0F5D1D99'


def theater_of(name):
    """'T' or 'A' when the file is only in that theater's archive, '' when it is shared or loose."""
    idx, _ = index()
    hits = idx.get(tsid(name.upper()), [])
    t = any(TEMPERATE_MIX in c for c, _ in hits)
    a = any(SNOW_MIX in c for c, _ in hits)
    other = any(TEMPERATE_MIX not in c and SNOW_MIX not in c for c, _ in hits)
    if other or (t and a) or not hits:
        return ''
    return 'T' if t else 'A'


def get_file(name):
    name = name.upper()
    for d in (inv.GAME, inv.GSRC + '/PCACHE', inv.GSRC + '/SUNFIRST'):
        for n in os.listdir(d):
            if n.upper() == name:
                return open(d + '/' + n, 'rb').read()
    idx, store = index()
    hits = idx.get(tsid(name))
    if not hits:
        return None

    def rank(c):
        cu = c[0].upper()
        for i, p in enumerate(PREF):
            if cu.startswith(p):
                return i
        return len(PREF)
    for c, _ in sorted(hits, key=rank):
        d = store.get(c, {}).get(tsid(name))
        if d:
            return d
    return None


def palette(name):
    p = np.array(gc.pal_from_bytes(open(PALDIR + '/' + name, 'rb').read()), np.uint8)
    return p


def neutral_remap(pal, hsv=None):
    """entries 16..31 (house colour) -> a grey ramp, the Neutral/Civilian house."""
    p = pal.copy()
    for i in range(16):
        v = int(round(235 - i * 13))
        p[16 + i] = (v, v, v + 4 if v < 251 else v)
    return p


def shp_frames(name, theater='T'):
    d = get_file(name + '.SHP')
    if d is None:
        # Some buildings (the Scrin ship) keep their art under the theater's extension.
        d = get_file(name + ('.TEM' if theater == 'T' else '.SNO'))
    if d is None:
        return None
    try:
        W, H, fr = gc.read_shp(d)
    except Exception:
        return None
    return W, H, fr


def frame_rgba(W, H, f, pal):
    """frame on its full canvas as RGBA uint8 (canvas W x H)."""
    out = np.zeros((H, W, 4), np.uint8)
    w, h = f['w'], f['h']
    if not (w and h):
        return out
    pix = np.frombuffer(bytes(f['pix']), np.uint8).reshape(h, w)
    rgb = pal[pix]
    a = (pix != 0).astype(np.uint8) * 255
    x, y = f['x'], f['y']
    x1, y1 = min(W, x + w), min(H, y + h)
    out[y:y1, x:x1, :3] = rgb[:y1 - y, :x1 - x]
    out[y:y1, x:x1, 3] = a[:y1 - y, :x1 - x]
    return out


def over(dst, src):
    a = src[..., 3:4].astype(np.float32) / 255.0
    dst[..., :3] = (src[..., :3] * a + dst[..., :3] * (1 - a)).astype(np.uint8)
    dst[..., 3] = np.maximum(dst[..., 3], src[..., 3])
    return dst


def theater_name(name, theater):
    """NewTheater art: the second letter names the theater (T temperate, A snow)."""
    if len(name) >= 2:
        alt = name[0] + theater + name[2:]
        if get_file(alt + '.SHP') is not None:
            return alt
    return name


def building_layers(image, art, theater):
    """[(shp name, frame, role)] in draw order: bib, building, animations."""
    sec = art.get(image.upper(), {})
    newth = sec.get('NewTheater', '')[:1].lower() in inv.YES
    main = sec.get('Image', image).upper()

    def nm(n):
        return theater_name(n, theater) if newth else n
    layers = []
    bib = sec.get('BibShape')
    if bib:
        layers.append((nm(bib.upper()), 0, 'bib'))
    layers.append((nm(main), 0, 'main'))
    for key in ('ActiveAnim', 'ActiveAnimTwo', 'ActiveAnimThree', 'ActiveAnimFour', 'IdleAnim', 'SuperAnim', 'SpecialAnim'):
        an = sec.get(key)
        if not an:
            continue
        asec = art.get(an.upper(), {})
        aimg = asec.get('Image', an).upper()
        anew = asec.get('NewTheater', '')[:1].lower() in inv.YES
        layers.append((theater_name(aimg, theater) if (anew or newth) else aimg, 0, key))
    return layers


def compose_building(image, art, theater, pal):
    layers = building_layers(image, art, theater)
    canv = None
    used = []
    main_found = False
    for name, fi, role in layers:
        th = theater_of(name + '.SHP')
        if th and th != theater:
            continue
        got = shp_frames(name, theater)
        if got is None:
            continue
        W, H, fr = got
        if fi >= len(fr):
            continue
        im = frame_rgba(W, H, fr[fi], pal)
        if canv is None:
            CW, CH = max(W, 1), max(H, 1)
            canv = np.zeros((CH, CW, 4), np.uint8)
        # SHPs are drawn centred on the object, so canvases of different size are aligned by their centres.
        CH, CW = canv.shape[:2]
        if W > CW or H > CH:
            big = np.zeros((max(H, CH), max(W, CW), 4), np.uint8)
            oy, ox = (big.shape[0] - CH) // 2, (big.shape[1] - CW) // 2
            big[oy:oy + CH, ox:ox + CW] = canv
            canv = big
            CH, CW = canv.shape[:2]
        oy, ox = (CH - H) // 2, (CW - W) // 2
        sub = canv[oy:oy + H, ox:ox + W]
        canv[oy:oy + H, ox:ox + W] = over(sub, im)
        used.append(name)
        main_found = main_found or role == 'main'
    if not main_found:
        return None, used
    return canv, used


def crop(rgba, pad=2):
    ys, xs = np.nonzero(rgba[..., 3] > 0)
    if len(xs) == 0:
        return rgba
    return rgba[max(0, ys.min() - pad):ys.max() + 1 + pad, max(0, xs.min() - pad):xs.max() + 1 + pad]


def on_grey(rgba, scale=4):
    h, w = rgba.shape[:2]
    im = Image.fromarray(rgba, 'RGBA').resize((w * scale, h * scale), Image.NEAREST)
    bg = Image.new('RGBA', im.size, GREY + (255,))
    return Image.alpha_composite(bg, im).convert('RGB')


def hstack(ims, gap=24):
    ims = [i for i in ims if i is not None]
    W = sum(i.width for i in ims) + gap * (len(ims) - 1)
    H = max(i.height for i in ims)
    out = Image.new('RGB', (W, H), GREY)
    x = 0
    for i in ims:
        out.paste(i, (x, (H - i.height) // 2))
        x += i.width + gap
    return out


def layout(rgba, backdrop, fill_w=0.92, fill_h=0.84, base=0.93, blur=6):
    """512x384: the sprite on the backdrop, framed like a structure cameo, blurred so only layout and colour carry."""
    bg = Image.open(BG + '/' + backdrop + '.png').convert('RGB')
    W, H = bg.size
    sub = crop(rgba, 0)
    h, w = sub.shape[:2]
    f = min(fill_w * W / w, fill_h * H / h)
    im = Image.fromarray(sub, 'RGBA').resize((max(1, int(w * f)), max(1, int(h * f))), Image.BILINEAR)
    x = int((W - im.width) / 2)
    y = int(base * H - im.height)
    layer = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    layer.paste(im, (x, y))
    out = Image.alpha_composite(bg.convert('RGBA'), layer).convert('RGB')
    return out.filter(ImageFilter.GaussianBlur(blur))


def _layer_names(path, vxl):
    """section names of a .VXL (layer headers) or a .HVA (name table), in file order."""
    import struct
    d = open(path, 'rb').read()
    if vxl:
        pal_count, nlay = struct.unpack_from('<II', d, 16)
        base = 32 + 770 * pal_count
        return [d[base + 28 * i:base + 28 * i + 16].split(b'\0')[0].decode('latin1').upper() for i in range(nlay)]
    _, lcount = struct.unpack_from('<II', d, 16)
    return [d[24 + 16 * i:40 + 16 * i].split(b'\0')[0].decode('latin1').upper() for i in range(lcount)]


def fit_hva(vr, name):
    """When a .HVA names fewer sections than its .VXL has (JEEP.VXL: GUN01 + BODY, JEEP.HVA: BODY only), match the
    matrices to the voxel layers by section name and return the voxel layers that have no matrix, to be skipped
    (JEEP's GUN01 duplicates the JEEPTUR model, which is drawn as its own part). Returns () when the files agree."""
    model = vr.get_model(name)
    if model.mats and len(model.mats[0]) >= model.layer_count:
        return ()
    folder = vr.vc.GFX + '\\voxels\\' + name + '\\' + name
    vnames, hnames = _layer_names(folder + '.VXL', True), _layer_names(folder + '.HVA', False)
    skip = tuple(i for i, n in enumerate(vnames) if n not in hnames)
    model.mats = [[row[hnames.index(n)] if n in hnames else row[0] for n in vnames] for row in model.mats]
    return skip


def render_voxel(image, hsv):
    import vox_render as vr
    # voxcore still names the pre-cleanup folders; point it at the moved graphics and the engine sources (read only).
    vr.vc.GFX = (MOD + '/graphics').replace('/', '\\')
    vr.vc.ENGINE = (inv.DEV + '/OpenTS-src/code').replace('/', '\\')
    parts = [vr.Part(image, skip_layers=fit_hva(vr, image))]
    for extra in ('TUR', 'BARL'):
        if os.path.isdir(inv.GFX + '/voxels/' + image + extra):
            parts.append(vr.Part(image + extra, skip_layers=fit_hva(vr, image + extra)))
    try:
        img, meta = vr.render(parts, house_hsv=hsv, size=(512, 384), ground_shadow=False)
    except (IndexError, KeyError, ValueError, OSError):
        img, meta = vr.render(parts[:1], house_hsv=hsv, size=(512, 384), ground_shadow=False)
    a = np.asarray(meta['alpha'], np.float32)
    if a.max() <= 1.0:
        a = a * 255.0
    return np.concatenate([np.asarray(img)[..., :3], np.clip(a, 0, 255).astype(np.uint8)[..., None]], 2)


def make(entry, art, pals):
    stem = entry['stem']
    kind = entry['kind']
    image = entry['image']
    hsv = entry.get('hsv')
    terrain = art.get(image.upper(), {}).get('TerrainPalette', '')[:1].lower() in inv.YES
    if terrain:
        pal_t, pal_s = pals['ISOTEM'], pals['ISOSNO']
    else:
        pal_t = pals['UNITTEM'] if not hsv else pals['UNITTEM_HOUSE'][entry['backdrop']]
        pal_s = pals['UNITSNO'] if not hsv else pals['UNITSNO_HOUSE'][entry['backdrop']]
    info = {'stem': stem, 'image': image}
    if kind == 'building':
        t, used_t = compose_building(image, art, 'T', pal_t)
        s, used_s = compose_building(image, art, 'A', pal_s)
        info['layers_temperate'] = used_t
        info['layers_snow'] = used_s
        if t is None and s is None:
            return dict(info, error='no art found')
        main = t if t is not None else s
        views = [on_grey(crop(main))]
        if s is not None and t is not None and used_s != used_t:
            views.append(on_grey(crop(s)))
        sheet = hstack(views)
        lay = layout(main, entry['backdrop'])
    elif kind == 'infantry':
        got = shp_frames(image)
        if got is None:
            return dict(info, error='no art found')
        W, H, fr = got
        frames = [frame_rgba(W, H, fr[i], pal_t) for i in range(min(8, len(fr)))]
        sheet = hstack([on_grey(crop(f), 5) for f in frames], 12)
        pick = frames[min(5, len(frames) - 1)]
        lay = layout(pick, entry['backdrop'], fill_w=0.6, fill_h=0.88, base=0.97)
        info['layers_temperate'] = [image + ' frames 0-7 (standing facings); layout uses frame 5']
    elif kind == 'voxel':
        import vox_render as vr
        try:
            arr = render_voxel(image, vr.vc.HOUSES[hsv] if hsv else (0, 0, 170))
        except (IndexError, KeyError, ValueError, OSError) as e:
            return dict(info, error='voxel render failed: %s' % e)
        sheet = on_grey(crop(arr), 2)
        lay = layout(arr, entry['backdrop'], fill_w=0.82, fill_h=0.7, base=0.9)
        info['layers_temperate'] = [image + '.VXL (voxel render, heading 225, elevation 38)']
    else:
        got = shp_frames(image)
        if got is None:
            return dict(info, error='no art found')
        W, H, fr = got
        n = len(fr)
        picks = [0] + ([n // 4] if n >= 8 else [])
        if stem in EXACT_SCHEME:
            # The engine's own remap (scheme.cpp Build_Converter via voxcore.house_palette) for the owner's [Colors]
            # entry, instead of the approximate neutral ramp; more stages, because the creature changes shape.
            import vox_render as vr
            pal_t = vr.vc.house_palette(palette('UNITTEM.PAL').astype(np.float64), EXACT_SCHEME[stem]).astype(np.uint8)
            picks = [i for i in (0, 20, 40, 60, 80) if i < n]
            info['palette'] = 'UNITTEM.PAL, Neutral house remap Grey=0,0,190 (rules [Neutral] Color=Grey)'
        frames = [frame_rgba(W, H, fr[i], pal_t) for i in picks]
        sheet = hstack([on_grey(crop(f), 5) for f in frames])
        lay = layout(frames[0], entry['backdrop'], fill_w=0.7, fill_h=0.7, base=0.9)
        info['layers_temperate'] = ['%s frames %s' % (image, picks)]
    os.makedirs(OUT, exist_ok=True)
    sheet.save(OUT + '/%s_sprite.png' % stem)
    lay.save(OUT + '/%s_layout.png' % stem)
    info['sprite'] = OUT + '/%s_sprite.png' % stem
    info['layout'] = OUT + '/%s_layout.png' % stem
    return info


def main(only):
    art, _, _ = inv.merge(inv.ART_FILES)
    ut = palette('UNITTEM.PAL')
    us = palette('UNITSNO.PAL')
    pals = {'UNITTEM': neutral_remap(ut), 'UNITSNO': neutral_remap(us),
            'ISOTEM': palette('ISOTEM.PAL'), 'ISOSNO': palette('ISOSNO.PAL')}
    import vox_render as vr
    house = {}
    for side, bd in (('GDI', 'bg_gdi_ground'), ('Nod', 'bg_nod_ground')):
        house[bd] = vr.vc.house_palette(ut.astype(np.float64), vr.vc.HOUSES[side]).astype(np.uint8)
    pals['UNITTEM_HOUSE'] = house
    pals['UNITSNO_HOUSE'] = {k: v for k, v in house.items()}
    results = []
    for entry in plan.ICONS:
        if only and entry['stem'] not in only:
            continue
        r = make(entry, art, pals)
        print(r.get('stem'), r.get('error', ''), r.get('layers_temperate'))
        results.append(r)
    old = {}
    if os.path.exists(OUT + '/refs.json'):
        old = {r['stem']: r for r in json.load(open(OUT + '/refs.json'))}
    for r in results:
        old[r['stem']] = r
    json.dump(sorted(old.values(), key=lambda r: r['stem']), open(OUT + '/refs.json', 'w'), indent=1)


if __name__ == '__main__':
    main(set(a.upper() for a in sys.argv[1:]))
