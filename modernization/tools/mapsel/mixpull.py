"""Pulls named files out of an UNENCRYPTED Westwood MIX by name, or byte ranges by offset.
usage: python mixpull.py <mix> <outdir> NAME [NAME...]
       python mixpull.py <mix> <outdir> @offset:size:NAME [...]
       python mixpull.py <mix> --head N <outfile>   (copy the first N bytes)
"""
import os, struct, sys, zlib


def mix_id(name):
    name = name.upper(); l = len(name); a = l >> 2 << 2
    if l & 3:
        name += chr(l - a); name += name[a] * (3 - (l & 3))
    return zlib.crc32(name.encode('latin1')) & 0xffffffff


def main():
    path = sys.argv[1]
    if sys.argv[2] == '--head':
        with open(path, 'rb') as f:
            open(sys.argv[4], 'wb').write(f.read(int(sys.argv[3])))
        return
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    with open(path, 'rb') as f:
        head = f.read(10)
        flags, = struct.unpack_from('<I', head, 0)
        entries = {}
        if not (flags & 0x20000) and (flags & 0xffff) == 0:
            count, size = struct.unpack_from('<HI', head, 4)
            table = f.read(12 * count)
            body = 10 + 12 * count
            for i in range(count):
                fid, off, sz = struct.unpack_from('<III', table, 12 * i)
                entries[fid] = (body + off, sz)
        print('flags', hex(flags), 'entries', len(entries))
        for name in sys.argv[3:]:
            if name.startswith('@'):
                off, sz, nm = name[1:].split(':', 2)
                e = (int(off), int(sz)); name = nm
            else:
                e = entries.get(mix_id(name))
            if e is None:
                print('missing', name); continue
            f.seek(e[0]); open(os.path.join(out, name), 'wb').write(f.read(e[1]))
            print('got', name, e[1])


main()
