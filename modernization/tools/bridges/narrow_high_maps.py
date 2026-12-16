"""Test folder and test maps of the narrow elevated bridges (narrow_high_build.py made the art).

  py -I narrow_high_maps.py ART DIR      installs into the scratch game folder DIR: the art, the tile set and its key in TEMPERAT.INI and
                                         SNOW.INI, the overlay types in YRPARITY.INI; writes <kind>_<axis>_<theatre>.map beside DIR

Every map is a campaign map whose elevated bridge is replaced by the narrow one: the rows of cells the narrower bridge does not need
are taken out of the whole map, the stock pieces become the narrow ones cell by cell, the decks are laid between their anchors.
"""
import base64, os, re, shutil, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'latgen')); sys.path.insert(0, os.path.join(HERE, '..', 'halfcliff'))
import highbridge_ref as H, make_test_map as mt
from make_map import drop_sections, DROP, SRC
T = H.T; KINDS = ('two', 'truss'); DECK = 244; TRACK = 39                                # the first track overlay, TRACKS01
KEY = re.compile(r'(?m)^NarrowBridgeSet=.*\r?\n')
def theatre_ini(text, tiles=36):
    """The theatre file with the tile set added at its end and the key that names it."""
    if 'FileName=NHRD' in text: return text
    n = 1+max(int(q) for q in re.findall(r'(?m)^\[TileSet(\d{4})\]', text)); text = re.sub(r'(?m)^(TrainBridgeSet *= *\d+)', r'\1\r\nNarrowBridgeSet = %d' % n, text, count=1)
    return text.rstrip()+'\r\n\r\n[TileSet%04d]\r\nSetName=Narrow Elevated Bridges\r\nFileName=NHRD\r\nTilesInSet=%d\r\nMorphable=false\r\nAllowBurrowing=false\r\nAllowTiberium=false\r\nRequiredForRMG=true\r\n' % (n, tiles)
def rules_ini(t):
    """The four overlay types after the last one-lane timber piece."""
    if 'NHBRDGNS' in t: return t
    g = re.search(r'(?m)^(\d+)=OLOBRDGE4[ \t]*\r?\n', t); n = int(g.group(1)); names = ('NHBRDGEW', 'NHBRDGNS', 'THBRDGEW', 'THBRDGNS')
    t = t[:g.end()]+''.join('%d=%s\r\n' % (n+1+i, q) for i, q in enumerate(names))+t[g.end():]
    for q in names:
        t = t.rstrip()+'\r\n\r\n[%s]\r\nImage=%s\r\nName=%s\r\nLand=Road\r\nLegalTarget=true\r\nOverrides=yes\r\nNoUseTileLandType=false\r\nRadarColor=90,90,90\r\n' % (q, q[:6], 'Two-Lane Bridge' if q[0] == 'N' else 'Steel Truss Bridge')
    for q in ('NHBRDG', 'THBRDG'): t = t.rstrip()+'\r\n\r\n[%s]\r\nTheater=yes\r\nDemandLoad=true\r\n' % q      # the picture's own section
    return t
