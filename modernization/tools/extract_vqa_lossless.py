"""Extract all VQA cutscenes from Westwood Tiberian Sun MIX archives and convert to lossless MKV (FFV1 + FLAC)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import MEDIA as _SUN_MEDIA
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")

import concurrent.futures
import glob
import hashlib
import os
import re
import struct
import subprocess
import sys
import zlib
import base64
from Crypto.Cipher import Blowfish

ROOT = r"C:\Westwood\SUN"
OUT_VQA = os.path.join(_SUN_MEDIA, "cutscenes", "vqa")
OUT_MKV = os.path.join(_SUN_MEDIA, "cutscenes", "lossless")
FFMPEG = r"C:\Program Files\ShareX\ffmpeg.exe"

PUB = base64.b64decode("AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V")
N = int.from_bytes(PUB[2:2 + PUB[1]], "big")
E = 0x10001


def tsid(name: str) -> int:
    b = name.upper().encode("ascii")
    l = len(b)
    a = l >> 2 << 2
    if l & 3:
        b += bytes([l - a])
        b += bytes([b[a]]) * (3 - (l & 3))
    return zlib.crc32(b) & 0xFFFFFFFF


def decrypt_key(src: bytes) -> bytes:
    a = (N.bit_length() - 1) // 8
    out = b""
    for i in range(0, 80, a + 1):
        blk = src[i:i + a + 1]
        if len(blk) < a + 1:
            break
        v = pow(int.from_bytes(blk, "little"), E, N)
        out += v.to_bytes(a, "little")
    return out[:56]


def build_name_table() -> dict[int, str]:
    toks = set()
    for f in glob.glob(os.path.join(ROOT, "modernization", "tools", "mix", "ini", "*")) + glob.glob(os.path.join(ROOT, "*.ini")):
        try:
            t = open(f, "rb").read().decode("latin-1")
            for m in re.finditer(r"([A-Za-z0-9_]{2,8})", t):
                toks.add(m.group(1).upper())
        except Exception:
            pass
    guess = """INTRO EVA EVAINST EVA_INST INSTALL INSTALL1 INSTALL2 SETUP SETUP1 EVASETUP EVALOGO EVAINTRO TS_TITLE FS_TITLE WWLOGO WWLOGO2 SIZZLE SIZZLE2
    ATTRACT MENU GDI_LOGO N_LOGO_W N_LOGO_L GDIEND1 GDIEND2 NODEND1 NODEND2 FSGDIEND FSNODEND FSGDIINT FSNODM01 FSINTRO FS_INTRO EVA1 EVA2 EVA3 EVA4
    CABAL CABAL1 LOAD LOADING INSTALL01 INST1 INST2 INST3 EVAINSTA EVAINS SCORE""".split()
    toks.update(guess)
    for i in range(1, 6):
        for s in (f"EVA{i}", f"INST{i:02d}", f"SETUP{i:02d}", f"INSTALL{i}", f"GDIMAP{i:02d}", f"NODMAP{i:02d}"):
            toks.add(s)
    return {tsid(t + ".VQA"): t + ".VQA" for t in toks}


def extract_vqas_from_mix(mix_path: str, names: dict[int, str]) -> list[tuple[str, str]]:
    mix_name = os.path.splitext(os.path.basename(mix_path))[0]
    extracted = []
    with open(mix_path, "rb") as f:
        head = f.read(4096)
        if len(head) < 10:
            return []
        flags = struct.unpack_from("<I", head, 0)[0]
        if flags in (0x20000, 0x30000):
            key = decrypt_key(head[4:84])
            bf = Blowfish.new(key, Blowfish.MODE_ECB)
            first = bf.decrypt(head[84:92])
            count, _ = struct.unpack_from("<HI", first, 0)
            plen = (6 + count * 12 + 7) & ~7
            f.seek(84)
            dec = bf.decrypt(f.read(plen))
            hdr = dec[6:6 + count * 12]
            body = 84 + plen
        else:
            off = 4 if flags in (0, 0x10000) else 0
            count, _ = struct.unpack_from("<HI", head, off)
            f.seek(off + 6)
            hdr = f.read(count * 12)
            body = off + 6 + count * 12

        for i in range(count):
            eid, eoff, esz = struct.unpack_from("<III", hdr, i * 12)
            if esz < 12:
                continue
            f.seek(body + eoff)
            magic = f.read(12)
            if magic[:4] == b"FORM" and magic[8:12] == b"WVQA":
                fname = names.get(eid, f"{eid:08X}.VQA")
                vqa_dir = os.path.join(OUT_VQA, mix_name)
                mkv_dir = os.path.join(OUT_MKV, mix_name)
                os.makedirs(vqa_dir, exist_ok=True)
                os.makedirs(mkv_dir, exist_ok=True)

                vqa_path = os.path.join(vqa_dir, fname)
                mkv_path = os.path.join(mkv_dir, os.path.splitext(fname)[0] + ".mkv")

                if not (os.path.exists(vqa_path) and os.path.getsize(vqa_path) == esz):
                    f.seek(body + eoff)
                    with open(vqa_path, "wb") as out:
                        remaining = esz
                        while remaining > 0:
                            chunk = f.read(min(remaining, 1024 * 1024))
                            if not chunk:
                                break
                            out.write(chunk)
                            remaining -= len(chunk)
                extracted.append((vqa_path, mkv_path))
    return extracted


def convert_vqa(pair: tuple[str, str]) -> tuple[str, int, str]:
    vqa_path, mkv_path = pair
    if os.path.exists(mkv_path) and os.path.getsize(mkv_path) > 0:
        return (mkv_path, 0, "skipped (exists)")
    cmd = [
        FFMPEG,
        "-hide_banner",
        "-loglevel", "error",
        "-y",
        "-i", vqa_path,
        "-c:v", "ffv1",
        "-level", "3",
        "-c:a", "flac",
        mkv_path,
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    return (mkv_path, proc.returncode, proc.stderr.strip())


def main():
    names = build_name_table()
    seen = set()
    mix_files = []
    for p in sorted(glob.glob(os.path.join(ROOT, "*.mix")) + glob.glob(os.path.join(ROOT, "*.MIX"))):
        bn = os.path.basename(p).lower()
        if bn not in seen:
            seen.add(bn)
            mix_files.append(p)

    all_pairs = []
    for mix in mix_files:
        try:
            pairs = extract_vqas_from_mix(mix, names)
            if pairs:
                print(f"Extracted {len(pairs):2d} VQAs from {os.path.basename(mix)}")
                all_pairs.extend(pairs)
        except Exception as e:
            print(f"ERROR reading {os.path.basename(mix)}: {e}", file=sys.stderr)

    print(f"\nTotal VQAs extracted: {len(all_pairs)}")
    print("Converting to lossless MKV (FFV1 + FLAC)...")

    ok = 0
    fail = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        for mkv_path, rc, err in pool.map(convert_vqa, all_pairs):
            if rc == 0 and os.path.exists(mkv_path) and os.path.getsize(mkv_path) > 0:
                ok += 1
            else:
                fail += 1
                print(f"FAIL {mkv_path} (rc={rc}): {err}", file=sys.stderr)

    print(f"\nDone: {ok} converted, {fail} failed.")
    sys.exit(1 if fail else 0)


if __name__ == "__main__":
    main()
