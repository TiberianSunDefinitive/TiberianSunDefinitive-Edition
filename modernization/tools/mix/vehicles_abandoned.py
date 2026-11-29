"""vehicles_abandoned -- extract and preview the abandoned vehicle / aircraft assets (abandoned-asset sweep, vehicles lane).

Reads the game archives read only (through extract_abandoned.extract, which refuses any path outside
modernization/assets/abandoned) and writes, per item, to modernization/assets/abandoned/vehicles/<NAME>/:
  the raw files under their real names, <NAME>_facings.png (eight facings, neutral grey, UNITTEM.PAL, GDI remap,
  turret and barrel assembled where they exist), info.json (VXL/HVA header facts).

Usage:  py -I vehicles_abandoned.py [NAME ...]      (no names: every item)
"""
import json, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import extract_abandoned as X                                            # noqa: E402

CAMEO = os.path.normpath(os.path.join(HERE, '..', 'graphics', 'cameo_render'))
sys.path.insert(0, CAMEO)
import numpy as np                                                       # noqa: E402
import vox_render as vr                                                  # noqa: E402
import voxcore as vc                                                     # noqa: E402
from PIL import Image, ImageDraw                                         # noqa: E402

OUT = os.path.join(X.ALLOWED, 'vehicles')
L = 'TIBSUN.MIX/LOCAL.MIX'
C = 'TIBSUN.MIX/CONQUER.MIX'
E = 'EXPAND01.MIX'

# name -> (files [(container, file)], parts [(model, offset)], air)
ITEMS = {
    '1TNK': ([(L, '1TNK.VXL'), (L, '1TNK.HVA'), (L, '1TNKTUR.VXL'), (L, '1TNKTUR.HVA'), (L, '1TNKBARL.VXL'), (L, '1TNKBARL.HVA')],
             ['1TNK', '1TNKTUR', '1TNKBARL'], False),
    '2TNK': ([(L, '2TNK.VXL'), (L, '2TNK.HVA'), (L, '2TNKTUR.VXL'), (L, '2TNKTUR.HVA'), (L, '2TNKBARL.VXL'), (L, '2TNKBARL.HVA')],
             ['2TNK', '2TNKTUR', '2TNKBARL'], False),
    '3TNK': ([(L, '3TNK.VXL'), (L, '3TNK.HVA'), (L, '3TNKTUR.VXL'), (L, '3TNKTUR.HVA'), (L, '3TNKBARL.VXL'), (L, '3TNKBARL.HVA')],
             ['3TNK', '3TNKTUR', '3TNKBARL'], False),
    'ARTY': ([(L, 'ARTY.VXL'), (L, 'ARTY.HVA'), (L, 'ARTYBARL.VXL'), (L, 'ARTYBARL.HVA')], ['ARTY', 'ARTYBARL'], False),
    'HELI': ([(L, 'HELI.VXL'), (L, 'HELI.HVA')], ['HELI'], True),
    'HIND': ([(L, 'HIND.VXL'), (L, 'HIND.HVA')], ['HIND'], True),
    'TRAN': ([(L, 'TRAN.VXL'), (L, 'TRAN.HVA')], ['TRAN'], True),
    'JEEP': ([(L, 'JEEP.VXL'), (L, 'JEEP.HVA'), (L, 'JEEPTUR.VXL'), (L, 'JEEPTUR.HVA')], ['JEEP', 'JEEPTUR'], False),
    'M113': ([(L, 'M113.VXL'), (L, 'M113.HVA'), (L, 'M113TUR.VXL'), (L, 'M113TUR.HVA')], ['M113', 'M113TUR'], False),
    'MLRS': ([(L, 'MLRS.VXL'), (L, 'MLRS.HVA'), (L, 'MLRSTUR.VXL'), (L, 'MLRSTUR.HVA')], ['MLRS', 'MLRSTUR'], False),
    'MNLY': ([(L, 'MNLY.VXL'), (L, 'MNLY.HVA')], ['MNLY'], False),
    'MRJ': ([(L, 'MRJ.VXL'), (L, 'MRJ.HVA'), (L, 'MRJTUR.VXL'), (L, 'MRJTUR.HVA')], ['MRJ', 'MRJTUR'], False),
    'UTNK': ([(L, 'UTNK.VXL'), (L, 'UTNK.HVA')], ['UTNK'], False),
    'PROBE': ([(L, 'PROBE.VXL'), (L, 'PROBE.HVA'), (C, 'SEEKICON.SHP')], ['PROBE'], True),
    'TRUK': ([(L, 'TRUK.VXL'), (L, 'TRUK.HVA')], ['TRUK'], False),
    'TRUCK2': ([(L, 'TRUCK2.VXL'), (L, 'TRUCK2.HVA')], ['TRUCK2'], False),
    'AXLE': ([(L, 'AXLE.VXL'), (L, 'AXLE.HVA')], ['AXLE'], False),
    'MTRT': ([(L, 'MTRT.VXL'), (L, 'MTRT.HVA')], ['MTRT'], False),
    'MISL': ([(L, 'MISL.VXL'), (L, 'MISL.HVA')], ['MISL'], True),
    'MISLORCA': ([(L, 'MISLORCA.VXL'), (L, 'MISLORCA.HVA')], ['MISLORCA'], True),
    'MISLSAM': ([(L, 'MISLSAM.VXL'), (L, 'MISLSAM.HVA')], ['MISLSAM'], True),
    # covered items whose files were never extracted (used in the finished game, extracted for reference)
    '4TNK': ([(L, '4TNK.VXL'), (L, '4TNK.HVA'), (L, '4TNKTUR.VXL'), (L, '4TNKTUR.HVA'), (L, '4TNKBARL.VXL'), (L, '4TNKBARL.HVA')],
             ['4TNK', '4TNKTUR', '4TNKBARL'], False),
    'FTNK': ([(L, 'FTNK.VXL'), (L, 'FTNK.HVA')], ['FTNK'], False),
    'ICBM': ([(L, 'ICBM.VXL'), (L, 'ICBM.HVA')], ['ICBM'], False),
    'DSHP': ([(L, 'DSHP.VXL'), (L, 'DSHP.HVA')], ['DSHP'], True),
}


