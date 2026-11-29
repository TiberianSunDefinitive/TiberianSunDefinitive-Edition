#!/usr/bin/env python3
"""
Rebuilds Shell\\CAMPAIGNMAP.TXT: the original Tiberian Sun map-selection screens as
lat/lon data for the v2 mission selection (code/shellmapsel.cpp).

For every stage in MAPSEL.INI it reads the stage's map movie (last frame), its two
territory overlays and its click map, georeferences the movie's map against the Earth
land mask, and writes, in lat/lon:
    GDI territory, Nod territory, each selectable target region (by click-map colour)
    and the original reticle point of each target.

Inputs (all from the game folder):
    TIBSUN.MIX  -> LOCAL.MIX (MAPSEL.INI), SIDENC01/02.MIX (territory overlays RG/RN/TG/TN)
    SIDECD01.MIX / SIDECD02.MIX (GDIMAPnn/NODMAPnn.VQA, GDICLKnn/NODCLKnn.PCX, MSOVRLY.PAL)
    Shell\\EARTHMAP.PNG (from make_earth_map.py) for the land mask.
Firestorm's map-selection art (FSGMAP/FSNMAP, FSGCLK/FSNCLK) is not in any installed MIX,
so Firestorm stages get no territory data.

This file is the raw trace of the original overlays (work\CAMPAIGNMAP.traced.TXT). The shipped
Shell\CAMPAIGNMAP.TXT is made from it by modernization\tools\territories: build_campaign.py redraws
the held ground and the regions on offer on province and coast geometry, build_firestorm.py adds the
Firestorm stages.

Usage:
    python extract_mapsel.py <game folder> <out CAMPAIGNMAP.TXT> [--work DIR] [--refit]

Needs: numpy, scipy, pillow, scikit-image, cryptography (MIX header decryption) and an
ffmpeg executable (or the imageio-ffmpeg package) to decode the last frame of each VQA.
The projection fits are cached in <work>/fits.json; --refit redoes them (about 2 minutes
per map).
"""
import json, os, re, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mix import Mix                     # noqa: E402
from shp import read_shp, read_pcx      # noqa: E402
import georef                           # noqa: E402
from georef2 import fit2                # noqa: E402
from skimage import measure             # noqa: E402

GUESS = {'GDIMAP01': (31, -104, 1150), 'GDIMAP02': (32, -101, 1000), 'GDIMAP03': (24, -93, 750),
         'GDIMAP04': (60, 22, 800), 'GDIMAP05': (40, 30, 750), 'NODMAP01': (30, 27, 1050),
         'NODMAP02': (37, 27, 680), 'NODMAP03': (36, -98, 1000), 'NODMAP04': (64, 23, 1200),
         'NODMAP05': (61, 16, 950)}
GRID = 0.015         # degrees per cell of the working lat/lon raster


def ffmpeg():
    try:
        import imageio_ffmpeg
        return imageio_ffmpeg.get_ffmpeg_exe()
    except ImportError:
        return 'ffmpeg'


def parse_ini(text):
    sections, cur = {}, None
    for line in text.replace('\r', '').split('\n'):
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        m = re.match(r'^\[(.+)\]$', line)
        if m:
            cur = sections.setdefault(m.group(1).strip(), {})
            continue
        if cur is not None and '=' in line:
            k, v = line.split('=', 1)
            cur[k.strip()] = v.strip()
    return sections


def stages_of(ini):
    out = {}
    for name, sec in ini.items():
        if 'MapVQ' not in sec:
            continue
        keys = {int(k): v for k, v in sec.items() if k.isdigit()}
        targets = []
        if sec.get('Targets'):
            t = [int(x) for x in sec['Targets'].split(',') if x.strip()]
            targets = [(t[1 + 2 * i], t[2 + 2 * i]) for i in range(t[0])]
        out[name] = dict(vq=sec['MapVQ'].upper().replace('.VQA', ''), overlays=[o.strip().upper() for o in sec.get('Overlays', '').split(',') if o.strip()],
                         click=sec.get('ClickMap', '').upper(), keys=keys, targets=targets, scenario=sec.get('Scenario', ''))
    return out


