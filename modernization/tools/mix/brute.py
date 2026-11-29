import sys, itertools, zlib
targets = {0xAC302C49, 0xB97DBEB0, 0x39A39723, 0x7B305243, 0x82E4C87F, 0x9178E381, 0x9F806782, 0xE144C02C, 0xE689F448,
           0xEFF4910C, 0x1EFC00D9, 0x55CF6286, 0x5E6EFE0E, 0x66CDABC2, 0x686584AC, 0x75EC7B4C, 0x7B67F207, 0xF4F38B70}
def tsid(name):
    name = name.encode()
    l = len(name); a = l >> 2 << 2
    if l & 3:
        name += bytes([l - a]); name += bytes([name[a]]) * (3 - (l & 3))
    return zlib.crc32(name) & 0xFFFFFFFF
al = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
for suffix in ('ICON.SHP',):
    for n in (2, 3, 4):
        for t in itertools.product(al, repeat=n):
            s = ''.join(t) + suffix
            if tsid(s) in targets: print('HIT', s, '%08X' % tsid(s), flush=True)
al2 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_'
for n in range(1, 6):
    for t in itertools.product(al2, repeat=n):
        s = ''.join(t) + '.SHP'
        if tsid(s) in targets: print('HIT', s, '%08X' % tsid(s), flush=True)
print('done')
