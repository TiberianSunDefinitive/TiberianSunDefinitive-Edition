# Lists which candidate movie names exist in the game's MIX files (header only, no extraction).
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, struct, re, glob
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid, decrypt_key
from Crypto.Cipher import Blowfish

ROOT = r'C:\Westwood\SUN'
def header_ids(path):
    with open(path, 'rb') as f:
        head = f.read(4096)
        flags = struct.unpack_from('<I', head, 0)[0]
        if flags in (0x20000, 0x30000):
            key = decrypt_key(head[4:84])
            bf = Blowfish.new(key, Blowfish.MODE_ECB)
            first = bf.decrypt(head[84:92])
            count, size = struct.unpack_from('<HI', first, 0)
            plen = (6 + count * 12 + 7) & ~7
            f.seek(84); raw = f.read(plen)
            dec = bf.decrypt(raw); hdr = dec[6:6 + count * 12]
        else:
            off = 4 if flags in (0, 0x10000) else 0
            count, size = struct.unpack_from('<HI', head, off)
            f.seek(off + 6); hdr = f.read(count * 12)
    return {struct.unpack_from('<III', hdr, i * 12)[0]: struct.unpack_from('<III', hdr, i * 12)[2] for i in range(count)}

toks = set()
for f in glob.glob((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\ini\\*')):
    t = open(f, 'rb').read().decode('latin-1')
    for m in re.finditer(r'^\s*\w+\s*=\s*([A-Za-z0-9_]{2,8})\s*$', t, re.M):
        toks.add(m.group(1).upper())
guess = '''INTRO EVA EVAINST EVA_INST INSTALL INSTALL1 INSTALL2 SETUP SETUP1 EVASETUP EVALOGO EVAINTRO TS_TITLE FS_TITLE WWLOGO WWLOGO2 SIZZLE SIZZLE2
ATTRACT MENU GDI_LOGO N_LOGO_W N_LOGO_L GDIEND1 GDIEND2 NODEND1 NODEND2 FSGDIEND FSNODEND FSGDIINT FSNODM01 FSINTRO FS_INTRO EVA1 EVA2 EVA3 EVA4
CABAL CABAL1 LOAD LOADING INSTALL01 INST1 INST2 INST3 EVAINSTA EVAINS'''.split()
toks.update(guess)
for i in range(1, 6):
    for s in ('EVA%d' % i, 'INST%02d' % i, 'SETUP%02d' % i, 'INSTALL%d' % i): toks.add(s)
names = {}
for t in toks:
    for e in ('VQA', 'VQP', 'MIX'):
        names[tsid(t + '.' + e)] = t + '.' + e

for mix in sorted(glob.glob(ROOT + r'\*.MIX') + glob.glob(ROOT + r'\*.mix')):
    try:
        ids = header_ids(mix)
    except Exception as e:
        print(os.path.basename(mix), 'ERR', e); continue
    hits = sorted((names[i], ids[i]) for i in ids if i in names and names[i].endswith(('VQA', 'MIX')))
    print('%-14s %5d files  %s' % (os.path.basename(mix), len(ids), ' '.join('%s(%dK)' % (n, s // 1024) for n, s in hits)))
