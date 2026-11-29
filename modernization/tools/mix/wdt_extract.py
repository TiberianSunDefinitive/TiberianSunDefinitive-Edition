"""Extract the World Domination Tour data (WDT.MIX / WDTVOX.MIX) for inspection.
Usage: python wdt_extract.py <outdir>
Writes every entry that looks like text to <outdir>, named when the id is known.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, struct
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid, decrypt_key
from Crypto.Cipher import Blowfish

def parse(data):
    # Same reader as mixindex.py (plain Blowfish, no word swap).
    flags = struct.unpack_from('<I', data, 0)[0]
    if flags in (0, 0x10000):
        count, size = struct.unpack_from('<HI', data, 4)
        hdr = data[10:10 + count * 12]; body = 10 + count * 12
    elif flags in (0x20000, 0x30000):
        key = decrypt_key(data[4:84])
        bf = Blowfish.new(key, Blowfish.MODE_ECB)
        count, size = struct.unpack_from('<HI', bf.decrypt(data[84:92]), 0)
        plen = (6 + count * 12 + 7) & ~7
        hdr = bf.decrypt(data[84:84 + plen])[6:6 + count * 12]; body = 84 + plen
    else:
        count, size = struct.unpack_from('<HI', data, 0)
        hdr = data[6:6 + count * 12]; body = 6 + count * 12
    ents = {}
    for i in range(count):
        id_, off, sz = struct.unpack_from('<III', hdr, i * 12)
        ents[id_] = data[body + off: body + off + sz]
    return ents

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
KNOWN = ['WDTMAP.INI', 'LOCAL.MIX', 'GDILOGO.SHP', 'NODLOGO.SHP', 'WDTCHOICE.INI', 'WDT.INI',
         'WDTHIST.INI', 'WDT.PAL', 'WDTMAP.PAL', 'WDTMAP.SHP', 'WDTMAP.PCX', 'WDTSEL.INI',
         'MAPSEL.INI', 'MAPSEL01.INI', 'MISSIONS.PKT', 'BATTLE.INI', 'BATTLEFS.INI',
         'MPMAPS.INI', 'MPMODES.INI', 'RULES.INI', 'SOUND.INI', 'EVA.INI', 'THEME.INI',
         'WDTVOX.INI', 'TERRAIN.INI', 'TERRITORY.INI', 'MAP0.INI', 'MAP1.INI',
         'AMERICA.PCX', 'EUROPE.PCX', 'AMERICA.SHP', 'EUROPE.SHP', 'AMERICA.PAL', 'EUROPE.PAL',
         'AMERCLICK1.PCX', 'EUROCLICK1.PCX', 'NABACK.PCX', 'EEBACK.PCX', 'NABACKH.PCX', 'EEBACKH.PCX',
         'GDIAMERICA.VQA', 'NODAMERICA.VQA', 'GDIEUROPE.VQA', 'NODEUROPE.VQA',
         'GDIAMERICA.PAL', 'NODAMERICA.PAL', 'GDIEUROPE.PAL', 'NODEUROPE.PAL',
         'GDILOGO.PAL', 'NODLOGO.PAL', 'GDITARGET2.SHP', 'NODTARGET2.SHP', 'GDITARGET.PAL', 'NODTARGET.PAL']
KNOWN += ['%s%s%02d.SHP' % (r, f, i) for r in ('NA', 'EE') for f in ('GDI', 'NOD') for i in range(1, 31)]
ids = {tsid(n): n for n in KNOWN}

def walk(path, data, depth=0):
    ents = parse(data)
    print('%s%s: %d entries' % ('  ' * depth, path, len(ents)))
    for i, blob in sorted(ents.items(), key=lambda kv: -len(kv[1])):
        name = ids.get(i, '%08X' % i)
        head = blob[:64]
        texty = len(blob) > 0 and sum(1 for b in blob[:512] if b in (9, 10, 13) or 32 <= b < 127) >= 0.95 * min(len(blob), 512)
        kind = 'text' if texty else ('RIFF' if head[:4] == b'RIFF' else ('PCX' if head[:1] == b'\x0a' and len(blob) > 128 else 'bin'))
        print('%s  %-14s %9d %s' % ('  ' * depth, name, len(blob), kind))
        if texty or i in ids:
            open(os.path.join(out, os.path.basename(path) + '__' + name), 'wb').write(blob)
        if name == 'LOCAL.MIX':
            walk(path + '/LOCAL.MIX', blob, depth + 1)

for f in ['WDT.MIX', 'WDTVOX.MIX']:
    walk(f, open('C:\\Westwood\\SUN\\' + f, 'rb').read())