def vxl_info(path):
    d = open(path, 'rb').read()
    pal_count, nlay, ntail, bodysize = struct.unpack_from('<IIII', d, 16)
    base = 32 + 770 * pal_count
    names = [d[base + 28 * i: base + 28 * i + 16].split(b'\0')[0].decode('latin-1') for i in range(nlay)]
    tail = base + 28 * nlay + bodysize
    secs = []
    for i in range(ntail):
        t = tail + 92 * i
        xs, ys, zs, nt = struct.unpack_from('<4B', d, t + 88)
        mn = struct.unpack_from('<3f', d, t + 64); mx = struct.unpack_from('<3f', d, t + 76)
        secs.append(dict(name=names[i] if i < len(names) else None, size=[xs, ys, zs], normals=nt,
                         min=[round(v, 2) for v in mn], max=[round(v, 2) for v in mx]))
    return dict(layers=nlay, sections=secs)


def hva_info(path):
    h = open(path, 'rb').read()
    frames, lcount = struct.unpack_from('<II', h, 16)
    nm = h[:16].split(b'\0')[0].decode('latin-1', 'replace')
    return dict(bytes=len(h), frames=frames, sections=lcount, header_name=nm,
                stub=(lcount == 0 or len(h) < 24 + lcount * (16 + 48 * frames)))


def load_part(folder, name):
    """vc.Model with a synthesised identity matrix when the HVA is a header-only stub (PROBE)."""
    v = os.path.join(folder, name + '.VXL'); h = os.path.join(folder, name + '.HVA')
    hi = hva_info(h)
    if hi['stub']:
        tmp = os.path.join(folder, '_identity_' + name + '.hva.tmp')
        layers = vxl_info(v)['layers']
        b = bytearray(open(h, 'rb').read()[:16].ljust(16, b'\0'))
        b += struct.pack('<II', 1, layers) + b'\0' * (16 * layers)
        for _ in range(layers):
            b += struct.pack('<12f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)
        open(tmp, 'wb').write(b)
        m = vc.Model(name, vxl=v, hva=tmp); os.remove(tmp)
    else:
        m = vc.Model(name, vxl=v, hva=h)
    short = m.layer_count - len(m.mats[0])
    if short > 0:                                   # HVA has fewer sections than the VXL (JEEP): identity for the rest
        hi['missing_sections_filled_with_identity'] = short
        eye = np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]], np.float32)
        for row in m.mats:
            row.extend(vc.M3(eye.copy()) for _ in range(short))
    vr._MODELS[name] = m
    return hi


