"""Scan every map-like INI stored in the MIX index (and loose *.map/*.mpr) for given structure types."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, os, re, glob, collections
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
index, store = pickle.load(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\index.pkl'), 'rb'))
want = set(a.upper() for a in sys.argv[1].split(','))

def scan(label, data):
    try:
        t = data.decode('latin-1')
    except Exception:
        return
    if '[Structures]' not in t and '[STRUCTURES]' not in t.upper():
        return
    sec = None; hits = collections.Counter(); basic = {}
    for line in t.splitlines():
        s = line.split(';', 1)[0].strip()
        if s.startswith('['):
            sec = s[1:s.find(']')].upper(); continue
        if '=' not in s: continue
        k, v = s.split('=', 1)
        if sec == 'BASIC': basic[k.strip()] = v.strip()
        if sec == 'STRUCTURES':
            parts = v.split(',')
            if len(parts) > 1 and parts[1].strip().upper() in want:
                hits[(parts[0].strip(), parts[1].strip().upper())] += 1
    mp = basic.get('MultiplayerOnly', '0') == '1' or 'GameMode' in basic
    name = basic.get('Name', '?')
    if hits:
        print('%-4s %-34s %-28s %s' % ('MP' if mp else 'SP', label, name[:28], dict(hits)))
    return mp

seen = set(); nmp = 0; nsp = 0
for path, ents in store.items():
    for i, d in ents.items():
        if len(d) < 200 or (path, i) in seen: continue
        seen.add((path, i))
        if b'[Structures]' in d or b'[STRUCTURES]' in d:
            r = scan('%s:%08X' % (path, i), d)
            if r: nmp += 1
            elif r is False: nsp += 1
for f in glob.glob(r'C:\Westwood\SUN\*.map') + glob.glob(r'C:\Westwood\SUN\*.mpr') + glob.glob(r'C:\Westwood\SUN\Maps\**\*.map', recursive=True):
    r = scan(os.path.basename(f), open(f, 'rb').read())
    if r: nmp += 1
    elif r is False: nsp += 1
print('maps scanned: MP', nmp, 'SP', nsp)
