# Shared asset, MIX archive (with pure-Python Blowfish ECB fallback), and INI loader for lightscan tools.
import base64
import collections
import os
import re
import struct
import zlib

try:
    from Crypto.Cipher import Blowfish as _CryptoBlowfish
except ImportError:
    _CryptoBlowfish = None

_MIX_PUB_MOD_B64 = 'AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V'
_MIX_PUB_RAW = base64.b64decode(_MIX_PUB_MOD_B64)
_MIX_RSA_N = int.from_bytes(_MIX_PUB_RAW[2:2 + _MIX_PUB_RAW[1]], 'big')
_MIX_RSA_E = 0x10001
_BF_PI_WORDS = None


def _pi_frac_words(count):
    global _BF_PI_WORDS
    if _BF_PI_WORDS is not None and len(_BF_PI_WORDS) >= count:
        return _BF_PI_WORDS[:count]
    bits = (count + 4) * 32
    one = 1 << bits

    def acot(n):
        term = one // n
        total = term
        k = 3
        nn = n * n
        sign = -1
        while term:
            term //= nn
            total += sign * (term // k)
            k += 2
            sign = -sign
        return total

    frac = (16 * acot(5) - 4 * acot(239)) - (3 << bits)
    words = []
    for _ in range(count):
        bits -= 32
        words.append((frac >> bits) & 0xFFFFFFFF)
    _BF_PI_WORDS = words
    return words


class _PureBlowfishECB:
    """Standard Blowfish ECB decryptor using fractional pi P/S tables (no external packages)."""

    def __init__(self, key):
        w = _pi_frac_words(18 + 1024)
        self.p = list(w[:18])
        self.s = [list(w[18 + i * 256:18 + (i + 1) * 256]) for i in range(4)]
        kl = len(key)
        idx = 0
        for i in range(18):
            k = 0
            for _ in range(4):
                k = ((k << 8) | key[idx]) & 0xFFFFFFFF
                idx = (idx + 1) % kl
            self.p[i] ^= k
        left, right = 0, 0
        for i in range(0, 18, 2):
            left, right = self._enc(left, right)
            self.p[i], self.p[i + 1] = left, right
        for si in range(4):
            for i in range(0, 256, 2):
                left, right = self._enc(left, right)
                self.s[si][i], self.s[si][i + 1] = left, right

    def _f(self, x):
        s = self.s
        a = (s[0][(x >> 24) & 0xFF] + s[1][(x >> 16) & 0xFF]) & 0xFFFFFFFF
        return ((a ^ s[2][(x >> 8) & 0xFF]) + s[3][x & 0xFF]) & 0xFFFFFFFF

    def _enc(self, left, right):
        p = self.p
        for i in range(16):
            left ^= p[i]
            right ^= self._f(left)
            left, right = right, left
        left, right = right, left
        return left ^ p[17], right ^ p[16]

    def _dec(self, left, right):
        p = self.p
        for i in range(17, 1, -1):
            left ^= p[i]
            right ^= self._f(left)
            left, right = right, left
        left, right = right, left
        return left ^ p[0], right ^ p[1]

    def decrypt(self, data):
        out = bytearray(len(data))
        for off in range(0, len(data), 8):
            left, right = struct.unpack_from('>2I', data, off)
            left, right = self._dec(left, right)
            struct.pack_into('>2I', out, off, left, right)
        return bytes(out)


def _blowfish_decrypt(key, data):
    if _CryptoBlowfish is not None:
        return _CryptoBlowfish.new(key, _CryptoBlowfish.MODE_ECB).decrypt(data)
    return _PureBlowfishECB(key).decrypt(data)


def mix_id(name):
    name = name.upper()
    n = len(name)
    a = (n >> 2) << 2
    if n & 3:
        name += chr(n - a) + name[a] * (3 - (n & 3))
    return zlib.crc32(name.encode('latin-1')) & 0xFFFFFFFF


class MixArchive:
    """Reads TS/RA2 MIX archives from disk or nested byte buffers."""

    def __init__(self, data, label=''):
        self.data = data
        self.label = label
        self.entries = {}
        if len(data) < 10:
            return
        flags, = struct.unpack_from('<I', data, 0)
        if flags & 0x20000:
            ks = data[4:84]
            key = b''
            for off in range(0, 80, 40):
                val = pow(int.from_bytes(ks[off:off + 40], 'little'), _MIX_RSA_E, _MIX_RSA_N)
                key += val.to_bytes(39, 'little')
            key = key[:56]
            first = _blowfish_decrypt(key, data[84:92])
            count, _size = struct.unpack_from('<HI', first, 0)
            hdr_len = 6 + 12 * count
            padded = (hdr_len + 7) & ~7
            hdr = _blowfish_decrypt(key, data[84:84 + padded])
            body = 84 + padded
        else:
            count, _size = struct.unpack_from('<HI', data, 4)
            hdr = data[4:10 + 12 * count]
            body = 10 + 12 * count
        for i in range(count):
            fid, off, sz = struct.unpack_from('<III', hdr, 6 + 12 * i)
            self.entries[fid] = (body + off, sz)

    def has(self, name):
        return mix_id(name) in self.entries

    def get(self, name):
        entry = self.entries.get(mix_id(name))
        return None if entry is None else self.data[entry[0]:entry[0] + entry[1]]


def default_game_src(here):
    for cand in (
        os.environ.get('OPENTS_GAME_SRC', ''),
        os.path.abspath(os.path.join(here, '..', '..', '..', 'game-src')),
        r'C:\Westwood\SUN-dev\game-src',
    ):
        if cand and os.path.isdir(cand):
            return cand
    return None


def default_sun_dir(here):
    for cand in (
        os.environ.get('OPENTS_SUN_DIR', ''),
        r'C:\Westwood\SUN',
        os.path.abspath(os.path.join(here, '..', '..', '..', '..', 'SUN')),
    ):
        if cand and os.path.isdir(cand):
            return cand
    return None


class AssetLibrary:
    """Resolves VXL/HVA/SHP/INI bytes across loose dirs, PCACHE, SUNFIRST, EXPAND99, and stock MIXes."""

    def __init__(self, gfx_dir, game_src=None, sun_dir=None, here=None):
        here = here or os.path.dirname(os.path.abspath(__file__))
        self.gfx_dir = gfx_dir
        self.game_src = game_src or default_game_src(here)
        self.sun_dir = sun_dir or default_sun_dir(here)
        self._mixes = None

    def _open_mixes(self):
        if self._mixes is not None:
            return self._mixes
        out = []
        if not self.sun_dir:
            self._mixes = out
            return out
        specs = [
            ('patch.mix', ()),
            ('expand01.mix', ('ecache01.mix', 'temperat.mix', 'snow.mix')),
            ('TIBSUN.MIX', ('local.mix', 'cache.mix', 'conquer.mix', 'temperat.mix', 'snow.mix')),
        ]
        for fname, nested in specs:
            p = os.path.join(self.sun_dir, fname)
            if not os.path.isfile(p):
                continue
            try:
                arc = MixArchive(open(p, 'rb').read(), fname)
                out.append((fname, arc))
                for sub in nested:
                    raw = arc.get(sub)
                    if raw:
                        out.append((fname + '>' + sub, MixArchive(raw, fname + '>' + sub)))
            except Exception:
                pass
        self._mixes = out
        return out

    def find_vxl_hva(self, image):
        img = image.upper()
        if self.gfx_dir:
            vp = os.path.join(self.gfx_dir, 'voxels', img, img + '.VXL')
            if os.path.isfile(vp):
                hp = os.path.join(self.gfx_dir, 'voxels', img, img + '.HVA')
                return open(vp, 'rb').read(), (open(hp, 'rb').read() if os.path.isfile(hp) else None), vp
        if self.game_src:
            vp = os.path.join(self.game_src, 'PCACHE', img + '.VXL')
            if os.path.isfile(vp):
                hp = os.path.join(self.game_src, 'PCACHE', img + '.HVA')
                return open(vp, 'rb').read(), (open(hp, 'rb').read() if os.path.isfile(hp) else None), 'PCACHE/' + img + '.VXL'
        for label, arc in self._open_mixes():
            vd = arc.get(img + '.VXL')
            if vd:
                hd = arc.get(img + '.HVA')
                if not hd and self.gfx_dir:
                    hp = os.path.join(self.gfx_dir, 'voxels', img, img + '.HVA')
                    if os.path.isfile(hp):
                        hd = open(hp, 'rb').read()
                return vd, hd, label + '/' + img + '.VXL'
        return None, None, None

    def find_shp(self, name, cats=('units', 'infantry')):
        nm = name.upper()
        if self.gfx_dir:
            for cat in cats:
                p = os.path.join(self.gfx_dir, cat, nm, nm + '.SHP', nm + '.SHP.SHP')
                if os.path.isfile(p):
                    return open(p, 'rb').read(), p
                d = os.path.join(self.gfx_dir, cat, nm)
                if os.path.isdir(d):
                    for sub in sorted(os.listdir(d)):
                        subp = os.path.join(d, sub)
                        if os.path.isdir(subp) and sub.upper().endswith('.SHP'):
                            for raw in sorted(os.listdir(subp)):
                                if raw.upper().endswith('.SHP') and not raw.lower().startswith('frame'):
                                    rp = os.path.join(subp, raw)
                                    return open(rp, 'rb').read(), rp
                        elif os.path.isfile(subp) and sub.upper().endswith('.SHP'):
                            return open(subp, 'rb').read(), subp
        if self.game_src:
            for sub in ('PCACHE', 'SUNFIRST'):
                p = os.path.join(self.game_src, sub, nm + '.SHP')
                if os.path.isfile(p):
                    return open(p, 'rb').read(), sub + '/' + nm + '.SHP'
        for label, arc in self._open_mixes():
            raw = arc.get(nm + '.SHP')
            if raw:
                return raw, label + '/' + nm + '.SHP'
        return None, None

    def read_ini_text(self, name, explicit_dir=None):
        candidates = []
        if explicit_dir:
            candidates.extend([
                os.path.join(explicit_dir, name),
                os.path.join(explicit_dir, 'EXPAND99', name),
                os.path.join(explicit_dir, 'SUNFIRST', name),
            ])
        if self.game_src:
            candidates.extend([
                os.path.join(self.game_src, 'EXPAND99', name),
                os.path.join(self.game_src, 'SUNFIRST', name),
                os.path.join(self.game_src, name),
            ])
        for p in candidates:
            if p and os.path.isfile(p):
                return open(p, encoding='latin-1').read(), p
        for label, arc in self._open_mixes():
            raw = arc.get(name)
            if raw:
                return raw.decode('latin-1', errors='replace'), label + '/' + name
        return None, None


def parse_ini_text(text, secs=None, lists=None, upper_sections=False):
    if secs is None:
        secs = collections.OrderedDict()
    cur = None
    for line in text.splitlines():
        line = line.split(';')[0].strip()
        if not line:
            continue
        m = re.match(r'\[(.+?)\]', line)
        if m:
            cur = m.group(1).upper() if upper_sections else m.group(1)
            secs.setdefault(cur, {})
            continue
        if cur and '=' in line:
            k, v = [s.strip() for s in line.split('=', 1)]
            if lists is not None and cur in lists:
                if v and v not in lists[cur]:
                    lists[cur].append(v)
            else:
                secs[cur][k] = v
    return secs


def merge_rule_sources(explicit_paths, lib, lists=None):
    secs = collections.OrderedDict()
    seen = set()
    for p in explicit_paths:
        if not os.path.exists(p):
            continue
        ap = os.path.abspath(p).lower()
        seen.add(ap)
        if ap.endswith('.mix'):
            arc = MixArchive(open(p, 'rb').read(), p)
            for nm in ('RULES.INI', 'FIRESTRM.INI'):
                raw = arc.get(nm)
                if raw:
                    parse_ini_text(raw.decode('latin-1', errors='replace'), secs, lists)
        else:
            parse_ini_text(open(p, encoding='latin-1').read(), secs, lists)
    has_vehicles = bool(lists.get('VehicleTypes')) if lists is not None else ('VehicleTypes' in secs)
    if not explicit_paths or not has_vehicles:
        for nm in ('RULES.INI', 'FIRESTRM.INI'):
            txt, _src = lib.read_ini_text(nm)
            if txt:
                parse_ini_text(txt, secs, lists)
    for ov in ('YRPARITY.INI', 'HTOL.INI', 'DROPSHIP.INI', 'TSPIKE.INI'):
        txt, src = lib.read_ini_text(ov)
        if txt and (not src or os.path.abspath(src).lower() not in seen):
            parse_ini_text(txt, secs, lists)
    # Mirror SidebarCounterparts (MCV=NMCV, LPST=NLPST, MOBWARG=MOBWARN) cloned in code/rules.cpp.
    if lists is not None and 'VehicleTypes' in lists:
        for base, alt in secs.get('SidebarCounterparts', {}).items():
            if base in lists['VehicleTypes'] and alt and alt not in lists['VehicleTypes']:
                lists['VehicleTypes'].append(alt)
                if base in secs:
                    merged = dict(secs[base])
                    merged.update(secs.get(alt, {}))
                    secs[alt] = merged
    return secs


def merge_art_sources(explicit_paths, lib):
    art = collections.OrderedDict()
    seen = set()
    has_base_art = any(os.path.basename(p).upper() == 'ART.INI' and os.path.isfile(p) for p in explicit_paths)
    if not has_base_art:
        for nm in ('ART.INI', 'ARTFS.INI'):
            txt, _src = lib.read_ini_text(nm)
            if txt:
                parse_ini_text(txt, art, upper_sections=True)
    for p in explicit_paths:
        if os.path.isfile(p):
            seen.add(os.path.abspath(p).lower())
            parse_ini_text(open(p, encoding='latin-1').read(), art, upper_sections=True)
    for extra in ('art.ini', 'YRPARITY.INI', 'HTOL.INI', 'DROPSHIP.INI', 'TSPIKE.INI'):
        txt, src = lib.read_ini_text(extra)
        if txt and (not src or os.path.abspath(src).lower() not in seen):
            parse_ini_text(txt, art, upper_sections=True)
    return art
