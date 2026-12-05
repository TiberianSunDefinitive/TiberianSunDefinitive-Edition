"""HVA (voxel motion) tool.

    py -I hva_tool.py info <file.hva>
    py -I hva_tool.py drop-dup-last <in.hva> <out.hva> [--tol 0.002]

drop-dup-last removes the last frame of a looping HVA when it repeats the first one (every matrix element within
--tol), so the loop does not hold the first pose for an extra step. It refuses when the frames differ.

HVA layout: char Name[16]; u32 Frames; u32 Sections; char SectionName[16] x Sections; then Frames x Sections 3x4
float matrices, frame major.
"""
import struct
import sys


def read_hva(path):
    d = open(path, 'rb').read()
    frames, sections = struct.unpack_from('<II', d, 16)
    names = [d[24 + 16 * i:40 + 16 * i] for i in range(sections)]
    off = 24 + 16 * sections
    mats = []
    for f in range(frames):
        row = []
        for s in range(sections):
            row.append(struct.unpack_from('<12f', d, off))
            off += 48
        mats.append(row)
    if off != len(d):
        raise SystemExit('%s: %d trailing bytes, not a plain HVA' % (path, len(d) - off))
    return d[:16], names, mats


def write_hva(path, head, names, mats):
    out = bytearray(head)
    out += struct.pack('<II', len(mats), len(names))
    for n in names:
        out += n
    for row in mats:
        for m in row:
            out += struct.pack('<12f', *m)
    open(path, 'wb').write(bytes(out))


def frame_diff(a, b):
    return max(abs(x - y) for ma, mb in zip(a, b) for x, y in zip(ma, mb))


def main(argv):
    if len(argv) >= 2 and argv[0] == 'info':
        head, names, mats = read_hva(argv[1])
        print('frames %d sections %d' % (len(mats), len(names)))
        print('sections:', [n.split(b'\0')[0].decode('latin-1') for n in names])
        for f in range(1, len(mats)):
            print('frame %2d vs 0: largest difference %.5f' % (f, frame_diff(mats[f], mats[0])))
        return 0
    if len(argv) >= 3 and argv[0] == 'drop-dup-last':
        tol = 0.002
        if '--tol' in argv:
            tol = float(argv[argv.index('--tol') + 1])
        head, names, mats = read_hva(argv[1])
        if len(mats) < 3:
            raise SystemExit('too few frames')
        diff = frame_diff(mats[-1], mats[0])
        if diff > tol:
            raise SystemExit('last frame differs from the first by %.5f (tolerance %.5f): not a duplicate' % (diff, tol))
        write_hva(argv[2], head, names, mats[:-1])
        print('wrote %s: %d frames (dropped frame %d, largest difference to frame 0 was %.5f)' % (
            argv[2], len(mats) - 1, len(mats) - 1, diff))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
