"""Test stage of the narrow elevated bridges (branch highbridge-4801): makes the files a scratch game folder needs.

  py -I highbridge_test.py DIR      writes into DIR: NHBRDG.TEM (two lanes), THBRDG.TEM (truss), the road tiles NHRD01..15.TEM,
                                    TEMPERAT.INI with their tile set, the two [OverlayTypes] lines, and stock/two/truss.map beside DIR

East-west and temperate only. The crossing is the one of NOD2A.MAP. A narrower bridge is the same map with one or two rows of
cells left out; only the road cells on the banks need new pictures, the piers and abutments are the stock tiles.
"""
import os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np
from PIL import Image
import highbridge_ref as H, highbridge_narrow as N, highbridge_truss as TR, gen_narrow_lowbridge as GN
sys.path.insert(0, os.path.join(HERE, '..', 'halfcliff'))
import make_test_map as mt
from make_map import drop_sections, DROP, SRC
from tslib import read_shp, write_shp
T = H.T; out = sys.argv[1]; th = T.theatre('TEMPERATE'); pal = T.palette('TEM'); B = th.first_tile('BridgeSet'); TWO, TRUSS = 244, 245
C0 = N.C0-12                                                       # the yellow line against the middle of its row of cells
print('yellow line', C0)
raw = T.read('NOD2A.MAP').decode('latin1'); cells, tail = mt.cells_with_ice(raw); by = {(c[0], c[1]): c for c in cells}
tmps = {}
def tmp(tile):
    if tile not in tmps: si = th.set_index_of_tile(tile); tmps[tile] = T.Tmp(T.read(th.tile_file(si, tile-th.sets[si][3])))
    return tmps[tile]
# --- road tiles
ROWS = T.diamond_rows()
def plane(x, row, i, j):
    """The stock road's colour at pixel (i, j) of the 48 x 24 box of cell (x, row); bank level."""
    for dr in (0, 1, -1, 2, -2, 3, -3):                            # the row whose diamond holds the pixel
        ii, jj = i+24*dr, j-12*dr; c = by[(x, row+dr)]
        for dx in (0, 1, -1):
            i2, j2 = ii-24*dx, jj-12*dx
            if 0 <= j2 < 23 and T.diamond_rows()[j2][1] <= i2 < 48-T.diamond_rows()[j2][1]:
                c = by.get((x+dx, row+dr)); 
                if c is None or c[4] != 6: c = by[(x, row+dr)]
                n = sum(q[2] for q in ROWS[:j2]); return tmp(c[2]).cells[c[3]]['pix'][n+i2-ROWS[j2][1]]
    raise ValueError((x, row, i, j))
