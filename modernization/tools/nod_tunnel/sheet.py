"""sheet.py: the drawn tunnel entrances, large, and at game size beside the GDI dropship bay (GTDROP, 127 px wide on screen)."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
G = 'F:/SUN-DEV/modernization/graphics/nod_tunnel_head/'
NAMES = [('claw_empty_a1', 'A  Claw'), ('shell_a1', 'B  Hangar'), ('drum_a1', 'C  Bunker')]
font = lambda s: ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', s)


def cut(path):
    """the building alone: whatever differs from the grey ground; the cast shadow (plain darker grey) goes"""
    a = np.asarray(Image.open(path).convert('RGB')).astype(float)
    ground = nd.gaussian_filter(a, (40, 40, 0))[:30, :30].mean((0, 1))
    sat = a.max(2) - a.min(2); lum = a.mean(2)
    detail = nd.gaussian_filter(np.abs(lum - nd.gaussian_filter(lum, 3)), 4)
    m = (sat > 26) | (detail > 2.2) | (lum < 30)
    m = nd.binary_closing(m, iterations=12); m = nd.binary_fill_holes(m); m = nd.binary_opening(m, iterations=3)
    lab, n = nd.label(m); size = nd.sum(m, lab, range(1, n + 1)); m = lab == 1 + int(np.argmax(size))
    m = nd.binary_erosion(m, iterations=3)
    ys, xs = np.where(m)
    im = Image.fromarray(np.dstack([a, nd.gaussian_filter(m * 255.0, 1)]).astype('uint8'), 'RGBA')
    return im.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))


W = 2400
out = Image.new('RGB', (W, 1120), (24, 24, 28)); d = ImageDraw.Draw(out)
for i, (n, label) in enumerate(NAMES):
    im = Image.open(G + 'gemini/' + n + '.jpg').convert('RGB').resize((790, 592), Image.LANCZOS)
    out.paste(im, (5 + i * 800, 60)); d.text((16 + i * 800, 10), label, font=font(34), fill=(235, 235, 235))
d.text((16, 668), 'In-game size, shown 3x, beside the GDI dropship bay', font=font(28), fill=(235, 235, 235))
strip = Image.new('RGB', (W // 3, 136), (112, 98, 74))
bay = np.asarray(Image.open('F:/SUN-DEV/work/_scratch/montauk-4201/ref_sprites.png').convert('RGB').crop((6, 60, 582, 492)).resize((192, 144), Image.NEAREST))
m = (np.abs(bay.astype(int) - bay[2, 2]).max(2) > 6)
ys, xs = np.where(m)
b = Image.fromarray(np.dstack([bay, m * 255]).astype('uint8'), 'RGBA').crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
strip.paste(b, (36, 128 - b.height), b)
for i, (n, _) in enumerate(NAMES):
    c = cut(G + 'gemini/' + n + '.jpg'); c.save(G + 'gemini/cut_' + n + '.png')
    w = 134; c = c.resize((w, round(c.height * w / c.width)), Image.LANCZOS)
    strip.paste(c, (232 + i * 190, 128 - c.height), c)
out.paste(strip.resize((W, 408), Image.NEAREST), (0, 712))
out.save(G + 'choices.png'); print('ok')
