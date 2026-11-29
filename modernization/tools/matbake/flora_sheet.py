# Before / after sheet of the baked flora maps: art, old normals, new normals, old and new lighting from the upper left.
# Usage: py -I flora_sheet.py <old OBJECTS.MATP> <new OBJECTS.MATP> <graphics dir> <out.png> NAME...
import os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import matbake

old = matbake.read_pack(sys.argv[1])
new = matbake.read_pack(sys.argv[2])
gfx, out = sys.argv[3], sys.argv[4]
names = sys.argv[5:]
S = 3


def lit(tex, lx=-0.6, ly=0.5):
    nx = (tex[..., 0].astype(np.float32) - 128) / 127
    ny = (tex[..., 1].astype(np.float32) - 128) / 127
    nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
    lz = np.sqrt(1 - lx * lx - ly * ly)
    d = np.clip(nx * lx + ny * ly + nz * lz, 0, 1)
    ao = (tex[..., 2] >> 4).astype(np.float32) / 15
    return d * (0.4 + 0.6 * ao)


panels = []
for n in names:
    ent_o, ent_n = old.get(n), new.get(n)
    if ent_o is None or ent_n is None:
        continue
    fo, fn = ent_o['frames'][0], ent_n['frames'][0]
    if fo is None or fn is None:
        continue
    folder = os.path.join(gfx, 'terrain_objects', n.split('.')[0], n)
    art = Image.open(os.path.join(folder, 'frame_0000.png')).convert('RGBA')
    x, y, tw, th = fn[0], fn[1], fn[2].shape[1], fn[2].shape[0]
    art = art.crop((0, 0, art.width, art.height))
    ims = [art.crop((x, y, x + tw, y + th))]
    for f in (fo, fn):
        t = f[2]
        rgb = np.zeros(t.shape[:2] + (4,), np.uint8)
        rgb[..., 0] = t[..., 0]; rgb[..., 1] = t[..., 1]; rgb[..., 2] = 128; rgb[..., 3] = np.where(t[..., 3] > 0, 255, 0)
        ims.append(Image.fromarray(rgb, 'RGBA'))
    for f in (fo, fn):
        t = f[2]
        v = (lit(t) * 255).astype(np.uint8)
        a = np.where(t[..., 3] > 0, 255, 0).astype(np.uint8)
        ims.append(Image.fromarray(np.dstack([v, v, v, a]), 'RGBA'))
    panels.append(ims)
if not panels:
    sys.exit('nothing to draw')
cw = max(p.width for ims in panels for p in ims) * S + 6
ch = max(p.height for ims in panels for p in ims) * S + 6
sheet = Image.new('RGBA', (cw * 5, ch * len(panels)), (70, 70, 70, 255))
for r, ims in enumerate(panels):
    for c, im in enumerate(ims):
        im = im.resize((im.width * S, im.height * S), Image.NEAREST)
        sheet.alpha_composite(im, (c * cw + 3, r * ch + 3))
sheet.convert('RGB').save(out)
print(out, sheet.size, 'columns: art | old normals | new normals | old lit | new lit')
