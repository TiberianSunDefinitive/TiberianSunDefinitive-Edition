"""RefPack (EA 'QFS', header 0x10FB) decompressor. Pure python, read only."""
import struct

def decompress(data):
    flags, sig = data[0], data[1]
    if sig != 0xFB or (flags & 0x3E) != 0x10:
        raise ValueError("not RefPack: %02x%02x" % (flags, sig))
    p = 2
    if flags & 0x01:            # compressed size present
        p += 4 if flags & 0x80 else 3
    n = 4 if flags & 0x80 else 3
    size = int.from_bytes(data[p:p+n], "big"); p += n
    out = bytearray()
    ln = len(data)
    while p < ln:
        b = data[p]; p += 1
        if b < 0x80:                      # 2-byte command
            b2 = data[p]; p += 1
            lit = b & 3
            ref = ((b & 0x60) << 3) + b2 + 1
            cnt = ((b & 0x1C) >> 2) + 3
        elif b < 0xC0:                    # 3-byte command
            b2, b3 = data[p], data[p+1]; p += 2
            lit = b2 >> 6
            ref = ((b2 & 0x3F) << 8) + b3 + 1
            cnt = (b & 0x3F) + 4
        elif b < 0xE0:                    # 4-byte command
            b2, b3, b4 = data[p], data[p+1], data[p+2]; p += 3
            lit = b & 3
            ref = ((b & 0x10) << 12) + (b2 << 8) + b3 + 1
            cnt = ((b & 0x0C) << 6) + b4 + 5
        elif b < 0xFC:                    # literal run only
            lit = ((b & 0x1F) << 2) + 4
            ref = 0; cnt = 0
        else:                             # stop code, 0-3 trailing literals
            lit = b & 3
            out += data[p:p+lit]; p += lit
            break
        if lit:
            out += data[p:p+lit]; p += lit
        if cnt:
            s = len(out) - ref
            if ref >= cnt:
                out += out[s:s+cnt]
            else:
                for i in range(cnt):
                    out.append(out[s+i])
    if len(out) != size:
        raise ValueError("size mismatch %d != %d" % (len(out), size))
    return bytes(out)
