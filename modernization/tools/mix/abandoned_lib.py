"""Shared helpers for the abandoned-asset sweep (read only on every game file).

- tsid(name): the Tiberian Sun MIX file id (CRC32 of the upper-cased, padded name).
- read_mix_header(f, base, length): parses a MIX header at an absolute offset of an open
  file; returns (entries, body_offset) where entries maps id -> (offset_in_body, size).
  Blowfish header: plain ECB decrypt with no word swap (see cut_features.md tooling note).
- walk_archives(root, tops): yields every container, nested containers included, with the
  absolute offset of each entry in its top-level file, so any entry can be read with one seek.
- sniff(head, size, reader): classifies an entry from its content.
"""
import base64, os, struct, zlib, hashlib

from Crypto.Cipher import Blowfish

PUB = base64.b64decode("AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V")
_N = int.from_bytes(PUB[2:2 + PUB[1]], 'big')
_E = 0x10001


def tsid(name):
    b = name.upper().encode('latin-1')
    l = len(b)
    a = l >> 2 << 2
    if l & 3:
        b += bytes([l - a])
        b += bytes([b[a]]) * (3 - (l & 3))
    return zlib.crc32(b) & 0xFFFFFFFF


def _decrypt_key(src):
    a = (_N.bit_length() - 1) // 8
    out = b''
    for i in range(0, 80, a + 1):
        blk = src[i:i + a + 1]
        if len(blk) < a + 1:
            break
        v = pow(int.from_bytes(blk, 'little'), _E, _N)
        out += v.to_bytes(a, 'little')
    return out[:56]


class Src:
    """Random access to a byte range of a top-level file."""
    def __init__(self, path):
        self.path = path
        self.f = open(path, 'rb')
        self.f.seek(0, 2)
        self.size = self.f.tell()

    def read(self, off, n):
        self.f.seek(off)
        return self.f.read(n)


def read_mix_header(src, base, length):
    """Strict parse of a MIX header at absolute offset base. Returns (entries, body) or None.
    entries: {id: (absolute_offset, size)}; flags: 'plain', 'checksum', 'encrypted'."""
    if length < 10:
        return None
    head = src.read(base, min(length, 92))
    flags = struct.unpack_from('<I', head, 0)[0]
    try:
        if flags in (0, 0x10000):
            count, size = struct.unpack_from('<HI', head, 4)
            if count == 0 or count > 30000:
                return None
            hdr = src.read(base + 10, count * 12)
            body = 10 + count * 12
            kind = 'checksum' if flags else 'plain_flagged'
        elif flags in (0x20000, 0x30000):
            if length < 92:
                return None
            key = _decrypt_key(head[4:84])
            bf = Blowfish.new(key, Blowfish.MODE_ECB)
            count, size = struct.unpack_from('<HI', bf.decrypt(head[84:92]), 0)
            if count == 0 or count > 30000:
                return None
            plen = (6 + count * 12 + 7) & ~7
            if 84 + plen > length:
                return None
            dec = bf.decrypt(src.read(base + 84, plen))
            hdr = dec[6:6 + count * 12]
            body = 84 + plen
            kind = 'encrypted'
        else:
            count, size = struct.unpack_from('<HI', head, 0)
            if count == 0 or count > 30000:
                return None
            hdr = src.read(base + 6, count * 12)
            body = 6 + count * 12
            kind = 'old'
    except Exception:
        return None
    if len(hdr) < count * 12:
        return None
    # body + size must match the container length (checksum MIX carries 20 extra bytes)
    if not (length - 64 - 20 <= body + size <= length + 64):
        return None
    ents = {}
    spans = []
    for i in range(count):
        id_, off, sz = struct.unpack_from('<III', hdr, i * 12)
        if off + sz > size:
            return None
        if id_ in ents:
            return None
        ents[id_] = (base + body + off, sz)
        spans.append((off, sz))
    # entries must not overlap (rejects random data that happens to pass the size test)
    spans.sort()
    for (o1, s1), (o2, s2) in zip(spans, spans[1:]):
        if o1 + s1 > o2:
            return None
    return ents, kind


