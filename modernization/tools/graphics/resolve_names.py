"""Stage 1: resolve MIX hash IDs to file names using tokens from INIs/source. Writes names.pkl next to this script."""
import pickle, os, sys, collections
from gcommon import *

HERE = os.path.dirname(os.path.abspath(__file__))
index, store = pickle.load(open(os.path.join(MIXINI, 'index.pkl'), 'rb'))
ids = set(index.keys())
toks = read_ini_tokens()
extra = '''1TNK 2TNK 3TNK 4TNK ARTY FTNK HELI HIND TRAN JEEP MLRS MNLY MRJ M113 APC PROBE UTNK LONGBOW CHINOOK ORCA HSEEKER HUNTER
WEEDGUY CHAMSPY GAGREEN ORCABAY GADROP GATHREAT THREAT GASPOT NASPOT SPOTLITE SEARCHLT LAMP LTPOST ARMORY HOSPITAL CAARMY CAHOSP
MWF MOBWAR GAMWF NAMWF HOVERTNK HTNK HOVER HMEC MMCH SMECH JUGG JUGGERN LIMPET MOBEMP EMPMOB STEALTH NSTEALTH MSG MOBSTL
CYBORG REAPER CYC2 HARPY KODIAK DSHP DROPSHIP ICBM CHEM MULTI METEOR IONSTORM VEINHOLE VEINS BIGBLUE TIB TIB01 GEM ORE GOLD
ISOTEM ISOSNO UNITTEM UNITSNO ANIM CAMEO LIBTEM LIBSNO TEMPERAT SNOW MOUSE PIPS PIPS2 SIDEBAR RADAR'''.split()
toks.update(extra)
# also every Image=/Cameo= style value already in toks. Add theatre letter variants.
exts = 'VXL HVA SHP TEM SNO TMP PAL PCX MAP INI FNT CPS BIN MIX DAT TXT CSF AUD WAV VQA VQP SHA'.split()
sufs = ['TUR', 'BARL', 'ICON', 'MK', 'UP', 'BIB', 'DM', 'WAKE', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
        '_A', '_B', '_C', '_D', '_E', '_F', '_G', '_H', 'G', 'H', 'N', 'S', 'W', 'AD', 'AD2', 'DAM', 'DMG', 'ICO', 'UICO', '_AD', '_AD2',
        'MKG', 'MKD', '_MK']
names = {}


def add(n):
    i = tsid(n)
    if i in ids:
        names[i] = n


for t in toks:
    for e in exts:
        add(t + '.' + e)
    for s in sufs:
        for e in ('VXL', 'HVA', 'SHP', 'TEM', 'SNO'):
            add(t + s + '.' + e)
    if len(t) >= 3:
        for L in 'GTAUNDXSLHCBZ':
            v = t[0] + L + t[2:]
            for e in ('SHP', 'TEM', 'SNO'):
                add(v + '.' + e)
                add(v + 'MK.' + e)
                add(v + '_A.' + e)
    if len(t) <= 8:
        for n in range(0, 100):
            for e in ('TEM', 'SNO', 'SHP', 'TMP'):
                add('%s%02d.%s' % (t, n, e))
                add('%s%03d.%s' % (t, n, e))
pickle.dump(names, open(os.path.join(HERE, 'names.pkl'), 'wb'))
# report
kinds = collections.Counter()
unres = collections.Counter()
for i, lst in index.items():
    n = names.get(i)
    for path, sz in lst:
        d = store.get(path, {}).get(i)
        if d is None:
            continue
        k = sniff(d)
        kinds[(k, n is not None)] += 1
print('tokens', len(toks), 'resolved ids', len(names), 'of', len(ids))
for (k, r), c in sorted(kinds.items()):
    print(k, 'named' if r else 'UNNAMED', c)
