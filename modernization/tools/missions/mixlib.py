"""Minimal MIX reader (TS/RA2 format, Blowfish-encrypted headers) using pycryptodome."""
import base64, struct, zlib, os
from Crypto.Cipher import Blowfish

_raw = base64.b64decode("AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V")
_N = int.from_bytes(_raw[2:2 + _raw[1]], 'big')
_E = 0x10001


def _swap(b):
    return b''.join(b[i:i + 4][::-1] for i in range(0, len(b), 4))


def mix_id(name):
    name = name.upper()
    l = len(name)
    a = l >> 2 << 2
    if l & 3:
        name += chr(l - a)
        name += name[a] * (3 - (l & 3))
    return zlib.crc32(name.encode('latin1')) & 0xffffffff


class Mix:
    def __init__(self, path):
        self.path = path
        data = open(path, 'rb').read()
        self.data = data
        flags, = struct.unpack_from('<I', data, 0)
        if flags & 0x20000:
            ks = data[4:84]
            key = b''
            for i in range(0, 80, 40):
                m = pow(int.from_bytes(ks[i:i + 40], 'little'), _E, _N)
                key += m.to_bytes(39, 'little')
            key = key[:56]
            bf = Blowfish.new(key, Blowfish.MODE_ECB)
            d = bf.decrypt
            first = d(data[84:92])
            count, size = struct.unpack_from('<HI', first, 0)
            hl = 6 + 12 * count
            padded = (hl + 7) & ~7
            hdr = d(data[84:84 + padded])
            body = 84 + padded
        else:
            count, size = struct.unpack_from('<HI', data, 4)
            hdr = data[4:10 + 12 * count]
            body = 10 + 12 * count
        self.entries = {}
        for i in range(count):
            fid, off, sz = struct.unpack_from('<III', hdr, 6 + 12 * i)
            self.entries[fid] = (body + off, sz)
        self.count = count

    def get(self, name):
        e = self.entries.get(mix_id(name))
        return None if e is None else self.data[e[0]:e[0] + e[1]]

    def has(self, name):
        return mix_id(name) in self.entries


ROOT = r'C:\Westwood\SUN'
ORDER = ['patch.mix', 'expand01.mix', 'maps03.mix', 'MAPS01.MIX', 'MAPS02.MIX', 'multi.mix', 'TIBSUN.MIX',
         'sidecd01.mix', 'sidecd02.mix', 'e01scd01.mix', 'e01scd02.mix']


class Nested(Mix):
    def __init__(self, parent, name):
        self.path = parent.path + '>' + name
        self.data = parent.get(name)
        data = self.data
        flags, = struct.unpack_from('<I', data, 0)
        # reuse constructor logic by temporarily faking a file: copy of __init__ body
        self._parse(data)

    def _parse(self, data):
        flags, = struct.unpack_from('<I', data, 0)
        if flags & 0x20000:
            ks = data[4:84]
            key = b''
            for i in range(0, 80, 40):
                m = pow(int.from_bytes(ks[i:i + 40], 'little'), _E, _N)
                key += m.to_bytes(39, 'little')
            key = key[:56]
            bf = Blowfish.new(key, Blowfish.MODE_ECB)
            first = bf.decrypt(data[84:92])
            count, size = struct.unpack_from('<HI', first, 0)
            hl = 6 + 12 * count
            padded = (hl + 7) & ~7
            hdr = bf.decrypt(data[84:84 + padded])
            body = 84 + padded
        else:
            count, size = struct.unpack_from('<HI', data, 4)
            hdr = data[4:10 + 12 * count]
            body = 10 + 12 * count
        self.entries = {}
        for i in range(count):
            fid, off, sz = struct.unpack_from('<III', hdr, 6 + 12 * i)
            self.entries[fid] = (body + off, sz)
        self.count = count


def load_all():
    """Return an ordered list of (label, Mix) searched first-to-last, mirroring engine priority."""
    out = []
    top = {}
    for f in ORDER:
        try:
            top[f] = Mix(os.path.join(ROOT, f))
        except Exception:
            pass
    return top