def looks_like_mix_head(h):
    if len(h) < 10:
        return False
    flags = struct.unpack_from('<I', h, 0)[0]
    if flags in (0, 0x10000, 0x20000, 0x30000):
        return True
    count = struct.unpack_from('<H', h, 0)[0]
    return 0 < count < 30000


def walk_archives(root, tops, known_names=None):
    """Yield (container_path, top_file, entries, kind). container_path uses names where known
    (e.g. TIBSUN.MIX/LOCAL.MIX) and the hex id otherwise."""
    known = known_names or {}
    out = []
    srcs = {}

    def walk(path, src, base, length, depth):
        r = read_mix_header(src, base, length)
        if r is None:
            return False
        ents, kind = r
        out.append((path, src.path, ents, kind))
        if depth < 3:
            for i, (off, sz) in sorted(ents.items(), key=lambda kv: kv[1][0]):
                if sz < 200:
                    continue
                h = src.read(off, 16)
                if h[:4] in (b'FORM', b'RIFF', b'Voxe') or h[:1] == b'[':
                    continue
                if not looks_like_mix_head(h):
                    continue
                nm = known.get(i, '%08X' % i)
                walk(path + '/' + nm, src, off, sz, depth + 1)
        return True

    for t in tops:
        p = os.path.join(root, t)
        if not os.path.exists(p):
            continue
        src = Src(p)
        srcs[t] = src
        walk(os.path.basename(p).upper(), src, 0, src.size, 0)
    return out, srcs


# --------------------------------------------------------------------------- content sniffing

def _printable_ratio(b):
    if not b:
        return 0.0
    ok = sum(1 for c in b if c in (9, 10, 13) or 32 <= c < 127 or c >= 160)
    return ok / len(b)


