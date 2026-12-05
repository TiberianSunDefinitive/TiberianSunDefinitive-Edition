"""Check that no stock map holds a tile number the generated tile sets take.

Reads every entry of every stock archive (and the loose maps in the game folder) that carries an [IsoMapPack5],
decodes its cells and reports, per theatre, the highest tile number in use and every cell whose tile number lies
at or above the theatre's stock tile count (the numbers a generated set or its placeholders could take).
Tile number 0xFFFF and -1 mean "no tile" and are not counted.

Run: py -I scan_stock_maps.py [first generated tile temperate] [first generated tile snow] [count]
"""
import sys, os, glob, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata


def maps():
    seen = set()
    for label, m in tsdata.mixes():
        for fid, (off, size) in m.entries.items():
            blob = m.data[off:off + size]
            if b'[IsoMapPack5]' in blob:
                h = hashlib.sha1(blob).hexdigest()
                if h in seen:
                    continue
                seen.add(h)
                yield '%s:%08X' % (label, fid), blob.decode('latin1')
    for pat in ('*.map', '*.mpr', 'Maps/*.map', 'Maps/*.mpr', 'Maps/*/*.map', 'Maps/*/*.mpr'):
        for p in glob.glob(os.path.join(tsdata.GAME_DIR, pat)):
            blob = open(p, 'rb').read()
            if b'[IsoMapPack5]' in blob:
                h = hashlib.sha1(blob).hexdigest()
                if h in seen:
                    continue
                seen.add(h)
                yield os.path.relpath(p, tsdata.GAME_DIR), blob.decode('latin1')


def main():
    stock = {n: tsdata.theatre(n).tile_count for n in ('TEMPERATE', 'SNOW')}
    first = {'TEMPERATE': int(sys.argv[1]) if len(sys.argv) > 1 else stock['TEMPERATE'],
             'SNOW': int(sys.argv[2]) if len(sys.argv) > 2 else stock['SNOW']}
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 64
    total = 0
    cells_total = 0
    bad_maps = []
    highest = {'TEMPERATE': -1, 'SNOW': -1}
    per_theatre = {'TEMPERATE': 0, 'SNOW': 0}
    for name, text in maps():
        ini = tsdata.parse_ini(text)
        theatre = ini.get('Map', {}).get('Theater', 'TEMPERATE').upper()
        if theatre not in stock:
            theatre = 'TEMPERATE'
        try:
            cells = tsdata.map_cells(text)
        except Exception as e:
            print('UNREADABLE', name, e)
            bad_maps.append(name)
            continue
        total += 1
        per_theatre[theatre] += 1
        cells_total += len(cells)
        over = [c for c in cells if c[2] not in (0xFFFF, -1) and c[2] >= stock[theatre]]
        hit = [c for c in over if first[theatre] <= c[2] < first[theatre] + count]
        mx = max([c[2] for c in cells if c[2] not in (0xFFFF, -1)] or [-1])
        highest[theatre] = max(highest[theatre], mx)
        if over:
            print('%-40s %-9s cells %6d  tiles at or above stock count: %d (numbers %s)%s' % (
                name, theatre, len(cells), len(over), sorted(set(c[2] for c in over))[:12],
                '  IN THE GENERATED RANGE: %d' % len(hit) if hit else ''))
            if hit:
                bad_maps.append(name)
    print('maps read: %d (temperate %d, snow %d), cells: %d' % (total, per_theatre['TEMPERATE'], per_theatre['SNOW'], cells_total))
    for t in ('TEMPERATE', 'SNOW'):
        print('%s: stock tiles 0..%d, highest tile number on any map %d, generated range %d..%d' % (
            t, stock[t] - 1, highest[t], first[t], first[t] + count - 1))
    print('RESULT:', 'no stock map cell holds a tile number in the generated range' if not bad_maps else 'FAILED for %s' % bad_maps)
    return 1 if bad_maps else 0


if __name__ == '__main__':
    sys.exit(main())
