"""Report whether a PDB belongs to an executable.

Usage: py -I pdbmatch.py Game.exe Game.pdb

Compares the CodeView GUID and age in the executable's debug directory with the
GUID in the PDB's information stream and the age in its debug-information
stream. Exit code 0 on a match, 1 on a mismatch, 2 when either file cannot be
read as expected.
"""
import struct
import sys
import uuid


def exe_guid(path):
    with open(path, "rb") as f:
        data = f.read()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("not a PE file")
    sections = struct.unpack_from("<H", data, pe + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    dirs = opt + (96 if magic == 0x10B else 112)
    debug_rva, debug_size = struct.unpack_from("<II", data, dirs + 6 * 8)
    table = opt + opt_size

    def offset(rva):
        for i in range(sections):
            vsize, vaddr, rsize, raw = struct.unpack_from("<IIII", data, table + i * 40 + 8)
            if vaddr <= rva < vaddr + max(vsize, rsize):
                return raw + rva - vaddr
        raise ValueError("rva outside sections")

    base = offset(debug_rva)
    for i in range(debug_size // 28):
        kind, size, _, raw = struct.unpack_from("<IIII", data, base + i * 28 + 12)
        if kind == 2 and data[raw:raw + 4] == b"RSDS":
            age = struct.unpack_from("<I", data, raw + 20)[0]
            return uuid.UUID(bytes_le=data[raw + 4:raw + 20]), age
    raise ValueError("no CodeView record")


def pdb_guid(path):
    with open(path, "rb") as f:
        head = f.read(56)
        if not head.startswith(b"Microsoft C/C++ MSF 7.00"):
            raise ValueError("not an MSF 7 PDB")
        block, _, _, dir_bytes, _, map_block = struct.unpack_from("<IIIIII", head, 32)

        def read_block(index):
            f.seek(index * block)
            return f.read(block)

        dir_blocks = -(-dir_bytes // block)
        indexes = struct.unpack_from("<%dI" % dir_blocks, read_block(map_block))
        directory = b"".join(read_block(i) for i in indexes)[:dir_bytes]
        count = struct.unpack_from("<I", directory)[0]
        sizes = struct.unpack_from("<%dI" % count, directory, 4)
        def blocks_of(size):
            return 0 if size == 0xFFFFFFFF else -(-size // block)

        def first_block(stream):
            pos = 4 + 4 * count + 4 * sum(blocks_of(s) for s in sizes[:stream])
            return read_block(struct.unpack_from("<I", directory, pos)[0])

        # An incremental link keeps the GUID and raises the age, so both must agree.
        # The executable records the age of the debug-information stream (stream 3).
        info = first_block(1)
        dbi_age = struct.unpack_from("<I", first_block(3), 8)[0]
        return uuid.UUID(bytes_le=info[12:28]), dbi_age


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    try:
        a = exe_guid(sys.argv[1])
        b = pdb_guid(sys.argv[2])
    except (OSError, ValueError, struct.error) as e:
        print("ERROR:", e)
        return 2
    print("exe", a[0], "age", a[1])
    print("pdb", b[0], "age", b[1])
    print("MATCH" if a == b else "MISMATCH")
    return 0 if a == b else 1


if __name__ == "__main__":
    sys.exit(main())
