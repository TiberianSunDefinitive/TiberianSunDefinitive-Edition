"""Make a test map for ground on slopes from a stock skirmish map (read only; writes a new file).

Run: py -I make_slope_test_map.py <stock map> <out map> <centre x> <centre y> [radius, default 9] [first slope tile, default 1066]

Around the centre cell it paints four quadrants of the square of `radius` cells ("flat ground": clear ground and the
stock rough, sand and grass tiles and pieces, all repainted as one plain ground):
  NW  flat ground -> stock sand; stock slopes left as they are (the picture lays sand on them by itself);
  NE  flat ground -> stock sand; stock slopes -> the placed "Sand Slopes" set (tile <first> + ramp type - 1);
  SW  flat ground -> stock sand; stock slopes -> the placed "Green Slopes" set (<first> + 20 + ramp type - 1):
      a placed slope wins over the sand the picture would lay;
  SE  flat ground -> stock grass; stock slopes left as they are (the picture lays grass on them).
North is up the map's y axis (cell y smaller). Overlays are kept. It prints how many cells each quadrant changed.
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata
import make_test_map as mt


def main():
    src, dst, cx, cy = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
    radius = int(sys.argv[5]) if len(sys.argv) > 5 else 9
    first = int(sys.argv[6]) if len(sys.argv) > 6 else 1066
    th = tsdata.theatre('TEMPERATE')
    g = tsdata.parse_ini(tsdata.read('TEMPERAT.INI').decode('latin1'))['General']
    ramp0 = th.sets[int(g['RampBase'])][3]
    clear0, clear_n = th.sets[int(g['ClearTile'])][3], th.sets[int(g['ClearTile'])][2]
    sand = th.sets[int(g['SandTile'])][3]
    green = th.sets[int(g['GreenTile'])][3]
    # Flat open ground of the stock families (plain tiles and transition pieces) is repainted too.
    open_ranges = [(clear0, clear0 + clear_n)]
    for plain, lat in (('RoughTile', 'ClearToRoughLat'), ('SandTile', 'ClearToSandLat'), ('GreenTile', 'ClearToGreenLat')):
        s0 = th.sets[int(g[plain])]
        l0 = th.sets[int(g[lat])]
        open_ranges += [(s0[3], s0[3] + s0[2]), (l0[3], l0[3] + l0[2])]
    text = open(src, 'rb').read().decode('latin1') if os.path.exists(src) else tsdata.read(os.path.basename(src)).decode('latin1')
    cells, tail = mt.cells_with_ice(text)
    changed = {'NW': 0, 'NE': 0, 'SW': 0, 'SE': 0}
    for c in cells:
        x, y, tile = c[0], c[1], c[2]
        if abs(x - cx) > radius or abs(y - cy) > radius:
            continue
        q = ('N' if y < cy else 'S') + ('W' if x < cx else 'E')
        flat_clear = tile in (-1, 0xFFFF) or any(a <= tile < b for a, b in open_ranges)
        ramp = ramp0 <= tile < ramp0 + 20
        if flat_clear:
            c[2] = green if q == 'SE' else sand
            c[3] = 0
            changed[q] += 1
        elif ramp and q == 'NE':
            c[2] = first + (tile - ramp0)
            changed[q] += 1
        elif ramp and q == 'SW':
            c[2] = first + 20 + (tile - ramp0)
            changed[q] += 1
    packed = mt.pack_cells([tuple(c) for c in cells], tail)
    a = text.index('[IsoMapPack5]')
    b = text.find('\n[', a + 5)
    out = text[:a] + '[IsoMapPack5]\r\n' + packed + '\r\n\r\n' + (text[b + 1:] if b >= 0 else '')
    check = tsdata.map_cells(out)
    assert len(check) == len(cells)
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    open(dst, 'wb').write(out.encode('latin1'))
    print('wrote', dst, 'centre', cx, cy, 'radius', radius, 'changed', changed,
          'placed slope cells', sum(1 for c in check if first <= c[2] < first + 40))
    return 0


if __name__ == '__main__':
    sys.exit(main())