def road(x, row, kind):
    p = bytearray()
    for j, x0, n in ROWS:
        for i in range(x0, x0+n):
            c = (j-12)-(i-24)/2+24*(row-57)-C0
            if kind == 'two': s = 0 if c < -21 else 12 if c < -3 else 24
            else: s = 0 if c < -24 else 48
            p.append(plane(x, row, i-s, j+s//2))
    return bytes(p)
def tile(c, pix):
    """A 1 x 1 tile file: cell c of a stock tile with another diamond."""
    b = bytearray(16+4); struct.pack_into('<4i', b, 0, 1, 1, 48, 24); struct.pack_into('<I', b, 16, 20)
    off = 52+576; z = c['z']; zo = off if z else 0; off += 576 if z else 0; e = c['extra']; eo = off if e else 0; ez = 0; n = c['ew']*c['eh'] if e else 0; off += n
    src = None
    if e and c['extra_z_off'] and c['flags'] & 2: ez = off; src = c['_raw'][c['off']+c['extra_z_off']:c['off']+c['extra_z_off']+n]
    h = struct.pack('<9iI', 0, 0, eo, zo, ez, c['ex']-c['x'] if e else 0, c['ey']-c['y'] if e else 0, c['ew'] if e else 0, c['eh'] if e else 0, c['flags'])
    h += struct.pack('<Bbb', 0, c['tile_type'], c['ramp'])+c['low']+c['high']; h = h.ljust(52, b'\0')
    return bytes(b)+h+pix+(z or b'')+(e or b'')+(src or b'')
made = {}; files = []
def new(x, row, kind):
    src = by[(x, row)]; key = (src[2], src[3], kind, row)
    if key not in made:
        c = dict(tmp(src[2]).cells[src[3]]); c['_raw'] = tmp(src[2]).data; made[key] = len(files); files.append(tile(c, road(x, row, kind)))
    return made[key]
BANK = (29, 30, 31, 32, 33, 34, 35, 39, 44, 49, 50, 51, 52, 53, 54, 55)
pieces = {(x, r, k): new(x, r, k) for k, rows in (('two', (56, 57)), ('truss', (56,))) for r in rows for x in BANK if by[(x, r)][4] == 6}
for k, f in enumerate(files): open(os.path.join(out, 'NHRD%02d.TEM' % (k+1)), 'wb').write(f)
ini = T.read('TEMPERAT.INI').decode('latin1').rstrip(); first = th.tile_count
ini += '\r\n\r\n[TileSet%04d]\r\nSetName=Narrow Bridge Road\r\nFileName=NHRD\r\nTilesInSet=%d\r\nMorphable=false\r\nAllowBurrowing=false\r\nAllowTiberium=false\r\n' % (len(th.sets), len(files))
open(os.path.join(out, 'TEMPERAT.INI'), 'wb').write(ini.encode('latin1')); print(len(files), 'road tiles from', first)
# --- deck pictures
def frame(a, al, q=None):
    h, w = al.shape; idx = np.zeros((h, w), np.uint8)
    for y, x in zip(*np.where(al)): idx[y, x] = q(tuple(a[y, x]+(((x & 1)*2+(y & 1)*3)-2.5)*1.2)) if q else a[y, x]
    ys, xs = np.where(idx)
    if not len(ys): return GN.empty_frame()
    x0, x1, y0, y1 = xs.min(), xs.max()+1, ys.min(), ys.max()+1
    return dict(x=int(x0), y=int(y0), w=int(x1-x0), h=int(y1-y0), flags=3, color=(0, 0, 0, 0), res=0, pix=bytearray(idx[y0:y1, x0:x1].tobytes()))
W, Hh, fr = read_shp(T.read('BRIDGE.TEM')); two = []
for k, f in enumerate(fr):
    a = np.zeros((Hh, W), np.uint8)
    if f['w']: a[f['y']:f['y']+f['h'], f['x']:f['x']+f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w'])
    o = np.zeros_like(a)
    if k < 9 or 18 <= k < 27:
        for y, x in zip(*np.where(a)):
            c = y-37-(x-72)/2-C0                                   # the deck's middle is drawn at 72, 37
            s = 0 if c < -21 else None if c < -9 else 12 if c < 9 else None if c < 21 else 24
            if s is not None and 0 <= x+s < W and y-s//2 >= 0: o[y-s//2, x+s] = a[y, x]
    two.append(frame(o, o > 0))
write_shp(os.path.join(out, 'NHBRDG.TEM'), W, Hh, two)
# truss: the picture cut per cell of road, the near side and the struts apart
bx0, by0, bx1, by1 = TR.BOX; fg, m = TR.key(np.asarray(Image.open(os.path.join(N.G, 'raw', 'truss_a1.jpg')).convert('RGB'))); w, h = bx1-bx0, by1-by0
r = lambda q: np.asarray(Image.fromarray(q.astype(np.float32), 'F').resize((w, h), Image.BOX))
al = r(m); col = np.stack([r(fg[..., i]*m) for i in range(3)], -1)/np.maximum(al, 1e-3)[..., None]
near = TR.near_mask(); sx, sy = TR.S0[0]-bx0, TR.S0[1]-by0; q = GN.build_quantizer(pal, GN.SAFE_TEM_INDICES); back, front = [], []
Y, X = np.mgrid[:h, :w]; deck_s = ((X-sx)/24+(Y-sy)/12)/2; near_s = (X-sx)/24+TR.HW
for k in range(15):
    for lst, sel in ((back, ~near & (np.clip(np.floor(deck_s), 0, 14) == k)), (front, near & (np.clip(np.floor(near_s), 0, 14) == k))):
        a = np.zeros((184, 144, 3), np.float32); t = np.zeros((184, 144), bool)
        for y, x in zip(*np.where(sel & (al >= .5))):
            fx, fy = round(x-sx-24*(k+.5))+72, round(y-sy-12*(k+.5))+57; a[fy, fx] = col[y, x]; t[fy, fx] = True
        lst.append(frame(a, t, q))
write_shp(os.path.join(out, 'THBRDG.TEM'), 144, 184, back+front+[GN.empty_frame()]*30)
# --- rules
p = os.path.join(out, 'YRPARITY.INI'); t = open(p, 'rb').read().decode('latin1')
if '=NHBRDG' not in t:
    g = re.search(r'(?m)^(\d+)=OLOBRDGE4[ \t]*\r?\n', t); n = int(g.group(1))
    t = t[:g.end()]+'%d=NHBRDG\r\n%d=THBRDG\r\n' % (n+1, n+2)+t[g.end():]
    s = re.search(r'(?m)^\[BRIDGE1\][^\[]*', T.read('RULES.INI').decode('latin1')); print('stock:', s and s.group(0).split())
    for nm, lab in (('NHBRDG', 'Two-Lane Bridge'), ('THBRDG', 'Steel Truss Bridge')):
        t = t.rstrip()+'\r\n\r\n[%s]\r\nImage=%s\r\nName=%s\r\nLand=Road\r\nLegalTarget=true\r\nOverrides=yes\r\nNoUseTileLandType=false\r\nRadarColor=90,90,90\r\nTheater=yes\r\nDemandLoad=true\r\n' % (nm, nm, lab)
    open(p, 'wb').write(t.encode('latin1'))
# --- maps
base = open(os.path.join(T.GAME_DIR, SRC), 'rb').read().decode('latin1'); ms = T.parse_ini(raw)['Map']
def pack(b):
    import base64
    o = bytearray()
    for i in range(0, len(b), 8192):
        q = b[i:i+8192]; c = b''.join(bytes([0x80 | len(q[j:j+63])])+q[j:j+63] for j in range(0, len(q), 63))+b'\x80'; o += struct.pack('<HH', len(c), len(b[i:i+8192]))+c
    s = base64.b64encode(bytes(o)).decode(); return '\r\n'.join('%d=%s' % (i//70+1, s[i:i+70]) for i in range(0, len(s), 70))
for kind, cut, gone, ovl, dy in (('stock', 58, 0, 24, 57), ('two', 58, 1, TWO, 57), ('truss', 57, 2, TRUSS, 56)):
    cs = []
    for c in cells:
        x, y = c[0], c[1]; s = by.get((x, y+gone), c) if y >= cut else c; s = list(s); s[0], s[1] = x, y
        if (x, y, kind) in pieces: s[2], s[3] = first+pieces[(x, y, kind)], 0
        cs.append(tuple(s))
    ov = bytearray(b'\xff'*262144)
    for x in range(36, 49):
        if by[(x, 57)][4] == 2: ov[dy*512+x] = ovl                 # the piers carry the road themselves
    a = base.index('[IsoMapPack5]'); b = base.find('\n[', a+5); o = base[:a]+'[IsoMapPack5]\r\n'+mt.pack_cells(cs, tail)+'\r\n\r\n'+(base[b+1:] if b >= 0 else '')
    o = drop_sections(o, DROP+('Waypoints',)).replace('Name=Pit Or Plateau', 'Name=Elevated '+kind)
    o = re.sub(r'(?m)^Size=.*$', 'Size='+ms['Size']+'\r', o); o = re.sub(r'(?m)^LocalSize=.*$', 'LocalSize='+ms['LocalSize']+'\r', o)
    o = o.rstrip()+'\r\n\r\n[Waypoints]\r\n0=116076\r\n1=51053\r\n\r\n[OverlayPack]\r\n'+pack(bytes(ov))+'\r\n\r\n[OverlayDataPack]\r\n'+pack(bytes(262144))+'\r\n'
    open(os.path.join(os.path.dirname(os.path.abspath(out)), kind+'.map'), 'wb').write(o.encode('latin1'))
