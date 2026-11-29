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
def cn(c): return '/'.join(MIXN.get(p, p) for p in c.split('/'))
tok = collections.Counter()
for f in glob.glob('ini/*'):
    if 'MAPS' in f or 'MULTI' in f: continue
    tok.update(re.findall(r'[A-Z0-9_\-]+', open(f, 'rb').read().decode('latin-1').upper()))
src = collections.Counter()
for f in glob.glob((_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\*.cpp')) + glob.glob((_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\*.h')):
    src.update(re.findall(r'"([A-Za-z0-9_\-]+)(?:\.AUD|\.aud)?"', open(f, 'rb').read().decode('latin-1')))
src = collections.Counter({k.upper(): v for k, v in src.items()})
mapt = collections.Counter()
for f in glob.glob('ini/MAPS*') + glob.glob('ini/MULTI*'):
    mapt.update(re.findall(r'[A-Z0-9_\-]+', open(f, 'rb').read().decode('latin-1').upper()))
groups = collections.defaultdict(list)
for i, n in names.items():
    if not n.endswith('.AUD'): continue
    b = n[:-4]
    if tok[b] or src[b]: continue
    conts = sorted(set(cn(c) for c, s in index[i]))
    groups[','.join(conts)].append(b + ('*' if mapt[b] else ''))
for k, v in sorted(groups.items()):
    print('==', k, len(v))
    print(' '.join(sorted(v)))
# Also what in source references speech names table
print('src speech refs sample', [k for k in src if re.match(r'\d\d-[IN]\d\d\d', k)][:20], len([k for k in src if re.match(r'\d\d-[IN]\d\d\d', k)]))
