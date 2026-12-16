"""make_shp.py: the chosen drawings (intact, damaged, wreck) -> NATUNL.SHP, 192x144, 3 frames + 3 shadows, like GTDROP.SHP.

Reds become the house colours (16-31); everything else goes to the neutral colours of UNITTEM.PAL. The shadow is the body's
outline swept to the right, as the light of the stock buildings throws it."""
import sys, os
sys.path.insert(0, 'F:/SUN-DEV/modernization/tools/batch11')
import numpy as np, tslib
from PIL import Image
from scipy import ndimage as nd
G = 'F:/SUN-DEV/modernization/graphics/nod_tunnel_head/'
PAL = np.array(tslib.load_pal(sys.argv[1]), float)
W, H, WIDTH, CX, BOTTOM = 192, 144, 138, 96, 135
SRC = ['b2_a2', 'chosen_damaged', 'chosen_wreck']
free = np.array([i for i in range(32, 240)]); ramp = np.arange(16, 32)


def mask_of(a):
    bg = nd.gaussian_filter(a, (60, 60, 0))[:40, :40].mean((0, 1))
    m = nd.gaussian_filter(np.abs(a - bg).max(2), 1.2) > 11
    m = nd.binary_closing(np.pad(m, 20), iterations=6)[20:-20, 20:-20]; m = nd.binary_opening(m, iterations=2)
    lab, n = nd.label(m); size = nd.sum(m, lab, range(1, n + 1))
    return nd.binary_erosion(np.isin(lab, 1 + np.where(size > 1500)[0]), iterations=2)


imgs = [np.asarray(Image.open(G + 'gemini/%s.jpg' % s).convert('RGB')).astype(float) for s in SRC]
masks = [mask_of(a) for a in imgs]
ys, xs = np.where(masks[0]); x0, x1, y1 = xs.min(), xs.max(), ys.max(); k = WIDTH / (x1 - x0 + 1)
frames, shadows, shots = [], [], []
for a, m in zip(imgs, masks):
    # premultiplied reduction into the frame
    box = ((x0 + x1) / 2 - CX / k, y1 - BOTTOM / k); size = (W / k, H / k)
    pre = np.dstack([a * m[..., None], m * 255.])
    ch = [np.asarray(Image.fromarray(pre[..., c].astype('float32')).transform((W * 4, H * 4), Image.AFFINE,
          (size[0] / W / 4, 0, box[0], 0, size[1] / H / 4, box[1]), Image.BICUBIC).resize((W, H), Image.BOX)) for c in range(4)]
    al = np.clip(ch[3], 0, 255); solid = al > 127
    rgb = np.dstack(ch[:3]) / np.maximum(al, 1)[..., None] * 255
    rgb = rgb + .35 * (rgb - nd.gaussian_filter(rgb, (.8, .8, 0))); rgb = rgb.clip(0, 255)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    red = solid & (r - np.maximum(g, b) > 70) & (r > 1.9 * np.maximum(g, b))
    # the lit tunnel stays its own red, whoever owns the place
    yy, xx = np.mgrid[0:H, 0:W]; X = box[0] + xx / k; Y = box[1] + yy / k; s = 2336 / 1200
    inside = ((X / s - 560) / 125) ** 2 + ((Y / s - 515) / 110) ** 2 < 1
    inside &= ~((Y / s > 560) & (X / s < 600))
    red &= ~(inside & (Y / s < 560) & (Y / s > 425))
    idx = np.zeros((H, W), np.uint8)
    d = ((rgb[:, :, None, :] - PAL[free][None, None]) ** 2 * [.9, 1.2, .7]).sum(-1); idx[solid] = free[d.argmin(-1)][solid]
    want = np.clip(r / 235, 0, 1); lum = PAL[ramp].max(1) / PAL[ramp].max(); idx[red] = ramp[np.abs(want[..., None] - lum).argmin(-1)][red]
    body = nd.binary_opening(solid, iterations=5); sh = np.zeros_like(body)
    for t in range(1, 23): sh |= nd.shift(body.astype(float), (t * .18, t), order=0) > .5
    sh &= ~solid; sh &= yy > 64 + np.maximum(0, xx - 160) * 1.1
    frames.append(idx); shadows.append(sh.astype(np.uint8)); print('opaque', solid.sum(), 'red', red.sum(), 'shadow', sh.sum())


def frame(a):
    ys, xs = np.where(a); x, y, x2, y2 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1; c = a[y:y2, x:x2]
    return dict(x=int(x), y=int(y), w=int(x2 - x), h=int(y2 - y), flags=3, color=(0, 0, 0, 0), res=0, pix=bytearray(c.tobytes()))


tslib.write_shp(sys.argv[2], W, H, [frame(a) for a in frames + shadows])
w2, h2, back = tslib.read_shp(sys.argv[2]); assert len(back) == 6 and (w2, h2) == (W, H)
pal = PAL.copy(); sheet = Image.new('RGB', (W * 3 * 3, H * 3), (112, 98, 74))
for i in range(3):
    c = np.full((H, W, 3), (112, 98, 74), float); c[shadows[i] > 0] *= .5; o = frames[i] > 0; c[o] = pal[frames[i]][o]
    sheet.paste(Image.fromarray(c.clip(0, 255).astype('uint8')).resize((W * 3, H * 3), Image.NEAREST), (W * 3 * i, 0))
sheet.save(G + 'sprite_frames.png')
