"""List the contents of a Renegade MIX1 archive (always.dat etc.) as TSV: name, offset, size.

Usage: python -I mixlist.py <archive> [out.tsv]
Read-only. Layout: 'MIX1', u32 file-table offset, u32 name-table offset, u32 pad.
File table: u32 count, then count * (u32 crc, u32 offset, u32 size).
Name table: u32 count, then count * (u8 length, name bytes incl. NUL).
"""
import struct
import sys


def read_mix(path):
    with open(path, "rb") as f:
        head = f.read(16)
        if head[:4] != b"MIX1":
            raise SystemExit("not a MIX1 archive")
        table_off, names_off = struct.unpack_from("<II", head, 4)
        f.seek(table_off)
        (count,) = struct.unpack("<I", f.read(4))
        entries = [struct.unpack("<III", f.read(12)) for _ in range(count)]
        f.seek(names_off)
        (ncount,) = struct.unpack("<I", f.read(4))
        names = []
        for _ in range(ncount):
            ln = f.read(1)[0]
            names.append(f.read(ln).rstrip(b"\0").decode("latin-1"))
    return entries, names


def main():
    entries, names = read_mix(sys.argv[1])
    print("entries", len(entries), "names", len(names), file=sys.stderr)
    out = open(sys.argv[2], "w", encoding="utf-8") if len(sys.argv) > 2 else sys.stdout
    # Names are stored sorted by CRC like the file table, so they pair up by index.
    for i, (crc, off, size) in enumerate(entries):
        name = names[i] if i < len(names) else "%08X" % crc
        out.write("%s\t%d\t%d\n" % (name, off, size))
    if out is not sys.stdout:
        out.close()


if __name__ == "__main__":
    main()
