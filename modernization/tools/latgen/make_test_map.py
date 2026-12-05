"""Make test maps for the generated ground pieces from a stock skirmish map (read only; writes a new file).

Run: py -I make_test_map.py <stock map> <out map> [first generated tile, default 1050]

It finds three flat blocks of plain clear ground with nothing on them near the middle of the map, turns each
into stock green and paints one sample in each:
  A  a ragged blob of the generated ground (tile <first>, the "Sand/Green LAT" plain tile) in a field of stock green;
  B  a blob of stock sand with a ring of the generated ground round it, in stock green;
  C  a blob of stock sand in stock green (what the stock pieces give: a clear fringe on both), for comparison.
The game picks the pieces at load (CellClass::Fixup_LAT). It prints the cell at the middle of each sample.
The test map's overlays (Tiberium, walls, bridges) are removed so nothing covers the samples.
"""
import sys, os, base64, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata

SAND, GREEN = 535, 626


def lzo_literal(data):
    """An LZO1X stream that stores `data` as one literal run."""
    n = len(data)
    if n == 0:
        return b'\x11\x00\x00'
    if n <= 238:
        return bytes([n + 17]) + data + b'\x11\x00\x00'
    out = bytearray([0])
    rest = n - 18
    k = (rest - 1) // 255
    out += b'\x00' * k
    out.append(rest - 255 * k)
    return bytes(out) + data + b'\x11\x00\x00'