def read_vec_land(path):
    """The filled land rings of the finest level of EARTHVEC.BIN (make_earth_vectors.py)."""
    import struct
    d = open(path, 'rb').read()
    assert d[:4] == b'EVEC'
    ver, n = struct.unpack_from('<II', d, 4)
    p = 12 + 4 * n
    layers, = struct.unpack_from('<I', d, p); p += 4
    kind, ink, _ = struct.unpack_from('<BBH', d, p); p += 4
    count, = struct.unpack_from('<I', d, p); p += 4
    rings = []
    for i in range(count):
        m, a, b, c, e = struct.unpack_from('<I4f', d, p); p += 20
        rings.append((np.frombuffer(d, '<f4', m * 2, p).reshape(m, 2), (a, b, c, e)))
        p += 8 * m
    return rings


def land_field(rings, la1, lo0, rows, cols):
    """Land, even-odd from the vector rings, on the working raster; softened to a 0..1 field."""
    acc = np.zeros((rows, cols), bool)
    la0, lo1 = la1 - rows * GRID, lo0 + cols * GRID
    for ring, (a, b, c, e) in rings:
        if b < la0 or a > la1 or e < lo0 or c > lo1:
            continue
        img = Image.new('1', (cols, rows), 0)
        pts = [((lo - lo0) / GRID, (la1 - la) / GRID) for la, lo in ring]
        ImageDraw.Draw(img).polygon(pts, fill=1)
        acc ^= np.asarray(img)
    return ndimage.gaussian_filter(acc.astype(np.float32), 0.7)


