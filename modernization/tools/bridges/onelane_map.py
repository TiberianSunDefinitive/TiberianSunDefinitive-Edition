"""Make the one-lane bridge test map:  py -I onelane_map.py <out map> [TEMPERATE|SNOW]
Flat clear ground from the stock map pitplats, two lakes: A x 86..90, y 117..131 crossed east-west by a one-lane bridge on
y 121 and a two-lane one on y 125..126; B x 100..114, y 136..140 crossed north-south by a one-lane bridge on x 105."""
import base64, os, struct, sys
H = os.path.dirname(os.path.abspath(__file__))
for d in ('latgen', 'halfcliff'): sys.path.insert(0, os.path.join(H, '..', d))
import tsdata, make_test_map as mt
from make_map import drop_sections, DROP, SRC
NAR, ONE = 180, 212
def fmt80(b):
    out = bytearray()
    for i in range(0, len(b), 63): c = b[i:i+63]; out += bytes([0x80 | len(c)])+c
    return bytes(out)+b'\x80'
def pack(b):
    out = bytearray()
    for i in range(0, len(b), 8192): c = fmt80(b[i:i+8192]); out += struct.pack('<HH', len(c), len(b[i:i+8192]))+c
    s = base64.b64encode(bytes(out)).decode()
    return '\r\n'.join('%d=%s' % (i//70+1, s[i:i+70]) for i in range(0, len(s), 70))
def main():
    dst = sys.argv[1]; theatre = sys.argv[2] if len(sys.argv) > 2 else 'TEMPERATE'
    th = tsdata.theatre(theatre); ws = th.set_of('WaterSet')
    one = [k for k in range(th.sets[ws][2]) if struct.unpack_from('<2i', tsdata.read(th.tile_file(ws, k))) == (1, 1)]
    print('water set', th.sets[ws], '1x1 tiles', one); water = [th.sets[ws][3]+k for k in one]
    text = open(os.path.join(tsdata.GAME_DIR, SRC), 'rb').read().decode('latin1'); cells, tail = mt.cells_with_ice(text)
    lake = lambda x, y: (86 <= x <= 90 and 117 <= y <= 131) or (100 <= x <= 114 and 136 <= y <= 140)
    for c in cells:
        c[2:6] = [water[(c[0]*7+c[1]*3) % len(water)] if lake(c[0], c[1]) else 0, 0, 0, 0]
    have = {(c[0], c[1]) for c in cells}; assert all((x, y) in have for x, y in ((85, 117), (91, 131), (105, 135), (105, 141)))
    ov, od = bytearray(b'\xff'*262144), bytearray(262144)
    def put(x, y, base, pid, lane): ov[x+y*512] = base+pid-1; od[x+y*512] = lane
    for x in range(85, 92):
        p = 21 if x == 85 else 19 if x == 91 else 1+x % 4
        put(x, 121, ONE, p, 0); put(x, 125, NAR, p, 0); put(x, 126, NAR, p, 1)
    for y in range(135, 142): put(105, y, ONE, 23 if y == 135 else 25 if y == 141 else 10+y % 4, 0)
    a = text.index('[IsoMapPack5]'); b = text.find('\n[', a+5)
    out = text[:a]+'[IsoMapPack5]\r\n'+mt.pack_cells([tuple(c) for c in cells], tail)+'\r\n\r\n'+(text[b+1:] if b >= 0 else '')
    out = drop_sections(out, DROP).replace('Name=Pit Or Plateau', 'Name=One Lane Bridge Test').replace('Theater=TEMPERATE', 'Theater='+theatre)
    out = out.rstrip()+'\r\n\r\n[OverlayPack]\r\n'+pack(bytes(ov))+'\r\n\r\n[OverlayDataPack]\r\n'+pack(bytes(od))+'\r\n'
    open(dst, 'wb').write(out.encode('latin1')); print('wrote', dst)
    print([l for l in out.split('\n') if l.startswith(('Size=', 'LocalSize='))], [l.strip() for l in drop_sections(out, ()).split('[Waypoints]')[1].split('[')[0].split('\n')][:12])
main()
