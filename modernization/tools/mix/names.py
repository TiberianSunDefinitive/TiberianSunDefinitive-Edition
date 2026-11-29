import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, os, re, glob
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
toks = set()
for f in glob.glob('ini/*'):
    t = open(f, 'rb').read().decode('latin-1')
    for m in re.finditer(r'[A-Za-z0-9_\-\$~]{2,12}', t):
        toks.add(m.group(0).upper())
src = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code')
for f in glob.glob(src + r'\*.cpp'):
    t = open(f, 'rb').read().decode('latin-1')
    for m in re.finditer(r'"([A-Za-z0-9_\-~]{1,12})\.([A-Za-z]{3})"', t):
        toks.add(m.group(1).upper())
extra = '''1TNK 2TNK 3TNK 4TNK ARTY FTNK HELI HIND TRAN JEEP MLRS MNLY MRJ M113 APC PROBE UTNK LONGBOW CHINOOK ORCA HSEEKER HUNTER
WEEDGUY CHAMSPY GAGREEN ORCABAY GADROP GATHREAT THREAT GASPOT NASPOT SPOTLITE SEARCHLT LAMP LTPOST ARMORY HOSPITAL CAARMY CAHOSP
MWF MOBWAR GAMWF NAMWF HOVERTNK HTNK HOVER HMEC MMCH SMECH JUGG JUGGERN LIMPET MOBEMP EMPMOB STEALTH NSTEALTH MSG MOBSTL
CYBORG REAPER CYC2 HARPY KODIAK DSHP DROPSHIP ICBM CHEM MULTI METEOR IONSTORM VEINHOLE VEINS BIGBLUE TIB TIB01 GEM ORE GOLD
DROP0001 DROP0002 DROP0003 DGREEN1 DGREEN2 DGREEN3 DGREEN4 LOADOUT PILOTLIT XXICON DROPUP DROPDOWN RROTOR LROTOR SROTOR'''.split()
toks.update(extra)
print('tokens', len(toks))
exts = 'VXL HVA SHP AUD TMP TEM SNO PAL PCX MAP MPR INI WAV VQA VQP FNT CPS BIN MIX DAT TXT CSF SHA ISO MRF URB DES LUN'.split()
ids = set(index.keys())
names = {}
def add(n):
    i = tsid(n)
    if i in ids: names[i] = n
for t in toks:
    for e in exts: add(t + '.' + e)
    for s in ['TUR','BARL','ICON','MK','UP','BIB','DM','WAKE','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F','_A','_B','_C','_D','_E','_F','UICO']:
        for e in ('VXL','HVA','SHP','AUD'): add(t + s + '.' + e)
    if len(t) >= 3:
        for L in 'GTAUND':
            v = t[0] + L + t[2:]
            for e in ('SHP','TEM','SNO'): add(v + '.' + e); add(v + 'MK.' + e)
for a in range(0, 100):
    for L in 'INRVCETSGHX':
        for b in range(0, 1000):
            add('%02d-%s%03d.AUD' % (a, L, b))
pickle.dump(names, open('names.pkl', 'wb'))
res = {c: [0, 0] for c in store}
for i, lst in index.items():
    for c, sz in lst:
        res[c][0 if i in names else 1] += 1
for c, (a, b) in res.items():
    print(c, 'resolved', a, 'unresolved', b)
print('total names', len(names))
