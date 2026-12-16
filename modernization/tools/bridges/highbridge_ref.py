"""Draw a stock elevated road bridge (terrain tiles + BRIDGE overlay) out of a stock map, at game pixels.

  py -I highbridge_ref.py MAP X0 Y0 X1 Y1 OUT.png [scale] [bridge]     'bridge' leaves out every tile that is not of BridgeSet
"""
import base64, os, struct, sys
T_ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(T_, d) for d in ('latgen', 'batch11', 'missions')]
import re
import tsdata as T, tslib
from PIL import Image
def lcw(s):
    o = bytearray(); p = 0
    while p < len(s):
        c = s[p]; p += 1
        if c == 0x80: break
        if not c & 0x80:
            n = (c >> 4)+3; r = ((c & 15) << 8) | s[p]; p += 1; a = len(o)-r
        elif not c & 0x40: n = c & 63; o += s[p:p+n]; p += n; continue
        elif c == 0xFE: n, v = struct.unpack_from('<HB', s, p); p += 3; o += bytes([v])*n; continue
        elif c == 0xFF: n, a = struct.unpack_from('<HH', s, p); p += 4
        else: n = (c & 63)+3; a, = struct.unpack_from('<H', s, p); p += 2
        for k in range(n): o.append(o[a+k])
    return bytes(o)
def pack(ini, sec):
    d = base64.b64decode(''.join(ini[sec][k] for k in sorted(ini[sec], key=int))); o = b''; p = 0
    while p+4 <= len(d):
        c, u = struct.unpack_from('<HH', d, p); p += 4; o += lcw(d[p:p+c]); p += c
    return o
def draw(name, x0, y0, x1, y1, only=False, bg=(0, 0, 0, 0)):
    r = T.read(name).decode('latin1'); ini = T.parse_ini(r); th = re.search(r'Theater=(\w+)', r).group(1)
    suf = T.THEATRES[th][1]; t = T.theatre(th); pal = T.palette(suf); ov = pack(ini, 'OverlayPack')
    b = t.first_tile('BridgeSet'); w = 24*(x1-x0+y1-y0+6); h = 12*(x1-x0+y1-y0+6)+160
    im = Image.new('RGBA', (w, h), bg); px = im.load(); _, _, br = tslib.read_shp(T.read('BRIDGE.'+suf)); cache = {}
    def put(x, y, v):
        if v and 0 <= x < w and 0 <= y < h: px[x, y] = pal[v]+(255,)
    cells = sorted(((c[0]+c[1], c[0], c) for c in T.map_cells(r) if x0 <= c[0] <= x1 and y0 <= c[1] <= y1), key=lambda q: q[:2])
    ox, oy = 24*(y1-y0+2), 120
    for _, _, (x, y, tile, sub, lv) in cells:
        tile = 0 if tile in (-1, 0xFFFF, 65535) else tile; sx, sy = ox+24*(x-x0-y+y0)-24, oy+12*(x-x0+y-y0)-12*lv
        if not (only and not b <= tile < b+16):
            if tile not in cache:
                si = t.set_index_of_tile(tile); d = T.read(t.tile_file(si, tile-t.sets[si][3])); cache[tile] = T.Tmp(d) if d else None
            m = cache[tile]; c = m.cells[sub] if m and sub < len(m.cells) else None
            if c:
                for j, row in enumerate(T.diamond_to_rect(c['pix'], 0)):
                    for i, v in enumerate(row): put(sx+i, sy+j, v)
                if c['extra']:
                    tx, ty = c['ex']-c['x'], c['ey']-c['y']
                    for j in range(c['eh']):
                        for i in range(c['ew']): put(sx+tx+i, sy+ty+j, c['extra'][j*c['ew']+i])
        o = ov[y*512+x]
        if o in (24, 25):
            f = br[(0 if o == 24 else 9)+[0, 1, 2, 3, 3, 2, 1, 0, 2, 3, 0, 1, 1, 0, 3, 2][(x & 3) | 4*(y & 3)]]
            bx, by = sx+24-72, sy+12-72-(13 if o == 24 else 25)
            for j in range(f['h']):
                for i in range(f['w']): put(bx+f['x']+i, by+f['y']+j, f['pix'][j*f['w']+i])
    return im
if __name__ == '__main__':
    n, *q = sys.argv[1:6]; im = draw(n, *map(int, q), only='bridge' in sys.argv); k = int(sys.argv[7]) if len(sys.argv) > 7 else 1
    im = im.crop(im.getbbox()); im.resize((im.width*k, im.height*k), 0).save(sys.argv[6]); print(im.size)
