import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, re, glob, collections
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
names = pickle.load(open('names.pkl', 'rb'))
MIXN = {}
for n in 'LOCAL CACHE CONQUER ISOSNOW ISOTEMP SNOW TEMPERAT SOUNDS SOUNDS01 SPEECH01 SPEECH02 SIDEC01 SIDEC02 SIDENC01 SIDENC02 ECACHE01 ELOCAL01 E01VOX01 E01VOX02 E01SC01 E01SC02 GMENU'.split():
    MIXN['%08X' % tsid(n + '.MIX')] = n
def cname(c):
    return '/'.join(MIXN.get(p, p) for p in c.split('/'))
def where(fn):
    l = index.get(tsid(fn))
    if not l: return None
    return ','.join(sorted(set(cname(c) for c, s in l)))

def parse(path, d=None):
    d = d if d is not None else collections.OrderedDict()
    sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line: continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip()
            d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1)
            d[sec][k.strip()] = v.strip()
    return d
I = 'ini/'
rules_ts = parse(I + 'TIBSUN.MIX_A8548FD9__RULES.INI')
rules = parse(I + 'EXPAND01.MIX__RULES.INI')
fsdelta = parse(I + 'EXPAND01.MIX__FIRESTRM.INI')
rules = parse(I + 'EXPAND01.MIX__FIRESTRM.INI', rules)
art = parse(I + 'EXPAND01.MIX__ART.INI')
artfs = parse(I + 'EXPAND01.MIX__ARTFS.INI')
art = parse(I + 'EXPAND01.MIX__ARTFS.INI', art)
snd = parse(I + 'EXPAND01.MIX__SOUND01.INI')
snd_ts = parse(I + 'TIBSUN.MIX_A8548FD9__SOUND.INI')
for k, v in snd_ts.items():
    if k not in snd: snd[k] = v

# map usage: which objects appear in any map / mission ini text
maptext = ''
for f in glob.glob(I + 'MAPS0*') + glob.glob(I + 'MULTI*'):
    maptext += open(f, 'rb').read().decode('latin-1').upper()
MAPCNT = collections.Counter(re.findall(r'[A-Z0-9_\-]+', maptext))
def used_in_maps(n):
    return MAPCNT.get(n.upper(), 0)

def lst(sec, src=rules):
    return [v.split(',')[0].strip() for v in src.get(sec, {}).values()]

def sound_files(sname):
    s = snd.get(sname)
    if s is None:
        # maybe raw file
        return [sname], where(sname + '.AUD') is not None
    fs = s.get('Sounds', sname).replace('$', '').replace('~', '').split()
    ok = all(where(f + '.AUD') for f in fs) if fs else False
    return fs, ok

def voice_status(sec):
    out = []
    for k in ('VoiceSelect', 'VoiceMove', 'VoiceAttack', 'DieSound', 'CreateSound'):
        v = rules.get(sec, {}).get(k)
        if v:
            res = []
            for s in v.split(','):
                s = s.strip()
                fs, ok = sound_files(s)
                res.append(s + ('' if ok else '(MISSING)'))
            out.append(k + '=' + '/'.join(res))
    return '; '.join(out)

def techno_assets(sec, kind):
    r = rules.get(sec, {})
    img = r.get('Image', sec)
    a = art.get(img, {})
    res = []
    if not a: res.append('NO-ART-SECTION(' + img + ')')
    vox = a.get('Voxel', 'no').lower().startswith(('y', 't', '1')) or kind in ('VehicleTypes', 'AircraftTypes') and where(img + '.VXL')
    if vox:
        for suf in ('', 'TUR', 'BARL'):
            for ext in ('VXL', 'HVA'):
                w = where(img + suf + '.' + ext)
                if suf == '' or w:
                    res.append(img + suf + '.' + ext + '@' + (w or 'MISSING'))
    if kind == 'BuildingTypes':
        found = []
        for L in 'TAG':
            n = img[0] + L + img[2:] + '.SHP' if len(img) > 2 else img + '.SHP'
            w = where(n)
            if w: found.append(n + '@' + w)
        w = where(img + '.SHP')
        if w: found.append(img + '.SHP@' + w)
        bu = a.get('Buildup')
        if bu: found.append('Buildup ' + bu + '@' + str(where(bu + '.SHP') or where(bu[0] + 'T' + bu[2:] + '.SHP') or 'MISSING'))
        res += found or ['SHP MISSING(' + img + ')']
    elif not vox:
        w = where(img + '.SHP')
        res.append(img + '.SHP@' + (w or 'MISSING'))
    cam = a.get('Cameo')
    if cam:
        res.append('Cameo ' + cam + '@' + (where(cam + '.SHP') or 'MISSING'))
    else:
        res.append('no Cameo key')
    return img, res

