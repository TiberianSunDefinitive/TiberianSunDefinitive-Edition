"""extract_art.py : copy the SHP/PAL files the face-map tool needs out of the game's MIX archives.

Read-only use of C:\\Westwood\\SUN\\modernization\\tools\\mix\\index.pkl (the existing MIX index built by
tools\\mix\\mixindex.py; it holds the decrypted contents of TIBSUN.MIX and friends).  Output goes to
<this folder>\\raw\\.   Usage:  python extract_art.py [NAME.SHP ...]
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
import os, sys, pickle, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
RAW = os.path.join(HERE, 'raw')
INDEX = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\index.pkl')

DEFAULT = ('GTCNST GTPOWR GTPILE GTWEAP NTREFN GTRADR NTHAND NTTMPL NTOBEL NTSAM GTTECH GTSILO NTAPWR GTDEPT GTHPAD GTCTWR'
           ).split()


def tsid(name):
    """Westwood TS MIX filename hash (same as tools\\...\\mixread.tsid)."""
    name = name.upper().encode()
    l = len(name)
    a = l >> 2 << 2
    if l & 3:
        name += bytes([l - a])
        name += bytes([name[a]]) * (3 - (l & 3))
    return zlib.crc32(name) & 0xFFFFFFFF


def main(names):
    os.makedirs(RAW, exist_ok=True)
    index, store = pickle.load(open(INDEX, 'rb'))
    for n in names:
        i = tsid(n)
        got = None
        for path, sz in index.get(i, []):
            d = store.get(path, {}).get(i)
            if d is not None:
                got = (path, d)
                break
        if got is None:
            print(n, 'ABSENT from index')
            continue
        open(os.path.join(RAW, n.upper()), 'wb').write(got[1])
        print(n, got[0], len(got[1]))


if __name__ == '__main__':
    args = sys.argv[1:]
    if not args:
        args = [n + '.SHP' for n in DEFAULT] + ['UNITTEM.PAL', 'ISOTEM.PAL', 'TEMPERAT.PAL']
    main(args)
