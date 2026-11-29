"""shpsheet -- contact sheet of frames from an extracted SHP folder (for choosing source frames by eye)."""
import os, sys, json
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cameolib as cl
import vox_render as _vr
vc = _vr.vc

def load_frame(folder, i, side='GDI'):
    base = os.path.join(folder, 'frame_%04d' % i)
    if not os.path.exists(base + '.png'):
        return None
    im = np.array(Image.open(base + '.png').convert('RGBA')).astype(np.float32)
    rgb = im[..., :3].copy(); a = im[..., 3] / 255.0
    mp = base + '_mask.png'
    if os.path.exists(mp):
        pal = vc.house_palette(vc.load_palette('UNITTEM.PAL'), vc.HOUSES[side])
        m = np.array(Image.open(mp).convert('L')).astype(np.float32)
        idx = np.clip(np.rint(m / 16.0) + 15, 16, 31).astype(int)
        rgb = np.where((m > 0)[..., None], pal[idx], rgb)
    return rgb / 255.0, a.astype(np.float32)

def sheet(folder, frames, scale=2, cols=8, bg=(40, 44, 52), side='GDI', cell=None):
    tiles = []
    for i in frames:
        f = load_frame(folder, i, side)
        if f is None:
            continue
        rgb, a = f
        im = np.concatenate([rgb * 255, a[..., None] * 255], 2).astype(np.uint8)
        tiles.append((i, Image.fromarray(im, 'RGBA')))
    if not tiles:
        return None
    cw = max(t.width for _, t in tiles) * scale + 4; ch = max(t.height for _, t in tiles) * scale + 14
    if cell: cw, ch = cell
    rows = (len(tiles) + cols - 1) // cols
    sh = Image.new('RGB', (cols * cw, rows * ch), bg); d = ImageDraw.Draw(sh)
    for k, (i, t) in enumerate(tiles):
        x = (k % cols) * cw; y = (k // cols) * ch
        t2 = t.resize((t.width * scale, t.height * scale), Image.NEAREST)
        sh.paste(t2, (x + 2, y + 12), t2); d.text((x + 2, y), str(i), fill=(255, 255, 0))
    return sh

if __name__ == '__main__':
    folder = sys.argv[1]; a, b = int(sys.argv[2]), int(sys.argv[3]); sc = int(sys.argv[4]); out = sys.argv[5]
    cols = int(sys.argv[6]) if len(sys.argv) > 6 else 8
    sheet(folder, range(a, b), sc, cols).save(out)
