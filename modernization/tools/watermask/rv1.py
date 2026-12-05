import sys; sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from classify import *
from PIL import ImageDraw
P = np.load('pal_sno.npy')
def one(n, srcdir, S=4):
    idx, part, sub, x0, y0, recs = composite(n)
    art = np.where((idx >= 0)[..., None], P[np.maximum(idx, 0)], np.array([40, 40, 40], np.uint8)).astype(np.uint8)
    mk = np.array(Image.open('%s/%s.png' % (srcdir, n)).convert('RGBA'))
    sol = np.where(mk[..., 3:4] > 0, mk[..., :3], np.array([40, 40, 40], np.uint8)).astype(np.uint8)
    H, W = idx.shape
    im = Image.new('RGB', (W * S * 2 + 30, H * S + 14), (25, 25, 25))
    for k, a in enumerate((art, sol)):
        im.paste(Image.fromarray(a).resize((W * S, H * S), Image.NEAREST), (k * (W * S + 30), 14))
    d = ImageDraw.Draw(im)
    for k in range(2):
        ox = k * (W * S + 30)
        for g in range(0, max(W, H) + 1, 10):
            if g <= W:
                d.line([(ox + g * S, 14), (ox + g * S, 14 + H * S)], fill=(255, 0, 255) if g % 50 == 0 else (120, 0, 120))
                d.text((ox + g * S + 1, 1), str(g), fill=(255, 255, 0))
            if g <= H:
                d.line([(ox, 14 + g * S), (ox + W * S, 14 + g * S)], fill=(255, 0, 255) if g % 50 == 0 else (120, 0, 120))
                d.text((ox + 1, 14 + g * S + 1), str(g), fill=(255, 255, 0))
    return im
if __name__ == '__main__':
    one(sys.argv[2], sys.argv[1], int(sys.argv[4]) if len(sys.argv) > 4 else 4).save(sys.argv[3])