def render_sheet(folder, name, parts, air):
    W, H = 256, 192
    bg = np.full((H, W, 3), 112, np.float32)                     # neutral mid grey
    tiles = []
    # small models (debris, projectiles): keep a voxel near 9 px so the face sampler (k <= 40) leaves no gaps
    maxdim = max(max(sz) for m in parts for sz in [vr._MODELS[m].section(l) and (vr._MODELS[m].section(l).xs,
             vr._MODELS[m].section(l).ys, vr._MODELS[m].section(l).zs) for l in range(vr._MODELS[m].layer_count)])
    fw = min(0.80, maxdim * 9.0 / W); fh = min(0.70, maxdim * 9.0 / H)
    for i in range(8):
        heading = 225.0 - 45.0 * i                              # facing 0 = the cameo pose, then clockwise
        img, _ = vr.render([vr.Part(p) for p in parts], side='GDI', heading=heading, elev_deg=38.0, mode='plain',
                           size=(W, H), ss=3, backdrop=bg.copy(), horizon=None, hover=0.35 if air else 0.0,
                           fit_w=fw, fit_h=fh, center=(0.5, 0.55))
        im = Image.fromarray(img)
        ImageDraw.Draw(im).text((5, 4), '%s  facing %d' % (name, i * 32), fill=(235, 235, 235))
        tiles.append(im)
    sheet = Image.new('RGB', (W * 4, H * 2), (112, 112, 112))
    for i, t in enumerate(tiles):
        sheet.paste(t, ((i % 4) * W, (i // 4) * H))
    p = os.path.join(folder, name + '_facings.png')
    sheet.save(p)
    return p


def shp_preview(folder, fname):
    """single-frame 64x48 cameo -> 4x nearest PNG with CAMEO.PAL (modernization/graphics/palettes, the game's cameo palette)."""
    d = open(os.path.join(folder, fname), 'rb').read()
    _, w, h, n = struct.unpack_from('<4H', d, 0)
    x, y, fw, fh, flags = struct.unpack_from('<4HI', d, 8)
    off = struct.unpack_from('<I', d, 8 + 20)[0]
    px = bytearray(w * h)
    if flags & 2:
        p = off
        for r in range(fh):
            ln = struct.unpack_from('<H', d, p)[0]; q = p + 2; cx = 0
            while q < p + ln:
                c = d[q]; q += 1
                if c == 0:
                    cx += d[q]; q += 1
                else:
                    px[(y + r) * w + x + cx] = c; cx += 1
            p += ln
    else:
        for r in range(fh):
            px[(y + r) * w + x: (y + r) * w + x + fw] = d[off + r * fw: off + (r + 1) * fw]
    raw = open(os.path.join(vc.GFX, 'palettes', 'CAMEO.PAL'), 'rb').read()
    pal = np.array([[raw[i * 3 + c] * 255 // 63 for c in range(3)] for i in range(256)], np.uint8)
    im = Image.fromarray(pal[np.frombuffer(bytes(px), np.uint8).reshape(h, w)]).resize((w * 4, h * 4), Image.NEAREST)
    p = os.path.join(folder, fname.rsplit('.', 1)[0] + '_preview.png')
    im.save(p)
    return p


def do(name):
    files, parts, air = ITEMS[name]
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    info = dict(name=name, files=[], previews=[])
    for cont, fn in files:
        dest = X.extract(cont, fn, out=folder, quiet=True)
        rec = next(r for r in X.find(X.parse_id(fn)[0]) if r['container'].upper() == cont.upper())
        e = dict(file=fn, container=cont, size=os.path.getsize(dest), id=rec['id'], used=rec.get('used'))
        if fn.endswith('.VXL'):
            e['vxl'] = vxl_info(dest)
        elif fn.endswith('.HVA'):
            e['hva'] = hva_info(dest)
        info['files'].append(e)
    for p in parts:
        info.setdefault('hva_status', {})[p] = load_part(folder, p)
    info['previews'].append(os.path.basename(render_sheet(folder, name, parts, air)))
    for cont, fn in files:
        if fn.endswith('.SHP'):
            info['previews'].append(os.path.basename(shp_preview(folder, fn)))
    json.dump(info, open(os.path.join(folder, 'info.json'), 'w'), indent=1)
    print(name, 'ok', [f['file'] for f in info['files']])


if __name__ == '__main__':
    for n in (sys.argv[1:] or list(ITEMS)):
        do(n.upper())
