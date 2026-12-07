# Survey of every light a structure carries in its art (lights-1243), replaying the engine scan in Python
# (lampscan.py is the port of code/structlights.cpp with code/structlightrules.h, flash_masks included).
# For every BuildingTypes entry of RULES, FIRESTRM and YRPARITY it lists:
#   - the body: lamps found on the normal and damaged frame, baked emissive pixels (STRUCT.MATP), frame cycling
#     (AnimActive / AnimIdle / AnimAux1 / AnimAux2 start,count,rate) and the flashing house-colour pixels in it;
#   - every overlay the engine reads from ART.INI (ActiveAnim, Two, Three, Four, Special*, Production, PreProduction,
#     each with its Damaged form) with: whether the name is an animation type at all (declared in [Animations]),
#     the loop frames, and the lamps by the old rules (before lights-1243), the new rules, and the kind;
#   - the raw shapes the building draws itself (DoorAnim, UnderDoorAnim, DeployingAnim, SpecialZOverlay).
# Usage: py -I structure_light_survey.py <game dir> <graphics dir> <out.json>
import os, re, sys, json, collections, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'graphics'))
sys.path.insert(0, os.path.join(HERE, '..', 'matbake'))
sys.path.insert(0, HERE)
import mix_assets
if 'mixread' not in sys.modules:
    try:
        import Crypto.Cipher.Blowfish  # noqa
    except ImportError:
        import types
        _m = types.ModuleType('mixread')
        _m.tsid = mix_assets.mix_id
        sys.modules['mixread'] = _m
import gcommon
import lampscan

game, gfx, out_json = sys.argv[1:4]
lib = mix_assets.AssetLibrary(gfx, game_src=game if os.path.isdir(game) else None, here=HERE)


def _ini_from_text(txt, dst=None):
    if dst is None:
        dst = collections.OrderedDict()
    fd, tmp = tempfile.mkstemp(suffix='.ini')
    try:
        with os.fdopen(fd, 'w', encoding='latin-1') as fh:
            fh.write(txt)
        gcommon.parse_ini(tmp, dst)
    finally:
        os.unlink(tmp)
    return dst


def merged(files):
    d = collections.OrderedDict()
    for f in files:
        txt, _src = lib.read_ini_text(f, explicit_dir=game)
        if txt:
            _ini_from_text(txt, d)
    return d


RULE_FILES = ['RULES.INI', 'FIRESTRM.INI', 'YRPARITY.INI', 'HTOL.INI', 'DROPSHIP.INI', 'TSPIKE.INI']
rules = merged(RULE_FILES)
art = merged(['ART.INI', 'ARTFS.INI', 'art.ini', 'YRPARITY.INI', 'HTOL.INI', 'DROPSHIP.INI', 'TSPIKE.INI'])
lampscan.UNIT = gcommon.pal_from_bytes(open(os.path.join(gfx, 'palettes', 'UNITTEM.PAL'), 'rb').read())
scan = lampscan.scan
flash_masks = lampscan.flash_masks

declared = set()
for f in RULE_FILES:
    txt, _src = lib.read_ini_text(f, explicit_dir=game)
    d = _ini_from_text(txt) if txt else {}
    for v in d.get('Animations', {}).values():
        declared.add(v.upper())

# Glow table of the engine before lights-1243 (structoverlay_data.h at a183d0ce).
GLOW = {'NAOBEL_A': 24, 'NTPYRA_A': 31, 'NTPYRA_AD': 31, 'NAPOWR_A': 20, 'NAPOWR_AD': 24, 'NAAPWR_A': 20, 'NAAPWR_AD': 26}
# The override table of lights-1243 (code/structlight_overrides.h): glow entries and the animations the flash test skips.
GLOW_NEW = {'NTPYRA_A': 31, 'NTPYRA_AD': 31}
NO_FLASH = {'GADEPT_C1', 'GADEPT_C2', 'GADEPT_D', 'GADEPT_DD', 'GATECH_A', 'GATECH_AD', 'GAPILE_CD', 'GACNST_D'}

shp_cache = {}


def load(path):
    if path not in shp_cache:
        if path.startswith('MIX:'):
            raw, _src = lib.find_shp(path[4:], cats=('buildings', 'anims', 'units', 'infantry'))
            shp_cache[path] = gcommon.read_shp(raw)
        else:
            shp_cache[path] = gcommon.read_shp(open(path, 'rb').read())
    return shp_cache[path]