out = open('report.txt', 'w', encoding='utf-8')
def P(*a): print(*a, file=out)
P('# TECHNOTYPES (final = RULES.INI(patch/expand01) + FIRESTRM.INI)')
for kind in ('InfantryTypes', 'VehicleTypes', 'AircraftTypes', 'BuildingTypes'):
    P('\n## ' + kind)
    for sec in lst(kind):
        r = rules.get(sec, {})
        tl = r.get('TechLevel', '-1'); own = r.get('Owner', '')
        try: tln = int(tl)
        except: tln = -1
        build = 1 <= tln <= 10 and own
        fs = 'FS' if sec not in lst(kind, rules_ts) else 'TS'
        img, assets = techno_assets(sec, kind)
        P('%-10s %s %-28s TL=%-3s Own=%-22s Pre=%-18s build=%s maps=%d | %s | %s' % (
            sec, fs, r.get('Name', '')[:28], tl, own[:22], r.get('Prerequisite', '')[:18], 'Y' if build else 'N',
            used_in_maps(sec), ' '.join(assets), voice_status(sec)))
P('\n## SuperWeaponTypes')
for sec in lst('SuperWeaponTypes'):
    P(sec, dict(rules.get(sec, {})))
P('\n## [General]/[CombatDamage] keys of interest')
for s in ('General', 'CombatDamage', 'AudioVisual', 'IQ', 'SpecialFlags'):
    for k, v in rules.get(s, {}).items():
        if re.search(r'Hunter|Seeker|Berz|Ion|Meteor|Vein|Drop|Weed|Tiberium|Bridge|Deform|Crater|Light|Storm|Wind|Gas|Fire|Hospital|Armory|Threat|Spot|Search|Mine|Chem|Multi|EMP|Emp|Paradrop|Carryall|Volcano|Fores', k):
            P(' ', s, k, '=', v)

# orphan art sections with assets
used_imgs = set()
for kind in ('InfantryTypes', 'VehicleTypes', 'AircraftTypes', 'BuildingTypes'):
    for sec in lst(kind):
        used_imgs.add(rules.get(sec, {}).get('Image', sec).upper())
P('\n## ART sections not used as Image by any listed techno')
alltext_rules = open(I + 'EXPAND01.MIX__RULES.INI', 'rb').read().decode('latin-1').upper() + open(I + 'EXPAND01.MIX__FIRESTRM.INI', 'rb').read().decode('latin-1').upper()
RULETOK = set(re.findall(r'[A-Z0-9_\-]+', alltext_rules))
for s, a in art.items():
    if s.upper() in used_imgs: continue
    if s.upper() in RULETOK: continue
    files = [n for n in (s + '.VXL', s + '.SHP', s + 'TUR.VXL', s[0] + 'T' + s[2:] + '.SHP' if len(s) > 2 else s) if where(n)]
    P('%-14s keys=%s files=%s' % (s, ','.join(list(a.keys())[:6]), ' '.join(f + '@' + where(f) for f in files)))

# rules sections that look like technos but not in lists
P('\n## RULES sections with Strength= not in any type list')
alllisted = set(x.upper() for k in ('InfantryTypes','VehicleTypes','AircraftTypes','BuildingTypes','TerrainTypes','OverlayTypes','SmudgeTypes','Animations') for x in lst(k))
for s, r in rules.items():
    if 'Strength' in r and s.upper() not in alllisted:
        P(s, dict(list(r.items())[:8]))

# orphan VXL/SHP/AUD: resolved names never mentioned in any ini text
alltext = ''
for f in glob.glob(I + '*'):
    alltext += open(f, 'rb').read().decode('latin-1').upper()
ALLTOK = set(re.findall(r'[A-Z0-9_\-]+', alltext))
srctext = ''
for f in glob.glob((_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\*.cpp')):
    srctext += open(f, 'rb').read().decode('latin-1').upper()
P('\n## Resolved VXL/SHP files whose base name never appears in any INI nor engine source string')
for i, n in sorted(names.items(), key=lambda x: x[1]):
    base, ext = n.rsplit('.', 1)
    if ext not in ('VXL', 'SHP', 'HVA'): continue
    b = base
    for suf in ('TUR', 'BARL', 'ICON', 'MK'):
        if b.endswith(suf) and len(b) > len(suf) + 1: b2 = b[:-len(suf)]
        else: b2 = None
        if b2 and (b2 in alltext): b = b2
    cand = {b, base}
    if len(base) > 2: cand.add(base[0] + 'A' + base[2:]); cand.add(base[0] + 'G' + base[2:]); cand.add(base[0] + 'N' + base[2:])
    if any(c in ALLTOK for c in cand): continue
    if base in srctext: continue
    P('%-16s %8d %s' % (n, max(s for c, s in index[i]), where(n)))
P('\n## Unresolved entries in TS/FS core MIXes (non-tile containers)')
for c, e in store.items():
    cn = cname(c)
    if any(x in cn for x in ('ISOTEMP', 'ISOSNOW', 'WDT')): continue
    for i, d in e.items():
        if i not in names:
            P(cn, '%08X' % i, len(d) if d else '?', (d or b'')[:16].hex())
out.close()
print('done')


