import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, itertools, string, struct
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
MIXN = {}
for n in 'LOCAL CACHE CONQUER ISOSNOW ISOTEMP SNOW TEMPERAT SOUNDS SOUNDS01 SPEECH01 SPEECH02 SIDEC01 SIDEC02 SIDENC01 SIDENC02 ECACHE01 ELOCAL01 E01VOX01 E01VOX02 E01SC01 E01SC02 GMENU'.split():
    MIXN['%08X' % tsid(n + '.MIX')] = n
def where(fn):
    l = index.get(tsid(fn))
    if not l: return None
    return ','.join(sorted(set('/'.join(MIXN.get(p, p) for p in c.split('/')) + ':' + str(s) for c, s in l)))
def shpinfo(fn):
    i = tsid(fn)
    for c, e in store.items():
        d = e.get(i)
        if d and len(d) > 8:
            z, w, h, n = struct.unpack_from('<HHHH', d, 0)
            if z == 0: return '%dx%d f%d' % (w, h, n)
    return ''
cands = sys.argv[1:] if len(sys.argv) > 1 else []
base = '''1TNK 2TNK 3TNK 4TNK ARTY FTNK HELI HIND TRAN JEEP MLRS MNLY MRJ M113 APC PROBE UTNK LONGBOW CHINOOK CH47 HTNK MTNK LTNK STNK2
WEEDGUY WEEDICON WGUYICON CHEMICON HSEKICON HUNTICON SEEKICON DETNICON HSEEKER GGHUNT HUNTER PROBEICON
GADROP GTDROP GADROPMK GTDROPMK DROPICON ORCABAY GAOBAY GTOBAY DSHPICON
GAPLUG_A GAPLUG_B GAPLUG_C GAPLUG_D GTPLUG_A GTPLUG_B GTPLUG_C RAD1ICON THRTICON
METRICON BATTRICON BATRICON BTRYICON SPOTICON LITEICON GASPOT GTSPOT NASPOT NTSPOT SRCHICON
CAARMY CTARMY CAARMYMK CTARMYMK ARMYICON CAHOSP CTHOSP HOSPICON
GAGREEN GTGREEN GREENICON GRENICON PAVEICON GAPAVE GTPAVE
ORE01 ORE02 GEM01 GEM02 GOLD01 BIGBLUE BIGBLUE2 BIGBLUE3 TIB01 TIB2_01 TIB3_01 TIB4_01 TIB5_01 TIB6_01 MINE OREMINE MINEICON
PBOX CAMO CAMOPBOX HBOX GTPBOX GAPBOX MSLO GAMSLO GTMSLO
ICBMICON ICBM GAICBM GTICBM NUKEICON TNUKICON CHEMICON MULTICON IONICON PODSICON PULSICON FSTDICON
MWARICON MWAR MWARMK MWAR_NOD MWAR_GDI MWAR_GDI
HARPY HARPICON APCHICON KODIAK KODK FONA FONAICON
FLMTNK FTNKICON FLAMICON 4TNKICON MTNKICON HTNKICON MAMMICON
HOVER HOVERTNK HTNK HOVRICON HVRTICON HOVTICON
RROTOR LROTOR APACHEROT APACHE APACHERT
ELCAD WEATICON CYBRICON REAPICON
VEINHOLE VEINTREE VEINS VEINATAC
LOADOUT PILOTLIT XXICON DROPUP DROPDOWN DROP0001 DROP0002 DROP0003 DGREEN1 DGREEN2 DGREEN3 DGREEN4 DROPSHIP
CRATER CR1 CR2 CR3 CR4 CR5 CR6
VOLCANO LAVA LAVA01 FOREST FIRE1 FIRE2 FIRE3 BURN01
SPOTLITE SPOTLIT SPOTLIGHT BEACON
HEADLITE HEADLT
CYBORGB BERZERK
SCRAP SCAVENGER SCVNICON
TOXIN TOXIICON
CABAL CABALICON
'''.split()
exts = ['VXL', 'HVA', 'SHP', 'PAL', 'PCX', 'AUD', 'TEM', 'SNO']
for b in base + cands:
    for e in exts:
        w = where(b + '.' + e)
        if w:
            print('%-16s %s %s' % (b + '.' + e, w, shpinfo(b + '.' + e) if e == 'SHP' else ''))
