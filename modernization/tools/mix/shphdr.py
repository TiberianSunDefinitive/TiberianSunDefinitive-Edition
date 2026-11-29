import struct, sys
for p in sys.argv[1:]:
    d = open(p, 'rb').read()
    z, w, h, n = struct.unpack_from('<4H', d, 0)
    bad = 0; nonempty = 0
    for i in range(n):
        x, y, fw, fh, flags, r, g, b, a, zz, off = struct.unpack_from('<4HIBBBBII', d, 8 + i * 24)
        if fw and fh: nonempty += 1
        if off and off >= len(d): bad += 1
    print(p, 'len', len(d), 'zero', z, 'w', w, 'h', h, 'frames', n, 'nonempty', nonempty, 'badoff', bad)
