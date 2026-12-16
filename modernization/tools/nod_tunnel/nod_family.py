"""nod_family.py: the stock Nod structures side by side, 1999 sprite above, the project's 4x master below. OUT.png"""
import sys, os, glob
import numpy as np
from PIL import Image, ImageDraw, ImageFont
G = 'F:/SUN-DEV/modernization/graphics/'
sys.path.insert(0, 'F:/SUN-DEV/modernization/tools/batch11')
import tslib
N = ['NAWEAP', 'NAHAND', 'NARADR', 'NATECH', 'NATMPL', 'NAPOWR', 'NAAPWR', 'NAREFN', 'NAHPAD', 'NAMISL', 'NASTLH', 'NAMNTK', 'NAPULS', 'NAWAST', 'NTPYRA', 'NAOBEL']


def master(n):
    d = G + 'building_upscales/fitted/' + n + '/'
    m = [f for f in glob.glob(d + '*.png') if 'master' in f.lower() or '4x' in f.lower()]
    a = [f for f in m if 'accent' in f.lower()]; m = [f for f in m if f not in a and 'guide' not in f]
    im = np.asarray(Image.open(sorted(m, key=len)[0]).convert('RGBA')).astype(float)
    if a:
        ac = np.asarray(Image.open(a[0]).convert('L')).astype(float)[..., None] / 255
        if ac.shape[:2] == im.shape[:2]:
            lum = im[..., :3] @ [.299, .587, .114]
            red = np.dstack([np.clip(lum * 1.7, 0, 235), lum * .06, lum * .04])
            im[..., :3] = im[..., :3] * (1 - ac) + red * ac
    o = Image.fromarray(im.clip(0, 255).astype('uint8'), 'RGBA'); return o.crop(o.getbbox())


if __name__ == '__main__':
    W, H = 600, 470
    out = Image.new('RGB', (W * 4, H * 4), (112, 98, 74)); d = ImageDraw.Draw(out)
    for i, n in enumerate(N):
        try: m = master(n)
        except Exception as e: print(n, e); continue
        k = min((W - 30) / m.width, (H - 50) / m.height, 1); m = m.resize((round(m.width * k), round(m.height * k)), Image.LANCZOS)
        x, y = W * (i % 4), H * (i // 4); out.paste(m, (x + (W - m.width) // 2, y + 35 + (H - 40 - m.height) // 2), m)
        d.text((x + 8, y + 6), n, font=ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', 22), fill=(255, 255, 255))
    out.save(sys.argv[1])
