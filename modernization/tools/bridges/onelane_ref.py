"""Assemble existing bridges (wide LOBRDG, two-lane NLOBRDG, one-lane OLOBRDG) to PNG for comparison / as Gemini references."""
import os, sys
from PIL import Image
T = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(T, 'batch11')); sys.path.insert(0, os.path.join(T, 'latgen'))
import tsdata
from tslib import load_pal, read_shp
M = os.path.dirname(T); DEV = os.path.dirname(M)
G = os.path.join(M, 'graphics')
def shp(fam, i, th, d=None):
    if fam == 'LOBRDG': return tsdata.read(f'LOBRDG{i:02d}.{th}', loose=False)
    return os.path.join(d or os.path.join(DEV, 'game-src', 'PCACHE'), f'{fam}{i:02d}.{th}')
LANES = {'LOBRDG': 3, 'NLOBRDG': 2, 'OLOBRDG': 1}
def span(fam, pieces, th='TEM', scale=1, pad=8, d=None, bg=(0, 0, 0, 0)):
    pal = load_pal(os.path.join(T, 'batch12', 'raw', f'ISO{th}.PAL'))
    im = Image.new('RGBA', (900, 600), bg)
    for s, pid in enumerate(pieces):
        W, H, fr = read_shp(shp(fam, pid, th, d))
        ew = pid <= 9 or 19 <= pid <= 22 or pid == 27
        for l in range(LANES[fam]):
            cx, cy = (s, l) if ew else (l, s)
            f = fr[l]
            for y in range(f['h']):
                for x in range(f['w']):
                    v = f['pix'][y*f['w']+x]
                    if v:
                        im.putpixel((400+24*(cx-cy)-W//2+f['x']+x, 120+12*(cx+cy)-H//2+f['y']+y), pal[v]+(255,))
    b = im.getbbox(); im = im.crop((b[0]-pad, b[1]-pad, b[2]+pad, b[3]+pad))
    return im.resize((im.width*scale, im.height*scale), 0)
EW, NS = (21, 1, 2, 3, 19), (23, 10, 11, 12, 25)
EWX, NSX = (21, 9, 27, 8, 19), (23, 17, 28, 18, 25)
def sheet(path, fams, sets, th, bg=(96, 96, 96), scale=3, d=None):
    rows = [[span(f, s, th, scale, d=d if f == 'OLOBRDG' else None) for s in sets] for f in fams]
    cw = max(i.width for r in rows for i in r); hs = [max(i.height for i in r) for r in rows]
    out = Image.new('RGB', (cw*len(sets), sum(hs)), bg); y = 0
    for r, h in zip(rows, hs):
        for k, i in enumerate(r): out.paste(i, (k*cw, y), i)
        y += h
    out.save(path); print(path, out.size)
if __name__ == '__main__':
    o = os.path.join(G, 'onelane_bridge', 'inputs'); os.makedirs(o, exist_ok=True)
    for th in ('TEM', 'SNO'): sheet(os.path.join(o, f'existing_{th}.png'), ['LOBRDG', 'NLOBRDG'], [EW, NS, EWX, NSX], th)
