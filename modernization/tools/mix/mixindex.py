import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, struct, pickle
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
import mixread
from mixread import tsid, decrypt_key
from Crypto.Cipher import Blowfish
def bf_dec(k,d): return Blowfish.new(k, Blowfish.MODE_ECB).decrypt(d)

ROOT = r'C:\Westwood\SUN'
TOP = ['TIBSUN.MIX','patch.mix','expand01.mix','sidecd01.mix','sidecd02.mix','e01scd01.mix','e01scd02.mix',
       'MAPS01.MIX','MAPS02.MIX','maps03.mix','multi.mix','scores.mix','gmenu.mix','WDT.MIX','WDTVOX.MIX']
OUT = os.path.dirname(os.path.abspath(__file__))

def strict(data):
    n = len(data)
    if n < 10: return None
    flags = struct.unpack_from('<I', data, 0)[0]
    try:
        if flags in (0, 0x10000):
            count, size = struct.unpack_from('<HI', data, 4)
            hdr = data[10:10 + count*12]; body = 10 + count*12
        elif flags in (0x20000, 0x30000):
            if n < 92: return None
            key = decrypt_key(data[4:84])
            first = bf_dec(key, data[84:92])
            count, size = struct.unpack_from('<HI', first, 0)
            hlen = 6 + count*12; plen = (hlen + 7) & ~7
            if 84 + plen > n: return None
            dec = bf_dec(key, data[84:84+plen])
            hdr = dec[6:6+count*12]; body = 84 + plen
        else:
            count, size = struct.unpack_from('<HI', data, 0)
            hdr = data[6:6+count*12]; body = 6 + count*12
    except Exception:
        return None
    if count == 0 or count > 30000: return None
    if body + size > n + 64 or body + size < n - 64 - 20: return None
    if len(hdr) < count*12: return None
    ents = {}
    for i in range(count):
        id_, off, sz = struct.unpack_from('<III', hdr, i*12)
        if off + sz > size: return None
        ents[id_] = data[body+off: body+off+sz]
    return ents

index = {}; blobs = {}
def walk(path, data, depth=0):
    ents = strict(data)
    if ents is None: return
    blobs[path] = ents
    for i, d in ents.items():
        index.setdefault(i, []).append((path, len(d)))
    if depth < 3:
        for i, d in ents.items():
            if len(d) > 200:
                walk(path + '/' + '%08X' % i, d, depth + 1)

for t in TOP:
    p = os.path.join(ROOT, t)
    if os.path.exists(p):
        walk(t.upper(), open(p, 'rb').read())

store = {k: {i: v for i, v in e.items() if len(v) < 1_500_000} for k, e in blobs.items()}
pickle.dump((index, store), open(os.path.join(OUT, 'index.pkl'), 'wb'))
print('containers', len(blobs), 'ids', len(index))
for k, e in blobs.items():
    print(k, len(e))