def pack(b):
    o = bytearray()
    for i in range(0, len(b), 8192):
        q = b[i:i+8192]; c = b''.join(bytes([0x80 | len(q[j:j+63])])+q[j:j+63] for j in range(0, len(q), 63))+b'\x80'; o += struct.pack('<HH', len(c), len(q))+c
    s = base64.b64encode(bytes(o)).decode(); return '\r\n'.join('%d=%s' % (i//70+1, s[i:i+70]) for i in range(0, len(s), 70))
PIECE = {1: 0, 2: 0, 3: 1, 7: 2, 8: 2, 9: 2, 10: 2, 4: 3, 5: 3, 6: 4, 11: 2, 12: 5, 13: 5, 14: 5, 15: 5, 16: 5}; ROADS = {1: 6, 10: 7, 11: 8, 2: 9, 14: 10, 13: 11}
def convert(src, th, kind, ew, row, name, ways, dst, rail=False, ice=False):
    """row: the map row (column for north-south) of the stock bridge's first row of cells."""
    t = T.theatre(th); raw = T.read(src).decode('latin1'); cells, tail = mt.cells_with_ice(raw); B, R = t.first_tile('BridgeSet'), t.first_tile('PavedRoads'); N0 = t.tile_count
    gone = (3,) if kind == 'two' else (1, 3); keep = [r for r in range(5) if r not in gone]; by = {(c[0], c[1]): c for c in cells}; cs = []; solid = {}
    for c in cells:
        x, y = c[0], c[1]; a = (y if ew else x); old = a; nr = a-row
        if nr >= 0: old = row+(keep[nr] if nr < len(keep) else nr+len(gone))
        s = list(by.get((x, old) if ew else (old, y), c)); p = s[2]-B+1; d = s[2]-R+1; w = None
        if 1 <= p <= 16 and (PIECE.get(p, 9) < 3) == ew and 0 <= nr < len(keep): w, rows, k = {0: 3, 1: 2, 2: 2, 3: 2, 4: 2, 5: 2}[PIECE[p]], 5, PIECE[p]
        elif d in ROADS and (ROADS[d] < 9) == ew and 0 < nr < len(keep):
            rows = 3; k = ROADS[d]; w = T.Tmp(T.read(t.tile_file(t.set_index_of_tile(s[2]), s[2]-t.sets[t.set_index_of_tile(s[2])][3]))); w = w.cx if ew else w.cy
        if w:
            r, l = (s[3]//w, s[3] % w) if ew else (s[3] % rows, s[3]//rows); rk = [q for q in range(5) if q not in gone] if rows == 5 else ([0, 1] if kind == 'two' else [1])
            if r in rk: n = rk.index(r); s[3] = n*w+l if ew else l*len(rk)+n; s[2] = (N0+k+(12 if kind == 'truss' else 0)) if not rail else N0+24+k+(6 if kind == 'truss' else 0) if k < 6 else 0; s[3] = 0 if rail and k > 5 else s[3]
        if p in (11, 16) and w and l == 0 and 0 < keep.index(r) < len(keep)-1: s[4] += 4        # a pier that had fallen stands again
        if ice and t.first_tile('WaterSet') <= s[2] < t.first_tile('WaterSet')+14: s[2], s[3] = t.first_tile('Ice1Set'), 0        # the water is frozen over
        s[0], s[1] = x, y; cs.append(tuple(s)); q = s[2]-N0
        if rail: q = q-24+(6 if q >= 30 else 0) if q >= 24 else -1
        if 0 <= q and q % 12 < 6 and w:
            dr = 2 if kind == 'two' else 1; want = {0: dr*3+1, 1: dr*2, 2: dr*2, 3: (dr+2)+dr, 4: dr, 5: dr}[q % 12]
            if s[3] == want: solid[x if ew else y] = q % 12
    dr = row+(2 if kind == 'two' else 1); ov = bytearray(b'\xff'*262144); od = bytearray(262144); k = sorted(solid); spans = []
    for a, b in zip(k, k[1:]):
        if solid[a] in (1, 4): continue
        spans.append((a, b))
        for q in range(a+1, b): i = dr*512+q if ew else q*512+dr; ov[i] = DECK+(0 if ew else 1)+(2 if kind == 'truss' else 0); od[i] = 0 if ew else 9
    if rail:                                                                    # the game's track up to both ends
        for lane in ((dr, dr-1) if kind == 'two' else (dr,)):
            for q in [*range(k[0]-12, k[0]-1), *range(k[-1]+2, k[-1]+13)]: ov[lane*512+q if ew else q*512+lane] = TRACK+(3 if ew else 2)
    base = open(os.path.join(T.GAME_DIR, SRC), 'rb').read().decode('latin1'); ms = T.parse_ini(raw)['Map']
    a = base.index('[IsoMapPack5]'); b = base.find('\n[', a+5); o = base[:a]+'[IsoMapPack5]\r\n'+mt.pack_cells(cs, tail)+'\r\n\r\n'+(base[b+1:] if b >= 0 else '')
    o = drop_sections(o, DROP+('Waypoints',)).replace('Name=Pit Or Plateau', 'Name='+name)
    for q in ('Size', 'LocalSize'): o = re.sub(r'(?m)^%s=.*$' % q, q+'='+ms[q]+'\r', o)
    o = re.sub(r'(?m)^Theater=.*$', 'Theater='+th+'\r', o)
    o = o.rstrip()+'\r\n\r\n[Waypoints]\r\n'+''.join('%d=%d\r\n' % (i, y*1000+x) for i, (x, y) in enumerate(ways))+'\r\n[OverlayPack]\r\n'+pack(bytes(ov))+'\r\n\r\n[OverlayDataPack]\r\n'+pack(bytes(od))+'\r\n'
    open(os.path.join(dst, name+'.map'), 'wb').write(o.encode('latin1')); print(name, 'deck row', dr, 'spans', spans)
if __name__ == '__main__':
    art, game = sys.argv[1:3]; dst = os.path.dirname(os.path.abspath(game))
    for f in os.listdir(game):
        if re.match(r'(NHRD|NHBRDG|THBRDG)', f): os.remove(os.path.join(game, f))
    for f in os.listdir(art): shutil.copy(os.path.join(art, f), game)
    for f in ('TEMPERAT.INI', 'SNOW.INI'): open(os.path.join(game, f), 'wb').write(theatre_ini(T.read(f).decode('latin1')).encode('latin1'))
    p = os.path.join(game, 'YRPARITY.INI'); s = open(p, 'rb').read().decode('latin1'); s = re.sub(r'(?m)^\d+=[NT]HBRDG\w*[ \t]*\r?\n', '', s); s = re.sub(r'(?ms)^\[[NT]HBRDG\w*\].*?(?=^\[|\Z)', '', s)
    open(p, 'wb').write(rules_ini(s).encode('latin1'))
    for kind in KINDS:
        convert('NOD2A.MAP', 'TEMPERATE', kind, True, 55, kind+'rail_ew_tem', ((76, 116), (53, 51)), dst, True)
        convert('NOD10A.MAP', 'SNOW', kind, False, 138, kind+'rail_ns_sno', ((140, 112), (140, 147)), dst, True)
        convert('NOD2A.MAP', 'TEMPERATE', kind, True, 55, kind+'_ew_tem', ((76, 116), (53, 51)), dst)
        convert('GDI11A.MAP', 'TEMPERATE', kind, False, 112, kind+'_ns_tem', ((114, 70), (114, 106)), dst)
        convert('GDI7A.MAP', 'SNOW', kind, True, 60, kind+'_ew_sno', ((100, 62), (122, 62)), dst)
        convert('NOD10A.MAP', 'SNOW', kind, False, 138, kind+'_ns_sno', ((140, 112), (140, 147)), dst)
        convert('NOD10A.MAP', 'SNOW', kind, False, 138, kind+'_ns_ice', ((140, 112), (140, 147)), dst, False, True)
