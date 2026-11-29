import struct, base64
from Crypto.Cipher import Blowfish
PUB = base64.b64decode("AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V")
print(PUB.hex(), len(PUB))
d = open(r'C:\Westwood\SUN\TIBSUN.MIX', 'rb').read(2000)
src = d[4:84]
def swap(b): return b''.join(b[i:i+4][::-1] for i in range(0, len(b), 4))
for modend in ('big', 'little'):
    N = int.from_bytes(PUB[2:42], modend)
    a = (N.bit_length() - 1) // 8
    for inend in ('little', 'big'):
        for outend in ('little', 'big'):
            out = b''
            for i in range(0, 80, a + 1):
                blk = src[i:i+a+1]
                if len(blk) < a + 1: break
                v = pow(int.from_bytes(blk, inend), 0x10001, N)
                out += v.to_bytes(a, outend) if v.bit_length() <= a*8 else b'\xff'*a
            key = out[:56]
            for sw in (True, False):
                c = Blowfish.new(key, Blowfish.MODE_ECB)
                blk = d[84:92]
                dec = swap(c.decrypt(swap(blk))) if sw else c.decrypt(blk)
                cnt, size = struct.unpack_from('<HI', dec, 0)
                print(modend, inend, outend, sw, a, cnt, size)
