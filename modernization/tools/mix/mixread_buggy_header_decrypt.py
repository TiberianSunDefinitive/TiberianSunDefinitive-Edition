import struct, sys, zlib, base64
from Crypto.Cipher import Blowfish

PUB = base64.b64decode("AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V")
N = int.from_bytes(PUB[2:2 + PUB[1]], 'big')
E = 0x10001

def tsid(name):
    name = name.upper().encode()
    l = len(name)
    a = l >> 2 << 2
    if l & 3:
        name += bytes([l - a])
        name += bytes([name[a]]) * (3 - (l & 3))
    return zlib.crc32(name) & 0xFFFFFFFF

def swap(b):
    return b''.join(b[i:i+4][::-1] for i in range(0, len(b), 4))

def bf_dec(key, data):
    c = Blowfish.new(key, Blowfish.MODE_ECB)
    return swap(c.decrypt(swap(data)))

def decrypt_key(src):
    a = (N.bit_length() - 1) // 8
    out = b''
    for i in range(0, 80, a + 1):
        blk = src[i:i + a + 1]
        if len(blk) < a + 1:
            break
        v = pow(int.from_bytes(blk, 'little'), E, N)
        out += v.to_bytes(a, 'little')
    return out[:56]

def parse(data):
    flags = struct.unpack_from('<I', data, 0)[0]
    if flags & 0xFFFF:
        count, size = struct.unpack_from('<HI', data, 0)
        hdr = data[6:6 + count * 12]
        body = 6 + count * 12
    elif flags & 0x20000:
        key = decrypt_key(data[4:84])
        first = bf_dec(key, data[84:92])
        count, size = struct.unpack_from('<HI', first, 0)
        hlen = 6 + count * 12
        plen = (hlen + 7) & ~7
        dec = bf_dec(key, data[84:84 + plen])
        hdr = dec[6:6 + count * 12]
        body = 84 + plen
    else:
        count, size = struct.unpack_from('<HI', data, 4)
        hdr = data[10:10 + count * 12]
        body = 10 + count * 12
    ents = {}
    for i in range(count):
        id_, off, sz = struct.unpack_from('<III', hdr, i * 12)
        ents[id_] = data[body + off: body + off + sz]
    return ents

def find(path, names):
    data = open(path, 'rb').read()
    ents = parse(data)
    res = {}
    for n in names:
        if tsid(n) in ents:
            res[n] = ents[tsid(n)]
    for sub in ['LOCAL.MIX', 'CACHE.MIX', 'ECACHE01.MIX', 'ELOCAL01.MIX']:
        if tsid(sub) in ents:
            try:
                se = parse(ents[tsid(sub)])
                for n in names:
                    if tsid(n) in se and n not in res:
                        res[n + '@' + sub] = se[tsid(n)]
            except Exception as ex:
                print('sub fail', sub, ex)
    return res

if __name__ == '__main__':
    out = sys.argv[1]
    for f in ['patch.mix', 'expand01.mix', 'TIBSUN.MIX']:
        r = find('C:\\Westwood\\SUN\\' + f, ['ART.INI', 'ARTFS.INI', 'ARTE.INI'])
        for k, v in r.items():
            print(f, k, len(v))
            open(out + '\\' + f + '_' + k.replace('@', '_'), 'wb').write(v)
