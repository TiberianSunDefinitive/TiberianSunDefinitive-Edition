"""sheet2.py: second round: the drawing large, and at game size in a row of real Nod structures and the GDI bay."""
import sys; sys.path.insert(0, 'F:/SUN-DEV/modernization/tools/nod_tunnel')
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
from nod_family import master
G = 'F:/SUN-DEV/modernization/graphics/nod_tunnel_head/'
font = lambda s: ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', s)
def cut(path):
    a = np.asarray(Image.open(path).convert('RGB')).astype(float)
    bg = nd.gaussian_filter(a, (60, 60, 0))[:40, :40].mean((0, 1)); d = np.abs(a - bg).max(2)
    m = nd.gaussian_filter(d, 1.2) > 11
    m = nd.binary_closing(np.pad(m, 20), iterations=6)[20:-20, 20:-20]; m = nd.binary_opening(m, iterations=2)
    lab, n = nd.label(m); m = lab == 1 + int(np.argmax(nd.sum(m, lab, range(1, n + 1))))
    m = nd.binary_erosion(m, iterations=2); ys, xs = np.where(m)
    return Image.fromarray(np.dstack([a, nd.gaussian_filter(m * 255., .8)]).astype('uint8'), 'RGBA').crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
W = 1800; out = Image.new('RGB', (W, 1330), (24, 24, 28)); d = ImageDraw.Draw(out)
for i, (n, t) in enumerate((('b2_a2', 'Fewer red lines'), ('b2_a1', 'All seams red'))):
    out.paste(Image.open(G + 'gemini/%s.jpg' % n).resize((890, 668), Image.LANCZOS), (5 + 900 * i, 50)); d.text((14 + 900 * i, 8), t, font=font(28), fill='white')
d.text((14, 728), 'Among the existing Nod buildings, in-game size shown 3x', font=font(26), fill='white')
strip = Image.new('RGB', (W // 3, 185), (112, 98, 74)); x = 8
bay = None
for n in ('NAHAND', None, 'NATMPL', 'NAWAST'):
    if n: m = master(n); m = m.resize((round(m.width / 4), round(m.height / 4)), Image.LANCZOS)
    else: m = cut(G + 'gemini/b2_a2.jpg'); m.save(G + 'gemini/cut_b2_a2.png'); m = m.resize((142, round(m.height * 142 / m.width)), Image.LANCZOS)
    strip.paste(m, (x, 178 - m.height), m); x += m.width + 12; print(n, m.size)
out.paste(strip.resize((W, 555), Image.NEAREST), (0, 770)); out.save(G + 'choices2.png')
