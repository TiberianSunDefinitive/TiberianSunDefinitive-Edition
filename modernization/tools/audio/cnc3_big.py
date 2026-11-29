"""Minimal reader for EA BIG4 archives (Command & Conquer 3). Read only."""
import struct, os

def read_index(path):
    """Returns list of (name, offset, size). BIG4: 'BIG4', u32 LE archive size, u32 BE entry count,
    u32 BE index end, then per entry: u32 BE offset, u32 BE size, NUL-terminated name."""
    with open(path, "rb") as f:
        hdr = f.read(16)
        if hdr[:4] not in (b"BIG4", b"BIGF"):
            raise ValueError("not a BIG archive: %s %r" % (path, hdr[:4]))
        count, idx_end = struct.unpack(">II", hdr[8:16])
        raw = f.read(idx_end - 16 + 8)
    out, p = [], 0
    for _ in range(count):
        off, size = struct.unpack(">II", raw[p:p+8]); p += 8
        e = raw.index(b"\0", p)
        out.append((raw[p:e].decode("latin-1"), off, size)); p = e + 1
    return out
