import base64, struct, zlib, sys, warnings
warnings.filterwarnings('ignore')
try:
    from cryptography.hazmat.decrepit.ciphers.algorithms import Blowfish
except ImportError:
    from cryptography.hazmat.primitives.ciphers.algorithms import Blowfish
from cryptography.hazmat.primitives.ciphers import Cipher, modes
raw = base64.b64decode("AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V")
N = int.from_bytes(raw[2:2+raw[1]], 'big'); E = 0x10001
def swap(b): return b''.join(b[i:i+4][::-1] for i in range(0, len(b), 4))
def mix_id(name):
    name = name.upper(); l = len(name); a = l >> 2 << 2
    if l & 3:
        name += chr(l - a); name += name[a] * (3 - (l & 3))
    return zlib.crc32(name.encode('latin1')) & 0xffffffff
class Mix:
    def __init__(self, data):
        self.data = data
        flags, = struct.unpack_from('<I', data, 0)
        if flags & 0xffff:
            raise ValueError('old format')
        if flags & 0x20000:
            ks = data[4:84]; key = b''
            for i in range(0, 80, 40):
                m = pow(int.from_bytes(ks[i:i+40], 'little'), E, N); key += m.to_bytes(39, 'little')
            key = key[:56]
            dec = Cipher(Blowfish(key), modes.ECB()).decryptor()
            d = lambda b: dec.update(b)
            first = d(data[84:92]); count, size = struct.unpack_from('<HI', first, 0)
            hl = 6 + 12 * count; padded = (hl + 7) & ~7
            hdr = first + d(data[92:84 + padded])
            body = 84 + padded
        else:
            count, size = struct.unpack_from('<HI', data, 4); hdr = data[4:10 + 12 * count]; body = 10 + 12 * count
        self.entries = {}
        for i in range(count):
            fid, off, sz = struct.unpack_from('<III', hdr, 6 + 12 * i)
            self.entries[fid] = (body + off, sz)
        self.count = count
    def get(self, name):
        e = self.entries.get(mix_id(name))
        return None if e is None else self.data[e[0]:e[0]+e[1]]
    def has(self, name): return mix_id(name) in self.entries
