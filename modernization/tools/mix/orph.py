import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, collections, re, pickle, glob
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
exec(open('dump.py').read().split("which = ")[0])
R0 = parse(I + 'EXPAND01.MIX__RULES.INI'); F = parse(I + 'EXPAND01.MIX__FIRESTRM.INI')
def L(src, s): return [v.split(',')[0].strip() for v in src.get(s, {}).values()]
kinds = ('InfantryTypes', 'VehicleTypes', 'AircraftTypes', 'BuildingTypes')
listed = {}
for k in kinds:
    for x in L(R0, k): listed[x.upper()] = (k, 'TS')
    for x in L(F, k): listed.setdefault(x.upper(), (k, 'FS'))
print('listed counts', collections.Counter(v for v in listed.values()))
other = set()
for k in ('TerrainTypes', 'OverlayTypes', 'SmudgeTypes', 'Animations', 'Warheads', 'SuperWeaponTypes', 'VoxelAnims', 'Particles', 'ParticleSystems', 'Tiberiums'):
    other.update(x.upper() for x in L(R0, k) + L(F, k))
print('== Strength sections not in any type list')
for s, r in R.items():
    if 'Strength' in r and s.upper() not in listed and s.upper() not in other:
        print(s, r.get('Name'), 'TL', r.get('TechLevel'), 'Own', r.get('Owner'))
print('== listed entries without rules section')
for x, v in listed.items():
    if x not in {s.upper() for s in R}: print(x, v)
print('== Armory / Hospital / misc flags')
for s, r in R.items():
    for key in ('Armory', 'Hospital', 'IsThreatRatingNode', 'HasSpotlight', 'LightningRod', 'ICBMLauncher', 'Agent', 'Infiltrate', 'IsDropship', 'CrateGoodie', 'HunterSeeker', 'ToTile', 'Rotors', 'IsBerzerk'):
        if key in r: print(' ', s, key, '=', r[key], '| TL', r.get('TechLevel'), 'Own', r.get('Owner'), '| listed', listed.get(s.upper()))
for s, a in A.items():
    for key in ('Rotors', 'RotorBlur', 'Spotlight'):
        if key in a: print(' ART', s, key, a[key])
print('== maps mentioning StartingDropships / LightningRod / IonStorms / Meteor / Berzerk')
for f in glob.glob('ini/MAPS*') + glob.glob('ini/MULTI*'):
    t = open(f, 'rb').read().decode('latin-1')
    for kw in ('StartingDropships', 'IonStorms', 'Meteorites', 'BerzerkAllowed', 'CAARMY', 'Armory', 'GASPOT', 'Hospital=', 'WEEDGUY', 'CHAMSPY', '4TNK', 'GHUNTER', 'ICBM', 'FLMTNK'):
        n = t.count(kw)
        if n: print(' ', f, kw, n)
for n in ['WEEDGUY.SHP', 'CHEMGUY.SHP', 'E4.SHP', 'CHEM.SHP', 'WEED.SHP', '4TNKTUR.VXL', '4TNKBARL.VXL', 'ARTYTUR.VXL', 'MLRSTUR.VXL', 'JEEPTUR.VXL', 'MRJTUR.VXL', 'HELITUR.VXL', 'HINDTUR.VXL', 'FTNKTUR.VXL', 'APCTUR.VXL', 'UTNKTUR.VXL', 'PROBETUR.VXL', 'RROTOR.SHP', 'LROTOR.SHP', 'GDIROTOR.SHP', 'CAARMY.SHP', 'CTARMY.SHP', 'CAARMR.SHP', 'CTARMR.SHP', 'GASPOT_A.SHP', 'GTSPOT_A.SHP', 'GALITE.SHP', 'GBAYICON.SHP', 'MUTCICON.SHP', 'METRICON.SHP', 'BATRICON.SHP', 'SEEKICON.SHP', 'DETNICON.SHP', 'WEATICON.SHP', 'CHAMICON.SHP', 'ICBMICON.SHP']:
    l = index.get(tsid(n)); print(' ', n, l)