def find_shp(cats, image, letter, newtheater):
    names = ([image[0] + letter + image[2:]] if newtheater and len(image) > 1 else []) + [image]
    for n in names:
        for cat in cats:
            p = os.path.join(gfx, cat, n)
            if os.path.isdir(p):
                subs = os.listdir(p)
                subs.sort(key=lambda q: q.upper() != n.upper() + '.SHP')	# the exact name first, else another theater's copy of the same art
                for sub in subs:
                    if sub.upper().endswith('.SHP'):
                        for raw in os.listdir(os.path.join(p, sub)):
                            if raw.upper().endswith('.SHP') and not raw.lower().startswith('frame'):
                                return os.path.join(p, sub, raw), n
            if cat == 'buildings' and os.path.isdir(os.path.join(gfx, cat)):
                for d in os.listdir(os.path.join(gfx, cat)):
                    sub = os.path.join(gfx, cat, d)
                    q = os.path.join(sub, n + '.SHP')
                    if os.path.isdir(q):
                        for raw in os.listdir(q):
                            if raw.upper().endswith('.SHP') and not raw.lower().startswith('frame'):
                                return os.path.join(q, raw), n
        raw, _src = lib.find_shp(n, cats=cats)
        if raw:
            return 'MIX:' + n, n
    return None, None


baked = {}
try:
    import matbake
    pack = matbake.read_pack(os.path.join(game, 'MatMaps', 'STRUCT.MATP'))
    for name, e in pack.items():
        f0 = e['frames'][0] if e['frames'] else None
        baked[name.upper()] = int(((f0[2][..., 3] & 31) >= 8).sum()) if f0 is not None else 0
except Exception as ex:
    print('no baked emissive:', ex)


def classify(frames, lo, hi, glow, use_flash):
    seq = frames[lo:hi]
    masks = flash_masks(seq) if use_flash else [None] * len(seq)
    lit = dark = 0
    mn = 10 ** 9
    mx = 0
    cx0 = cy0 = 1e9
    cx1 = cy1 = -1e9
    flash_px = 0
    for f, mk in zip(seq, masks):
        ls = scan(f, True, glow, mk)
        flash_px += sum(mk) if mk is not None else 0
        n = sum(max(l[5], 1) for l in ls)
        if n == 0:
            dark += 1
            continue
        lit += 1
        mn = min(mn, n)
        mx = max(mx, n)
        fx = sum(l[0] * max(l[5], 1) for l in ls) / n
        fy = sum(l[1] * max(l[5], 1) for l in ls) / n
        cx0 = min(cx0, fx); cy0 = min(cy0, fy); cx1 = max(cx1, fx); cy1 = max(cy1, fy)
    if lit == 0:
        return dict(kind='none', lit=0, dark=dark, mn=0, mx=0, move=0.0, flash=flash_px)
    move = max(cx1 - cx0, cy1 - cy0)
    pulse = mx <= 8 and mx >= 2 * mn
    if mx <= 2:
        kind = 'pulse'
    elif move > 4.0:
        kind = 'chase'
    elif pulse:
        kind = 'pulse'
    elif dark > 0:
        kind = 'blink'
    else:
        kind = 'chase'
    return dict(kind=kind, lit=lit, dark=dark, mn=mn, mx=mx, move=round(move, 1), flash=flash_px)


OVERLAY_KEYS = []
for base in ('ActiveAnim', 'ActiveAnimTwo', 'ActiveAnimThree', 'ActiveAnimFour', 'SpecialAnim', 'SpecialAnimTwo', 'SpecialAnimThree',
             'ProductionAnim', 'PreProductionAnim'):
    OVERLAY_KEYS += [base, base + 'Damaged']
RAW_KEYS = ['DoorAnim', 'UnderDoorAnim', 'DeployingAnim', 'SpecialZOverlay']

buildings = []
for f in RULE_FILES:
    txt, _src = lib.read_ini_text(f, explicit_dir=game)
    d = _ini_from_text(txt) if txt else {}
    for v in d.get('BuildingTypes', {}).values():
        if v not in buildings:
            buildings.append(v)


def side(b, sec):
    own = [o.strip().upper() for o in sec.get('Owner', '').split(',') if o.strip()]
    u = b.upper()
    if u.startswith('NA') or u.startswith('NT') or (own and all(o in ('NOD', 'BLACKHAND', 'MARBLEMADNESS', 'CABAL', 'SLAVES') for o in own)):
        return 'Nod'
    if u.startswith('GA') or u.startswith('GT') or any(o in ('GDI', 'TALON', 'ZOCOM', 'EAGLE') for o in own):
        return 'GDI'
    return 'Neutral / tech'