def pack_cells(cells, tail):
    raw = bytearray()
    for x, y, tile, sub, level, ice in cells:
        raw += struct.pack('<hhiBBB', x, y, tile, sub, level, ice)
    raw += tail
    out = bytearray()
    for i in range(0, len(raw), 8192):
        chunk = bytes(raw[i:i + 8192])
        comp = lzo_literal(chunk)
        assert tsdata.lzo1x_decompress(comp) == chunk
        out += struct.pack('<HH', len(comp), len(chunk)) + comp
    b64 = base64.b64encode(bytes(out)).decode('ascii')
    lines = ['%d=%s' % (i // 70 + 1, b64[i:i + 70]) for i in range(0, len(b64), 70)]
    return '\r\n'.join(lines)


def cells_with_ice(text):
    ini = tsdata.parse_ini(text)
    sec = ini['IsoMapPack5']
    data = base64.b64decode(''.join(sec[k] for k in sorted(sec, key=lambda k: int(k))))
    raw = bytearray()
    ip = 0
    while ip + 4 <= len(data):
        csize, usize = struct.unpack_from('<HH', data, ip); ip += 4
        raw += tsdata.lzo1x_decompress(data[ip:ip + csize]); ip += csize
    count = len(raw) // 11
    # What follows the last whole record is the pack's end mark (a cell number that names no cell).
    return [list(struct.unpack_from('<hhiBBB', raw, i * 11)) for i in range(count)], bytes(raw[count * 11:])


def occupied_cells(ini):
    """Cells that hold a terrain object, an overlay cannot be read here; structures, units and waypoints are added."""
    occ = set()
    for sec, xi, yi in (('Structures', 3, 4), ('Units', 3, 4), ('Infantry', 3, 4)):
        for v in ini.get(sec, {}).values():
            p = v.split(',')
            try:
                x, y = int(p[xi]), int(p[yi])
            except Exception:
                continue
            for dx in range(-1, 5):
                for dy in range(-1, 5):
                    occ.add((x + dx, y + dy))
    for sec in ('Terrain', 'Waypoints'):
        for k, v in ini.get(sec, {}).items():
            try:
                n = int(k) if sec == 'Terrain' else int(v)
            except Exception:
                continue
            x, y = n % 1000, n // 1000
            for dx in range(-1, 2):
                for dy in range(-1, 2):
                    occ.add((x + dx, y + dy))
    return occ


def blob(cx, cy, r, seed):
    """A ragged round patch of cells."""
    out = set()
    state = seed
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            state = (state * 1103515245 + 12345) & 0x7FFFFFFF
            wob = ((state >> 16) % 100) / 100.0 - 0.5
            if dx * dx + dy * dy <= (r - 0.6 + wob * 1.6) ** 2:
                out.add((cx + dx, cy + dy))
    return out


def main():
    src, dst = sys.argv[1], sys.argv[2]
    first = int(sys.argv[3]) if len(sys.argv) > 3 else 1050
    text = open(src, 'rb').read().decode('latin1')
    ini = tsdata.parse_ini(text)
    cells, tail = cells_with_ice(text)
    print('end mark bytes', tail.hex())
    by = {(c[0], c[1]): c for c in cells}
    occ = occupied_cells(ini)

    def free(x, y, level):
        c = by.get((x, y))
        return c is not None and c[2] in (0, 0xFFFF, -1) and c[4] == level and (x, y) not in occ

    # Three free blocks of clear ground, each at one height, as near the middle of the map as can be found.
    N = 13
    xs = [c[0] for c in cells]
    ys = [c[1] for c in cells]
    mx, my = (min(xs) + max(xs)) // 2, (min(ys) + max(ys)) // 2
    blocks = []
    for c in sorted(cells, key=lambda c: (c[0] - mx) ** 2 + (c[1] - my) ** 2):
        x0, y0, level = c[0], c[1], c[4]
        if any(abs(x0 - bx) < N + 2 and abs(y0 - by_) < N + 2 for bx, by_, _ in blocks):
            continue
        if all(free(x0 + dx, y0 + dy, level) for dx in range(N) for dy in range(N)):
            blocks.append((x0, y0, level))
            if len(blocks) == 3:
                break
    if len(blocks) < 3:
        print('only %d free blocks of %d x %d clear cells found' % (len(blocks), N, N))
        return 1
    mids = []
    for x0, y0, level in blocks:
        for dx in range(N):
            for dy in range(N):
                c = by[(x0 + dx, y0 + dy)]
                c[2], c[3] = GREEN, 0
        mids.append((x0 + N // 2, y0 + N // 2))
    # A: the generated ground alone.
    for (x, y) in blob(mids[0][0], mids[0][1], 4, 7):
        by[(x, y)][2] = first
    # B: stock sand inside, a ring of the generated ground round it.
    inner = blob(mids[1][0], mids[1][1], 3, 11)
    ring = set()
    for (x, y) in inner:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if (x + dx, y + dy) not in inner:
                    ring.add((x + dx, y + dy))
    for (x, y) in inner:
        by[(x, y)][2] = SAND
    for (x, y) in ring:
        by[(x, y)][2] = first
    # C: stock sand straight in stock green.
    for (x, y) in blob(mids[2][0], mids[2][1], 4, 23):
        by[(x, y)][2] = SAND
    for name, m, blk in zip('ABC', mids, blocks):
        print('sample %s centre cell %d,%d height %d' % (name, m[0], m[1], blk[2]))

    packed = pack_cells([tuple(c) for c in cells], tail)
    a = text.index('[IsoMapPack5]')
    b = text.find('\n[', a + 5)
    out = text[:a] + '[IsoMapPack5]\r\n' + packed + '\r\n\r\n' + (text[b + 1:] if b >= 0 else '')
    # The test map carries no overlays (Tiberium, walls, bridges), so nothing covers the samples.
    for sec in ('[OverlayPack]', '[OverlayDataPack]'):
        i = out.find(sec)
        if i >= 0:
            j = out.find('\n[', i + 5)
            out = out[:i] + (out[j + 1:] if j >= 0 else '')
    check = tsdata.map_cells(out)
    assert len(check) == len(cells)
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    open(dst, 'wb').write(out.encode('latin1'))
    print('wrote', dst, 'cells', len(cells), 'generated-ground cells', sum(1 for c in check if c[2] == first))
    return 0


if __name__ == '__main__':
    sys.exit(main())