def main():
    game, outpath = sys.argv[1], sys.argv[2]
    work = sys.argv[sys.argv.index('--work') + 1] if '--work' in sys.argv else os.path.join(HERE, 'work')
    refit = '--refit' in sys.argv
    vec = sys.argv[sys.argv.index('--vec') + 1] if '--vec' in sys.argv else os.path.join(game, 'Shell', 'EARTHVEC.BIN')
    vec_land = read_vec_land(vec)
    os.makedirs(work, exist_ok=True)
    rd = lambda n: open(os.path.join(game, n), 'rb').read()
    tib = Mix(rd('TIBSUN.MIX'))
    local = Mix(tib.get('LOCAL.MIX'))
    sources = [Mix(rd('sidecd01.mix')), Mix(rd('sidecd02.mix')), Mix(tib.get('SIDENC01.MIX')), Mix(tib.get('SIDENC02.MIX'))]

    def get(name):
        for m in sources:
            if m.has(name):
                return m.get(name)
        return None

    stages = stages_of(parse_ini(local.get('MAPSEL.INI').decode('latin1')))
    earth_png = os.path.join(game, 'Shell', 'EARTHMAP.PNG')
    georef.EARTH_PATH = earth_png

    # 1. The last frame of every map movie, and its projection.
    fits_path = os.path.join(work, 'fits.json')
    fits = {} if refit or not os.path.exists(fits_path) else json.load(open(fits_path))
    frames = {}
    for vq in sorted({s['vq'] for s in stages.values()}):
        frame = os.path.join(work, vq + '.png')
        if not os.path.exists(frame):
            src = os.path.join(work, vq + '.VQA')
            open(src, 'wb').write(get(vq + '.VQA'))
            subprocess.run([ffmpeg(), '-v', 'quiet', '-i', src, '-update', '1', '-y', frame])
        frames[vq] = np.asarray(Image.open(frame).convert('RGB'))
        if vq not in fits:
            p, obj, med, p80 = fit2(frames[vq], GUESS[vq])
            fits[vq] = dict(params=[float(v) for v in p], median_px=med, p80_px=p80)
            json.dump(fits, open(fits_path, 'w'), indent=1)
        print(vq, 'fit median %.1f px, 80%% %.1f px' % (fits[vq]['median_px'], fits[vq]['p80_px']), flush=True)

    land = georef.earth()
    area = georef.map_area()
    lines = ['# Original Tiberian Sun map-selection screens as lat/lon data, for code/shellmapsel.cpp.',
             '# Generated by modernization/tools/mapsel/extract_mapsel.py; do not edit by hand.',
             '# stage LABEL MAPVQ             a stage of MAPSEL.INI and the map movie it is drawn on',
             '# fit MEDIAN_KM P80_KM            georeferencing error of that movie, coastline to coastline',
             '# ring G|N|Tkey lat lon ...       a boundary ring; rings of one layer fill even-odd',
             '# target key lat lon STAGE       the original reticle of a selection, and the stage it leads to']
    for label in sorted(stages):
        st = stages[label]
        vq = st['vq']
        p = np.array(fits[vq]['params'])
        km_px = 6371.0 / p[2]
        lines.append('stage %s %s' % (label, vq))
        lines.append('fit %.0f %.0f' % (fits[vq]['median_px'] * km_px, fits[vq]['p80_px'] * km_px))

        click, _ = read_pcx(get(st['click']))
        masks = {}
        for name in st['overlays']:
            data = get(name + '' if name.endswith('.SHP') else name)
            if data is None:
                continue
            w, h, fr = read_shp(data)
            m = (fr[-1] > 0) & area
            owner = 'G' if name[1] == 'G' else 'N'
            masks[owner] = masks.get(owner, np.zeros_like(m)) | m
        targets = {}
        for key in st['keys']:
            t = (click == key) & area
            if t.sum() > 20:
                targets['T%d' % key] = t
        for k in list(masks):
            for t in targets.values():
                # The overlay draws the target's own rim; take it away with the region.
                masks[k] &= ~ndimage.binary_dilation(t, iterations=2)
        # Lat/lon raster covering the movie's view.
        ys, xs = np.nonzero(area)
        lat, lon, ok = georef.inverse(p, xs[::7].astype(float), ys[::7].astype(float))
        la0, la1 = np.floor(lat[ok].min()) - 1, np.ceil(lat[ok].max()) + 1
        lo0, lo1 = np.floor(lon[ok].min()) - 1, np.ceil(lon[ok].max()) + 1
        glat = np.arange(la1, la0, -GRID)
        glon = np.arange(lo0, lo1, GRID)
        LON, LAT = np.meshgrid(glon, glat)
        X, Y, front = georef.forward(p[:6], LAT, LON)
        cx, cy = p[4], p[5]
        a, b, c, d = 1.0, p[6], p[7], 1 + p[8]
        det = a * d - b * c
        dx, dy = X - cx, Y - cy
        X, Y = cx + (d * dx - b * dy) / det, cy + (-c * dx + a * dy) / det
        inside = front & (X >= 0) & (X <= 639) & (Y >= 0) & (Y <= 399)
        onland = land_field(vec_land, la1, lo0, len(glat), len(glon))
        layers = dict(masks)
        layers.update(targets)
        for key, m in layers.items():
            # Clean the 640 x 400 art, sample it smoothly, soften it by about half an original
            # pixel and cut it to the coast, then trace the 0.5 line with sub-cell precision.
            m = ndimage.binary_closing(ndimage.binary_opening(m, iterations=1), iterations=1)
            field = ndimage.map_coordinates(m.astype(np.float32), [np.clip(Y, 0, 399), np.clip(X, 0, 639)], order=1)
            field = np.where(inside, field, 0.0)
            field = ndimage.gaussian_filter(field, 1.6)
            field = np.minimum(field, onland)
            if (field > 0.5).sum() < 40:
                continue
            padded = np.pad(field, 1)
            for ring in measure.find_contours(padded, 0.5):
                ring = measure.approximate_polygon(ring - 1, tolerance=0.45)
                if len(ring) < 4:
                    continue
                area_cells = 0.5 * abs(np.dot(ring[:, 0], np.roll(ring[:, 1], 1)) - np.dot(ring[:, 1], np.roll(ring[:, 0], 1)))
                if area_cells < 30:
                    continue
                pts = ' '.join('%.4f %.4f' % (la1 - r * GRID, lo0 + q * GRID) for r, q in ring[:-1])
                lines.append('ring %s %s' % (key, pts))
        for i, key in enumerate(sorted(st['keys'])):
            if i < len(st['targets']):
                tx, ty = st['targets'][i]
                tlat, tlon, ok = georef.inverse(p, np.array([float(tx)]), np.array([float(ty)]))
                if ok[0]:
                    lines.append('target %d %.3f %.3f %s' % (key, tlat[0], tlon[0], st['keys'][key]))
        print(label, vq, flush=True)
    open(outpath, 'w', newline='\n').write('\n'.join(lines) + '\n')
    print('wrote', outpath)


if __name__ == '__main__':
    main()