def get_any(d, key):
    for k, v in d.items():
        if k.lower() == key.lower():
            return v
    return None


rows = []
for b in buildings:
    sec = rules.get(b, {})
    a = art.get(b, {})
    image = a.get('Image', sec.get('Image', b))
    ia = art.get(image, a)
    newth = a.get('NewTheater', 'no').lower() in ('yes', 'true', '1')
    row = dict(id=b, name=sec.get('Name', ''), image=image, side=side(b, sec), body=None, dmg=None, overlays=[], raw=[],
               emissive=None, frames=0, cycle=[], body_flash=0, body_flash_lamps=0, light_intensity=sec.get('LightIntensity', ''),
               powered=sec.get('Powered', ''), drain=sec.get('Power', ''))
    for letter in ('T', 'A'):
        path, nm = find_shp(['buildings'], image, letter, newth)
        if path:
            W, H, fr = load(path)
            if fr:
                row['frames'] = len(fr)
                row['body'] = len(scan(fr[0], False, 0))
                row['dmg'] = len(scan(fr[1], False, 0)) if len(fr) > 2 else None
                row['emissive'] = baked.get(nm.upper() + '.SHP')
                for key in ('AnimIdle', 'AnimActive', 'AnimAux1', 'AnimAux2'):
                    v = get_any(ia, key)
                    if v:
                        try:
                            st, cnt, rate = [int(x) for x in v.split(';')[0].split(',')[:3]]
                        except ValueError:
                            continue
                        if cnt > 1:
                            row['cycle'].append(dict(key=key, start=st, count=cnt, rate=rate))
                            seq = fr[st:st + cnt]
                            ms = flash_masks(seq)
                            row['body_flash'] += sum(sum(m) for m in ms)
                            row['body_flash_lamps'] += sum(len(scan(f, False, 0, m)) for f, m in zip(seq, ms))
            break
    seen = set()
    for k in OVERLAY_KEYS:
        v = get_any(ia, k)
        if not v or v.upper() in seen:
            continue
        seen.add(v.upper())
        an = art.get(v) or {}
        aimg = an.get('Image', v)
        anth = an.get('NewTheater', 'no').lower() in ('yes', 'true', '1')
        ov = dict(key=k, anim=v, declared=v.upper() in declared, section=bool(an), shp=None)
        for letter in ('T', 'A'):
            path, nm = find_shp(['anims', 'buildings'], aimg, letter, anth)
            if not path:
                continue
            W, H, frames = load(path)
            n = len(frames)
            start = int(an.get('Start', 0))
            stages = int(an.get('End', 0) or 0)
            ls, le = int(an.get('LoopStart', 0)), int(an.get('LoopEnd', 0))
            if not stages:
                stages = n - start
                if n >= 8 and all(f['w'] == 0 for f in frames[n // 2:]):
                    stages = n // 2 - start
            lo, hi = (start, start + stages) if le <= ls else (start + ls, start + le)
            hi = min(hi, n)
            glow = GLOW.get(v.upper(), 0)
            ov.update(shp=os.path.relpath(path, gfx).replace('\\', '/'), frames=[lo, hi - 1], n=n)
            ov['old'] = classify(frames, lo, hi, glow, False)
            ov['new'] = classify(frames, lo, hi, GLOW_NEW.get(v.upper(), 0), v.upper() not in NO_FLASH)
            ov['opaque_max'] = max(sum(1 for q in f['pix'] if q) for f in frames[lo:hi])
            ov['glow'] = GLOW_NEW.get(v.upper(), 0)
            break
        row['overlays'].append(ov)
    for k in RAW_KEYS:
        v = get_any(ia, k)
        if not v:
            continue
        rv = dict(key=k, shape=v, shp=None)
        for letter in ('T', 'A'):
            path, nm = find_shp(['buildings', 'anims'], v, letter, True)
            if not path:
                continue
            W, H, frames = load(path)
            half = len(frames) // 2 if all(f['w'] == 0 for f in frames[len(frames) // 2:]) else len(frames)
            seq = frames[:half]
            ms = flash_masks(seq)
            rv.update(shp=os.path.relpath(path, gfx).replace('\\', '/'), n=len(frames),
                      old_lamps=sum(len(scan(f, True, 0)) for f in seq), new_lamps=sum(len(scan(f, True, 0, m)) for f, m in zip(seq, ms)),
                      flash=sum(sum(m) for m in ms))
            break
        row['raw'].append(rv)
    rows.append(row)

json.dump(rows, open(out_json, 'w'), indent=1)
print(len(rows), 'structures')
