# Contact sheet for emissive_extra.py: each structure's art, with the emissive pixels of the old pack in cyan and the added ones in magenta.
# Usage: py -I emissive_sheet.py <old STRUCT.MATP> <new STRUCT.MATP> <graphics dir> <out.png> NAME.SHP...
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import matbake
old, new = matbake.read_pack(sys.argv[1]), matbake.read_pack(sys.argv[2])
gfx, out, names = sys.argv[3], sys.argv[4], sys.argv[5:]
S = 3
tiles = []
for n in names:
    fo, fn = old[n]['frames'][0], new[n]['frames'][0]
    if fo is None:
        continue
    folder = None
    for g in os.listdir(os.path.join(gfx, 'buildings')):
        p = os.path.join(gfx, 'buildings', g, n)
        if os.path.isdir(p):
            folder = p
    art = Image.open(os.path.join(folder, 'frame_0000.png')).convert('RGBA')
    x, y, w, h = fn[0], fn[1], fn[2].shape[1], fn[2].shape[0]
    base = np.array(art)
    e0 = (fo[2][..., 3] & 31) >= 8
    e1 = (fn[2][..., 3] & 31) >= 8
    mark = base.copy()
    mark[e0] = (0, 255, 255, 255)
    mark[e1 & ~e0] = (255, 0, 255, 255)
    pair = Image.new('RGBA', (w * 2 + 4, h), (70, 70, 70, 255))
    pair.paste(Image.fromarray(base), (0, 0))
    pair.paste(Image.fromarray(mark), (w + 4, 0))
    tiles.append(pair.resize((pair.width * S, pair.height * S), Image.NEAREST))
cols = 2
cw = max(t.width for t in tiles) + 8
ch = max(t.height for t in tiles) + 8
sheet = Image.new('RGB', (cols * cw, ((len(tiles) + cols - 1) // cols) * ch), (50, 50, 50))
for i, t in enumerate(tiles):
    sheet.paste(t.convert('RGB'), ((i % cols) * cw + 4, (i // cols) * ch + 4))
sheet.save(out)
print(out, sheet.size)
