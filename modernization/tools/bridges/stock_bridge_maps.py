"""Test maps with the stock bridges of campaign maps, for their fall and repair:  py -I stock_bridge_maps.py DST"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'latgen')); sys.path.insert(0, os.path.join(HERE, '..', 'halfcliff'))
import highbridge_ref as H, make_test_map as mt
from make_map import drop_sections, DROP, SRC
from narrow_high_maps import pack
T = H.T
def make(src, name, near, dst, ice=False):
    raw = T.read(src).decode('latin1'); ini = T.parse_ini(raw); ms = ini['Map']; th = ms['Theater'].strip().upper(); t = T.theatre(th); cells, tail = mt.cells_with_ice(raw); ov = H.pack(ini, 'OverlayPack'); od = H.pack(ini, 'OverlayDataPack')
    W = t.first_tile('WaterSet')
    if ice: cells = [tuple([c[0], c[1], t.first_tile('Ice1Set'), 0]+list(c[4:])) if W <= c[2] < W+14 else c for c in cells]
    by = {(c[0], c[1]): c for c in cells}; flat = lambda x, y: all((x+i, y+j) in by and by[x+i, y+j][4] == by[x, y][4] and by[x+i, y+j][2] in (0, -1, 65535, 0xFFFFFFFF) and ov[(y+j)*512+x+i] == 255 for i in range(-1, 2) for j in range(-1, 2))
    spots = sorted((abs(x-near[0])+abs(y-near[1]), x, y) for x, y in by if 8 < abs(x-near[0])+abs(y-near[1]) < 60); ways = []
    for _, x, y in spots:
        if flat(x, y) and all(abs(x-a)+abs(y-b) > 14 for a, b in ways): ways.append((x, y))
        if len(ways) == 2: break
    base = open(os.path.join(T.GAME_DIR, SRC), 'rb').read().decode('latin1'); a = base.index('[IsoMapPack5]'); b = base.find('\n[', a+5); o = base[:a]+'[IsoMapPack5]\r\n'+mt.pack_cells(cells, tail)+'\r\n\r\n'+(base[b+1:] if b >= 0 else '')
    o = drop_sections(o, DROP+('Waypoints',)).replace('Name=Pit Or Plateau', 'Name='+name)
    if src == 'NOD8A.MAP': ms = dict(ms, LocalSize='2,6,56,98')      # the mission opens its lower half later
    for q in ('Size', 'LocalSize'): o = re.sub(r'(?m)^%s=.*$' % q, q+'='+ms[q]+'\r', o)
    o = re.sub(r'(?m)^Theater=.*$', 'Theater='+th+'\r', o); o = o.rstrip()+'\r\n\r\n[Waypoints]\r\n'+''.join('%d=%d\r\n' % (i, y*1000+x) for i, (x, y) in enumerate(ways))+'\r\n[OverlayPack]\r\n'+pack(ov)+'\r\n\r\n[OverlayDataPack]\r\n'+pack(od)+'\r\n'
    open(os.path.join(dst, name+'.map'), 'wb').write(o.encode('latin1')); near_ov = sorted({(v, i % 512, i//512) for i, v in enumerate(ov) if v in (24, 25, 59, 60) and abs(i % 512-near[0])+abs(i//512-near[1]) < 16})
    print(name, th, 'starts', ways, 'decks', [(v, x, y, 'wet' if W <= by[x, y][2] < W+14 else by[x, y][2]) for v, x, y in near_ov])
if __name__ == '__main__':
    d = sys.argv[1]
    make('NOD2A.MAP', 'st_road_ew_tem', (40, 57), d); make('NOD2A.MAP', 'st_low_ew_tem', (90, 68), d)
    make('NOD10A.MAP', 'st_road_ns_sno', (140, 125), d); make('NOD10A.MAP', 'st_road_ns_ice', (140, 125), d, True)
    make('GDI3A.MAP', 'st_rail_ew_tem', (83, 64), d); make('NOD8A.MAP', 'st_rail_ns_sno', (96, 101), d)
    make('NOD8A.MAP', 'st_low_ew_ice', (109, 98), d, True)
