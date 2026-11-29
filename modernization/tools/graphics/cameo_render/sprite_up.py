"""sprite_up -- non-generative upscalers for paletted game sprites, plain numpy (+ PIL Lanczos for the reference filter).

All functions take float32 premultiplied RGBA (h, w, 4) in 0..1 and return the same.
  sharp_bilinear(a, fx, fy, band)  bilinear with the blend zone squeezed to `band` of a source pixel:  flat pixel
                                   interiors, a ~band*scale px soft edge between them.  (band=1 is plain bilinear,
                                   band->0 is nearest.)  Works for any non-integer scale.
  lanczos(a, w, h)                 Lanczos3 via PIL on premultiplied channels.
  scale2x(a)                       Scale2x / AdvMAME2x (EPX), exact-colour compare, one doubling; apply twice for 4x.
"""
import numpy as np
from PIL import Image


def _sample_axis(n_src, n_dst, band):
    """for each destination pixel: (i0, i1, t) source indices and blend with squeezed transition."""
    u = (np.arange(n_dst, dtype=np.float64) + 0.5) * n_src / n_dst - 0.5      # source coordinate of dst pixel centre
    i0 = np.floor(u).astype(int); f = u - i0
    f = np.clip((f - 0.5) / band + 0.5, 0, 1)
    return np.clip(i0, 0, n_src - 1), np.clip(i0 + 1, 0, n_src - 1), f.astype(np.float32)


def sharp_bilinear(a, w, h, band=0.30):
    sh, sw = a.shape[:2]
    y0, y1, ty = _sample_axis(sh, h, band); x0, x1, tx = _sample_axis(sw, w, band)
    top = a[y0][:, x0] * (1 - tx)[None, :, None] + a[y0][:, x1] * tx[None, :, None]
    bot = a[y1][:, x0] * (1 - tx)[None, :, None] + a[y1][:, x1] * tx[None, :, None]
    return top * (1 - ty)[:, None, None] + bot * ty[:, None, None]


def lanczos(a, w, h):
    chans = []
    for c in range(a.shape[2]):
        im = Image.fromarray(a[..., c].astype(np.float32), mode='F')
        chans.append(np.array(im.resize((w, h), Image.LANCZOS), dtype=np.float32))
    return np.clip(np.stack(chans, 2), 0, 1)


def nearest(a, w, h):
    sh, sw = a.shape[:2]
    return a[(np.arange(h) * sh // h)][:, (np.arange(w) * sw // w)]


def scale2x(a):
    """AdvMAME2x on RGBA. Neighbours compared on all four channels (premultiplied)."""
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge')
    P = p[1:-1, 1:-1]; A = p[:-2, 1:-1]; C = p[1:-1, 2:]; Bn = p[1:-1, :-2]; Dn = p[2:, 1:-1]   # up, right, left, down

    def eq(x, y):
        return np.all(np.abs(x - y) < 1e-4, axis=2, keepdims=True)
    U, R_, L_, D_ = A, C, Bn, Dn          # up, right, left, down
    ne = lambda x, y: ~eq(x, y)
    e0 = np.where(eq(L_, U) & ne(U, R_) & ne(L_, D_), L_, P)
    e1 = np.where(eq(U, R_) & ne(U, L_) & ne(R_, D_), R_, P)
    e2 = np.where(eq(L_, D_) & ne(L_, U) & ne(D_, R_), L_, P)
    e3 = np.where(eq(D_, R_) & ne(L_, D_) & ne(U, R_), R_, P)
    h, w = a.shape[:2]
    out = np.zeros((h * 2, w * 2, a.shape[2]), np.float32)
    out[0::2, 0::2] = e0; out[0::2, 1::2] = e1; out[1::2, 0::2] = e2; out[1::2, 1::2] = e3
    return out
