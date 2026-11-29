"""Checks a pure-Python port of the six voxel drawers against the engine's recorded golden hashes
(OpenTS-src/tests/voxeldraw/voxelgolden.h, generated from the original assembly). Same generator as
voxeldraw.cpp, same 262144 byte buffer, FNV-1a hash.   Run:  python -I golden.py
This proves the walk order, 8.8 fixed point stepping, 16 bit wrap, two-pixel splat, overdraw order and
the forward/reverse span parsing that voxcore.py vectorises.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import re, sys
import numpy as np

HDR = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\tests\\voxeldraw\\voxelgolden.h')
M32 = 0xFFFFFFFF


class Gen:
    def __init__(self, seed):
        self.s = seed & M32

    def next(self):
        self.s = (self.s * 1103515245 + 12345) & M32
        return self.s >> 8


def build_layer(seed, columns, zsize, withnormals):
    g = Gen(seed)
    starts = [0xFFFFFFFF] * columns; ends = [0xFFFFFFFF] * columns
    data = bytearray(65536); at = 0
    for i in range(columns):
        if g.next() % 8 == 0:
            continue
        starts[i] = at
        remaining = zsize
        while remaining > 0:
            skip = g.next() % remaining; remaining -= skip
            run = 1 + g.next() % remaining; remaining -= run
            data[at] = skip; at += 1
            data[at] = run; at += 1
            for v in range(run):
                data[at] = 1 + g.next() % 254; at += 1
                if withnormals:
                    data[at] = g.next() % 244; at += 1
            data[at] = run; at += 1
        ends[i] = at - 1
    for i in range(768):
        g.next()                       # VoxelRGBColors: not used by the drawers
    trans = [[g.next() & 0xFF for j in range(256)] for i in range(32)]
    ntt = [g.next() % 32 for i in range(256)]
    return starts, ends, data, trans, ntt


def draw(which, starts, ends, data, trans, ntt, buf):
    XS = YS = 4; ZS = 8
    T = [(64 + i * 16, 48 + i * 8) for i in range(4)]
    reverse = which in (1, 3, 5)
    normals = which < 4
    lighting = which in (2, 3)
    # Fill_Delta_Table: cumulative z steps as 16 bit
    zt = [(0, 0)] * 256
    cx, cy = 0, 0
    for z in range(1, ZS):
        cx = (cx + T[3][0]) & 0xFFFF; cy = (cy + T[3][1]) & 0xFFFF
        zt[z] = (cx, cy)
    spans = ends if reverse else starts
    px, py = T[0]
    start_index = 24
    for y in range(YS):
        base_index = start_index; row_x, row_y = px, py
        for x in range(XS):
            off = spans[start_index]; col_x, col_y = px, py
            if off != 0xFFFFFFFF:
                p = off; remaining = ZS
                while remaining:
                    if not reverse:
                        delta = data[p]; p += 1
                        px = (px + zt[delta][0]) & 0xFFFF; py = (py + zt[delta][1]) & 0xFFFF
                        remaining -= delta
                        run = data[p]; p += 1
                    else:
                        run = data[p]; p -= 1
                    if run:
                        remaining -= run
                        while run:
                            if not reverse:
                                c = data[p]; p += 1
                                n = 0
                                if normals:
                                    n = data[p]; p += 1
                            else:
                                n = 0
                                if normals:
                                    n = data[p]; p -= 1
                                c = data[p]; p -= 1
                            if lighting:
                                c = trans[ntt[n]][c]
                            idx = (px >> 8) | (py & 0xFF00)
                            buf[idx] = c
                            if normals:               # Draw_Voxel_Regular / _Reverse (no normals) cover a single byte
                                buf[idx + 1] = c
                            px = (px + T[3][0]) & 0xFFFF; py = (py + T[3][1]) & 0xFFFF
                            run -= 1
                    if not reverse:
                        p += 1
                    else:
                        p -= 1
                        delta = data[p]; p -= 1
                        px = (px + zt[delta][0]) & 0xFFFF; py = (py + zt[delta][1]) & 0xFFFF
                        remaining -= delta
            px = (col_x + T[1][0]) & 0xFFFF; py = (col_y + T[1][1]) & 0xFFFF
            start_index += 1
        px = (row_x + T[2][0]) & 0xFFFF; py = (row_y + T[2][1]) & 0xFFFF
        start_index = 4 + base_index


def fnv(buf):
    """FNV-1a over the whole buffer; runs of zero bytes are folded with a modular power."""
    P = 1099511628211; M = 0xFFFFFFFFFFFFFFFF
    h = 1469598103934665603
    last = 0
    for i in np.flatnonzero(np.frombuffer(bytes(buf), dtype=np.uint8)).tolist():
        gap = i - last
        if gap:
            h = (h * pow(P, gap, 1 << 64)) & M
        h ^= buf[i]
        h = (h * P) & M
        last = i + 1
    gap = len(buf) - last
    if gap:
        h = (h * pow(P, gap, 1 << 64)) & M
    return h


def main():
    cases = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'\{(\d+), (\d+)u, (\d+)ULL\}', open(HDR).read())]
    bad = 0
    for which, seed, want in cases:
        starts, ends, data, trans, ntt = build_layer(seed, 64, 8, which < 4)
        buf = bytearray(262144)
        draw(which, starts, ends, data, trans, ntt, buf)
        got = fnv(buf)
        if got != want:
            bad += 1
            print('MISMATCH which', which, 'seed', seed, 'want', want, 'got', got)
    print(f'golden: {len(cases)} cases, {bad} mismatches')
    return bad


if __name__ == '__main__':
    sys.exit(1 if main() else 0)