def sniff(head, size, read_all=None):
    """Classify an entry. head: first bytes (>= 4096 when available). read_all(): full data
    (only called for small formats that need it). Returns dict with 'type' plus details."""
    h = head
    if size == 0:
        return {'type': 'empty'}
    if h[:16] == b'Voxel Animation\x00':
        d = {'type': 'VXL'}
        if len(h) >= 32:
            d['sections'] = struct.unpack_from('<I', h, 20)[0]
        return d
    if h[:4] == b'FORM' and h[8:12] == b'WVQA':
        d = {'type': 'VQA'}
        if len(h) >= 40 and h[12:16] == b'VQHD':
            ver, flags, frames, w, hh = struct.unpack_from('<HHHHH', h, 20)
            d.update(frames=frames, width=w, height=hh)
            try:
                # VQHD: Version, Flags, Frames, Width, Height (5 x u16), BlockW, BlockH, FrameRate (u8)
                d['fps'] = h[20 + 12]
                if d['fps']:
                    d['seconds'] = round(frames / d['fps'], 1)
            except Exception:
                pass
        return d
    if h[:4] == b'RIFF' and h[8:12] == b'WAVE':
        d = {'type': 'WAV'}
        try:
            ch, rate = struct.unpack_from('<HI', h, 22)
            bits = struct.unpack_from('<H', h, 34)[0]
            d.update(channels=ch, rate=rate, bits=bits)
            if rate and ch and bits:
                d['seconds'] = round((size - 44) / (rate * ch * bits / 8), 2)
        except Exception:
            pass
        return d
    if h[:4] == b'fonT':
        return {'type': 'FNT'}
    # Westwood bitmap font (TD/RA/TS .FNT): u16 file length, compression byte 0 or 2, then the
    # block offsets; the length must equal the entry size.
    if size >= 20 and len(h) >= 20 and struct.unpack_from('<H', h, 0)[0] == size and h[2] in (0, 2) and h[3] == 0:
        info, offs, wid, data, hgt = struct.unpack_from('<5H', h, 4)
        if all(0 < x < size for x in (info, offs, wid)) and offs < wid:
            return {'type': 'FNT'}
    # HVA: 16-byte name, frames, sections; size = 24 + sec*16 + frames*sec*48
    if size >= 24 and len(h) >= 24:
        nf, ns = struct.unpack_from('<II', h, 16)
        if 0 < nf < 10000 and 0 < ns < 256 and 24 + ns * 16 + nf * ns * 48 == size:
            return {'type': 'HVA', 'frames': nf, 'sections': ns}
        # header-only HVA with no sections (PROBE.HVA, 24 bytes): exporter path in the name field
        if size == 24 and ns == 0 and 0 < nf < 10000 and _printable_ratio(h[:h.find(b'\0')] if b'\0' in h[:16] else h[:16]) == 1.0:
            return {'type': 'HVA', 'frames': nf, 'sections': 0, 'note': 'header only, no sections'}
    # AUD
    if size >= 12 and len(h) >= 12:
        rate, csize, usize, flags, typ = struct.unpack_from('<HIIBB', h, 0)
        if rate in (8000, 11025, 22050, 44100, 22000, 11000, 16000) and csize == size - 12 and typ in (1, 99):
            ch = 2 if flags & 1 else 1
            bits = 16 if flags & 2 else 8
            secs = usize / (rate * ch * bits / 8) if rate else 0
            return {'type': 'AUD', 'rate': rate, 'channels': ch, 'bits': bits,
                    'codec': 'IMA' if typ == 99 else 'WW', 'seconds': round(secs, 2)}
    # TS SHP
    if size >= 8 and len(h) >= 8:
        z, w, hh, n = struct.unpack_from('<4H', h, 0)
        if z == 0 and 0 < w <= 2048 and 0 < hh <= 2048 and 0 < n < 20000 and 8 + n * 24 <= size:
            data = h if len(h) >= 8 + n * 24 else (read_all() if read_all else h)
            ok = True
            nonempty = 0
            if len(data) >= 8 + n * 24:
                for i in range(n):
                    x, y, fw, fh, fl = struct.unpack_from('<4HI', data, 8 + i * 24)
                    off = struct.unpack_from('<I', data, 8 + i * 24 + 20)[0]
                    if fw > w or fh > hh or x + fw > w or y + fh > hh or off > size:
                        ok = False
                        break
                    if fw and fh:
                        nonempty += 1
            if ok:
                return {'type': 'SHP', 'width': w, 'height': hh, 'frames': n, 'nonempty_frames': nonempty}
    # TS isometric tile: blocks_x, blocks_y, block_w=48 (or 60 for RA2), block_h=24
    if size >= 16 and len(h) >= 16:
        bx, by, bw, bh = struct.unpack_from('<4I', h, 0)
        if bw == 48 and bh == 24 and 0 < bx <= 64 and 0 < by <= 64:
            return {'type': 'TMP', 'blocks_x': bx, 'blocks_y': by}
    if size == 768 and read_all:
        d = read_all()
        if max(d) < 64:
            return {'type': 'PAL'}
    if h[:1] == b'\x0a' and len(h) > 128 and h[1] in (0, 2, 3, 4, 5) and h[2] == 1:
        xmin, ymin, xmax, ymax = struct.unpack_from('<4H', h, 4)
        return {'type': 'PCX', 'width': xmax - xmin + 1, 'height': ymax - ymin + 1, 'bpp': h[3]}
    if h[:20].startswith(b'XCC by Olaf van der Spek'[:20]):
        return {'type': 'LMD'}
    sample = h[:4096]
    if _printable_ratio(sample) > 0.97:
        txt = sample.decode('latin-1').upper()
        if '[' in txt and ']' in txt:
            if any(k in txt for k in ('[BASIC]', '[MAP]', '[PREVIEW]', '[ISOMAPPACK5]')):
                return {'type': 'MAP'}
            return {'type': 'INI'}
        return {'type': 'TEXT'}
    return {'type': 'other'}


def sha1(b):
    return hashlib.sha1(b).hexdigest()
