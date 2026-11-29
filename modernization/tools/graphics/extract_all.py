"""Extract every sprite/tile/voxel/image from the game MIX archives into modernization\\graphics.
Read-only on game data. Usage: python extract_all.py [limit_assets]  (limit for test runs)"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, json, pickle, collections, hashlib, time, shutil
from gcommon import *

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics')
LIMIT = int(sys.argv[1]) if len(sys.argv) > 1 else 0
os.makedirs(OUT, exist_ok=True)

index, store = pickle.load(open(os.path.join(MIXINI, 'index.pkl'), 'rb'))
names = pickle.load(open(os.path.join(HERE, 'names.pkl'), 'rb'))

# ---- INI category map ----
R = collections.OrderedDict(); A = collections.OrderedDict()
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'):
    try: parse_ini(os.path.join(GAME, f), R)
    except Exception: pass
try: parse_ini(os.path.join(GAME, 'art.ini'), A)
except Exception: pass
LISTS = [('BuildingTypes', 'buildings'), ('InfantryTypes', 'infantry'), ('VehicleTypes', 'units'), ('AircraftTypes', 'aircraft'),
         ('Animations', 'anims'), ('OverlayTypes', 'overlays'), ('TerrainTypes', 'terrain_objects'), ('SmudgeTypes', 'smudges'),
         ('VoxelAnims', 'voxel_anims'), ('Particles', 'particles')]
# Type lists are keyed by number in every file (1=, 2=, ...), so a later file's list would overwrite
# an earlier one entry by entry. Gather each list's values from every file instead.
LISTVALS = collections.OrderedDict((sec, []) for sec, _ in LISTS)
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'):
    try: one = parse_ini(os.path.join(GAME, f))
    except Exception: continue
    for sec in LISTVALS:
        for v in one.get(sec, {}).values():
            if v and v not in LISTVALS[sec]: LISTVALS[sec].append(v)
imgcat = {}
for sec, cat in LISTS:
    for k, v in enumerate(LISTVALS[sec]):
        img = (A.get(v, {}).get('Image') or R.get(v, {}).get('Image') or v).upper()
        imgcat.setdefault(img, cat)
        imgcat.setdefault(v.upper(), cat)
        cam = A.get(v, {}).get('Cameo')
        if cam: imgcat.setdefault(cam.upper(), 'cameos')


def norm(s):
    return s[0] + 'A' + s[2:] if len(s) > 2 else s


normcat = {}
for k, v in imgcat.items():
    normcat.setdefault(norm(k), (k, v))
IMGS = sorted(imgcat, key=len, reverse=True)


def classify(stem):
    s = stem.upper()
    if s in imgcat: return imgcat[s], s
    if s.endswith('ICON') or s.endswith('ICON2'): return 'cameos', s
    n = norm(s)
    if n in normcat: return normcat[n][1], normcat[n][0]
    for im in IMGS:
        if len(im) >= 3 and s.startswith(im) and len(s) - len(im) <= 6 and imgcat[im] in ('buildings', 'infantry', 'units', 'aircraft', 'anims', 'voxel_anims'):
            return imgcat[im], im
    for im, (k, c) in normcat.items():
        if len(im) >= 4 and n.startswith(im) and len(n) - len(im) <= 6 and c in ('buildings',):
            return c, k
    return None, None


# ---- palettes ----
def find_pal(name):
    i = tsid(name)
    for path, sz in index.get(i, []):
        d = store.get(path, {}).get(i)
        if d is not None and len(d) == 768: return pal_from_bytes(d)
    p = os.path.join((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11\\raw'), name)
    if os.path.exists(p): return pal_from_bytes(open(p, 'rb').read())
    return None


PALS = {n: find_pal(n) for n in ('UNITTEM.PAL', 'UNITSNO.PAL', 'ISOTEM.PAL', 'ISOSNO.PAL', 'ANIM.PAL', 'CAMEO.PAL')}
print('palettes found:', {k: v is not None for k, v in PALS.items()})
FALLBACK = PALS['UNITTEM.PAL']


def pick_pal(cat, ext):
    snow = ext == 'SNO'
    if cat in ('buildings', 'infantry', 'units', 'aircraft'): n = 'UNITSNO.PAL' if snow else 'UNITTEM.PAL'
    elif cat in ('cameos',): n = 'CAMEO.PAL'
    elif cat in ('anims', 'voxel_anims', 'particles'): n = 'ANIM.PAL'
    elif cat in ('terrain', 'overlays', 'terrain_objects', 'smudges'): n = 'ISOSNO.PAL' if snow else 'ISOTEM.PAL'
    else: n = 'UNITSNO.PAL' if snow else 'UNITTEM.PAL'
    return n, (PALS.get(n) or FALLBACK)


# ---- choose best copy of each id ----
def prio(path):
    p = path.upper()
    if p.startswith('PATCH'): return 0
    if p.startswith('EXPAND'): return 1
    return 2


assets = []
for i, lst in index.items():
    cands = []
    for path, sz in lst:
        d = store.get(path, {}).get(i)
        if d is not None: cands.append((prio(path), path, d))
    if not cands: continue
    cands.sort(key=lambda t: t[0])
    best = cands[0]
    alts = sorted({hashlib.md5(c[2]).hexdigest()[:8] for c in cands[1:]} - {hashlib.md5(best[2]).hexdigest()[:8]})
    assets.append((i, best[1], best[2], len(cands), alts))
assets.sort(key=lambda t: (names.get(t[0], 'zzz' + '%08X' % t[0]), t[0]))
if LIMIT: assets = assets[:LIMIT]

manifest = []
counts = collections.Counter()
t0 = time.time()
CAT_DIRS = {'tmp': 'terrain_tiles', 'pcx': 'images', 'pal': 'palettes', 'vxl': 'voxels'}
SKIP_KINDS = ('other', 'tiny', 'HVA?')


def safe(s): return ''.join(c if c.isalnum() or c in '._-' else '_' for c in s)


for n_a, (i, path, d, ncopies, alts) in enumerate(assets):
    kind = sniff(d)
    nm = names.get(i)
    ext = nm.rsplit('.', 1)[1].upper() if nm else ''
    stem = nm.rsplit('.', 1)[0] if nm else '%08X' % i
    if nm is None and kind in SKIP_KINDS: continue
    if kind == 'other' and ext not in ('HVA',): continue
    if kind in ('other', 'tiny') and ext != 'HVA': continue
    try:
        meta = dict(id='%08X' % i, name=nm, source=path, kind=kind, copies=ncopies, differing_copies=alts)
        if kind == 'SHP':
            cat, img = classify(stem)
            cat = cat or ('_unnamed_shp' if nm is None else 'other_shp')
            grp = safe(img or stem)
            folder = os.path.join(OUT, cat, grp, safe(nm or stem))
            palname, pal = pick_pal(cat, ext)
            want_mask = cat in ('buildings', 'infantry', 'units', 'aircraft')
            W, H, fr = read_shp(d)
            half = len(fr) // 2
            os.makedirs(folder, exist_ok=True)
            fl = []
            for k, f in enumerate(fr):
                if not f['w'] or not f['h']:
                    fl.append(dict(i=k, empty=True)); continue
                rgba, mask = shp_frame_rgba_mask(f, pal, want_mask)
                shadow = cat in ('infantry', 'units', 'aircraft') and k >= half
                if shadow:
                    # shadow frame: any non-zero pixel => semi-transparent black
                    for j in range(f['w'] * f['h']):
                        if rgba[j * 4 + 3]:
                            rgba[j * 4:j * 4 + 4] = b'\0\0\0\x80'
                    sub = os.path.join(folder, 'shadow'); os.makedirs(sub, exist_ok=True)
                    fp = os.path.join(sub, 'frame_%04d.png' % k)
                else:
                    fp = os.path.join(folder, 'frame_%04d.png' % k)
                write_png(fp, f['w'], f['h'], rgba, 6)
                has_mask = False
                if mask is not None and any(mask):
                    write_png(fp[:-4] + '_mask.png', f['w'], f['h'], mask, 0); has_mask = True
                fl.append(dict(i=k, x=f['x'], y=f['y'], w=f['w'], h=f['h'], shadow=shadow, mask=has_mask, ok=f['ok']))
            meta.update(category=cat, group=grp, theater=ext or None, palette=palname, canvas=[W, H], frame_count=len(fr),
                        shadow_second_half=(cat in ('infantry', 'units', 'aircraft')), frames=fl,
                        house_colour_indices='16-31 (mask value = (index-15)*16)' if want_mask else None)
            shutil.copyfile if False else open(os.path.join(folder, safe(nm or stem) + '.SHP'), 'wb').write(d)
            counts['shp'] += 1; counts['shp_frames'] += len(fr)
        elif kind == 'TMP':
            bx, by, cx, cy, tiles, stats = read_tmp(d)
            cat = 'terrain_tiles'
            folder = os.path.join(OUT, cat, safe(stem), safe(nm or stem))
            palname, pal = pick_pal('terrain', ext)
            os.makedirs(folder, exist_ok=True)
            fl = []
            for k, t in enumerate(tiles):
                if t is None or t.get('bad'):
                    fl.append(dict(i=k, empty=True, bad=bool(t))); continue
                rgba, _ = shp_frame_rgba_mask(dict(w=t['w'], h=t['h'], pix=t['pix']), pal, False)
                write_png(os.path.join(folder, 'tile_%03d.png' % k), t['w'], t['h'], rgba, 6)
                fl.append(dict(i=k, w=t['w'], h=t['h'], origin=list(t['origin']), height=t['height'], land=t['land'],
                               slope=t['slope'], pattern=t['pattern'], extra_image=t['extra']))
            meta.update(category=cat, theater=ext or None, palette=palname, tile_size=[cx, cy], grid=[bx, by], tiles=fl, stats=dict(stats))
            open(os.path.join(folder, safe(nm or stem)), 'wb').write(d)
            counts['tmp'] += 1; counts['tmp_tiles'] += stats.get('ok', 0); counts['tmp_bad'] += stats.get('badsize', 0)
        elif kind == 'VXL':
            folder = os.path.join(OUT, 'voxels', safe(stem))
            os.makedirs(folder, exist_ok=True)
            open(os.path.join(folder, safe(nm or stem + '.VXL')), 'wb').write(d)
            meta.update(category='voxels', **vxl_info(d))
            counts['vxl'] += 1
        elif kind == 'HVA?' or ext == 'HVA':
            folder = os.path.join(OUT, 'voxels', safe(stem))
            os.makedirs(folder, exist_ok=True)
            open(os.path.join(folder, safe(nm or stem + '.HVA')), 'wb').write(d)
            meta.update(category='voxels', note='HVA animation data copied raw')
            counts['hva'] += 1
        elif kind == 'PCX':
            w, h, pix, pal = read_pcx(d)
            folder = os.path.join(OUT, 'images')
            os.makedirs(folder, exist_ok=True)
            if pal is None: pal = FALLBACK
            rgba = bytearray(w * h * 4)
            for j in range(w * h):
                r, g, b = pal[pix[j]]
                rgba[j * 4:j * 4 + 4] = bytes((r, g, b, 255))
            fname = safe(stem)
            write_png(os.path.join(folder, fname + '.png'), w, h, rgba, 6)
            meta.update(category='images', size=[w, h], embedded_palette=pal is not FALLBACK)
            counts['pcx'] += 1
        elif kind == 'PAL':
            folder = os.path.join(OUT, 'palettes')
            os.makedirs(folder, exist_ok=True)
            open(os.path.join(folder, safe(nm or stem + '.PAL')), 'wb').write(d)
            meta.update(category='palettes')
            counts['pal'] += 1
        else:
            continue
        if kind in ('SHP', 'TMP'):
            open(os.path.join(folder, 'meta.json'), 'w').write(json.dumps(meta, indent=1))
        meta.pop('frames', None); meta.pop('tiles', None)
        manifest.append(meta)
    except Exception as ex:
        counts['errors'] += 1
        manifest.append(dict(id='%08X' % i, name=nm, error=repr(ex)))
    if n_a % 100 == 0:
        print(n_a, '/', len(assets), dict(counts), '%.0fs' % (time.time() - t0), flush=True)

json.dump(manifest, open(os.path.join(OUT, 'manifest.json'), 'w'), indent=1)
print('DONE', dict(counts), '%.0fs' % (time.time() - t0))
