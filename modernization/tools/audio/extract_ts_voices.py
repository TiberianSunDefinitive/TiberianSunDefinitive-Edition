r"""Decode the original Tiberian Sun unit-response sounds (read-only) from TIBSUN.MIX/SOUNDS.MIX and expand01.mix/SOUNDS01.MIX.

Names follow the pattern NN-I000 / NN-N000 (voice number, I or N, three digits). Every name that exists in the archives is
decoded to a mono 16-bit WAV in the output folder.  Usage:  py -I extract_ts_voices.py [out_dir]
(needs pycryptodome: the system "py" has it, the OmniVoice venv does not).  The archives are only read.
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
import os, struct, sys, wave

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid, decrypt_key
from Crypto.Cipher import Blowfish

ROOT = r"C:\Westwood\SUN"
DEFAULT_OUT = os.path.join(ROOT, r"modernization\audio_library\renegade\chatter\_work\ts_originals")
IDX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def bf(key, data):
    return Blowfish.new(key, Blowfish.MODE_ECB).decrypt(data)


def read_mix(data):
    flags = struct.unpack_from("<I", data, 0)[0]
    if flags in (0, 0x10000):
        count, size = struct.unpack_from("<HI", data, 4); hdr = data[10:10 + count * 12]; body = 10 + count * 12
    elif flags in (0x20000, 0x30000):
        key = decrypt_key(data[4:84]); first = bf(key, data[84:92])
        count, size = struct.unpack_from("<HI", first, 0)
        hlen = 6 + count * 12; plen = (hlen + 7) & ~7
        dec = bf(key, data[84:84 + plen]); hdr = dec[6:6 + count * 12]; body = 84 + plen
    else:
        count, size = struct.unpack_from("<HI", data, 0); hdr = data[6:6 + count * 12]; body = 6 + count * 12
    entries = {}
    for i in range(count):
        id_, off, sz = struct.unpack_from("<III", hdr, i * 12)
        entries[id_] = data[body + off: body + off + sz]
    return entries


def aud_decode(d):
    rate, size, outsize, flags, typ = struct.unpack_from("<HIIBB", d, 0)
    if typ != 99:
        return rate, None
    p = 12; out = bytearray(); smp = 0; ix = 0
    while p + 8 <= len(d):
        cs, os_, magic = struct.unpack_from("<HHI", d, p); p += 8
        chunk = d[p:p + cs]; p += cs
        for b in chunk:
            for nib in (b & 15, b >> 4):
                st = STEP[ix]; diff = st >> 3
                if nib & 4: diff += st
                if nib & 2: diff += st >> 1
                if nib & 1: diff += st >> 2
                smp = smp - diff if nib & 8 else smp + diff
                smp = max(-32768, min(32767, smp))
                ix = max(0, min(88, ix + IDX[nib]))
                out += struct.pack("<h", smp)
    return rate, bytes(out)


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_OUT
    os.makedirs(out_dir, exist_ok=True)
    top = read_mix(open(os.path.join(ROOT, "TIBSUN.MIX"), "rb").read())
    ents = dict(read_mix(top[tsid("SOUNDS.MIX")]))
    exp = read_mix(open(os.path.join(ROOT, "expand01.mix"), "rb").read())
    if tsid("SOUNDS01.MIX") in exp:
        ents.update(read_mix(exp[tsid("SOUNDS01.MIX")]))
    n = 0
    for num in range(100):
        for letter in "IN":
            for k in range(200):
                name = "%02d-%s%03d" % (num, letter, k)
                d = ents.get(tsid(name + ".AUD"))
                if d is None:
                    continue
                rate, pcm = aud_decode(d)
                if pcm is None:
                    continue
                with wave.open(os.path.join(out_dir, name + ".wav"), "wb") as w:
                    w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm)
                n += 1
    print("decoded", n, "originals to", out_dir)


if __name__ == "__main__":
    main()
