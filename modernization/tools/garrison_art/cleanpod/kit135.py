"""Shared helpers for ca0001.py, ca0003.py, ca0005.py (clean, unfortified pods). All local: copy, warp, polygon."""
import sys, json, os, shutil
import numpy as np, cv2
from PIL import Image
T = 'F:/SUN-DEV/modernization/tools/garrison_art'; G = 'F:/SUN-DEV/modernization/graphics/garrison_art'
SS = 8
def load(k, d='fitted'): return np.array(Image.open(f'{G}/{d}/{k}/master4x.png').convert('RGBA')).astype(np.float32)
def pre(a): b = a / 255.0; b[..., :3] *= b[..., 3:]; return b
def unpre(b):
    o = b.copy(); al = np.maximum(o[..., 3:], 1e-6); o[..., :3] = np.where(b[..., 3:] > 0, o[..., :3] / al, 0)
    return np.clip(o * 255 + .5, 0, 255).astype(np.uint8)
def poly(shape, *pts):
    "antialiased mask 0..1; pixel n covers n..n+1"
    m = np.zeros((shape[0] * SS, shape[1] * SS), np.uint8)
    for p in pts: cv2.fillPoly(m, [np.round(np.array(p, float) * SS).astype(np.int32)], 1)
    return cv2.resize(m.astype(np.float32), (shape[1], shape[0]), interpolation=cv2.INTER_AREA)
def warp(src, M, shape):
    "premultiplied source through the 2x3 matrix M (source to target), supersampled"
    k = 4; A = np.vstack([M, [0, 0, 1]]); U = np.array([[k, 0, 0], [0, k, 0], [0, 0, 1.]]); H = np.array([[1, 0, -.5], [0, 1, -.5], [0, 0, 1.]])
    Hi = np.linalg.inv(H); F = H @ U @ A @ Hi
    b = cv2.warpAffine(src, F[:2], (shape[1] * k, shape[0] * k), flags=cv2.INTER_CUBIC)
    return np.clip(cv2.resize(b, (shape[1], shape[0]), interpolation=cv2.INTER_AREA), 0, 1)
def strip(src, p0, p1, q0, q1, hw, hw2=None, flip=False):
    "the bar p0-p1 (half width hw) laid along q0-q1"
    hw2 = hw2 or hw; p0, p1, q0, q1 = [np.array(v, float) for v in (p0, p1, q0, q1)]
    n = lambda a, b: np.array([-(b - a)[1], (b - a)[0]]) / np.linalg.norm(b - a)
    s = -1 if flip else 1
    M = cv2.getAffineTransform(np.float32([p0, p1, p0 + n(p0, p1) * hw]), np.float32([q0, q1, q0 + s * n(q0, q1) * hw2]))
    w = warp(src, M, src.shape); nn = n(q0, q1) * hw2
    return w * poly(src.shape, [q0 + nn, q1 + nn, q1 - nn, q0 - nn])[..., None]
def over(dst, lay): return lay + dst * (1 - lay[..., 3:])
def put(dst, lay, m): return dst * (1 - m[..., None]) + lay * m[..., None]
def shift(src, dx, dy):
    return cv2.warpAffine(src, np.float32([[1, 0, dx], [0, 1, dy]]), (src.shape[1], src.shape[0]), flags=cv2.INTER_NEAREST if float(dx).is_integer() and float(dy).is_integer() else cv2.INTER_CUBIC)
def mirror(src, cx): return warp(src, np.float32([[-1, 0, 2 * cx], [0, 1, 0]]), src.shape)
def solid(shape, rgb): b = np.ones((shape[0], shape[1], 4), np.float32); b[..., :3] = np.array(rgb, np.float32) / 255; return b
def gain(lay, g, add=0):
    o = lay.copy(); o[..., :3] = np.clip(o[..., :3] * np.array(g, np.float32) + add / 255. * o[..., 3:], 0, o[..., 3:]); return o
def tile(src, box, shape, seed=0):
    "opaque texture from a clean patch: mirrored tiling"
    x0, y0, x1, y1 = box; p = src[y0:y1, x0:x1]; p = np.concatenate([p, p[:, ::-1]], 1); p = np.concatenate([p, p[::-1]], 0)
    o = np.tile(p, (shape[0] // p.shape[0] + 2, shape[1] // p.shape[1] + 2, 1)); s = seed % p.shape[0]
    o = o[s:s + shape[0], s:s + shape[1]].copy(); o[..., 3] = 1; return o
def line(dst, a, b, w, rgb, al=1):
    a, b = np.array(a, float), np.array(b, float); n = np.array([-(b - a)[1], (b - a)[0]]) / np.linalg.norm(b - a) * w / 2
    return over(dst, solid(dst.shape, rgb) * (poly(dst.shape, [a + n, b + n, b - n, a - n]) * al)[..., None])
def save(key, new, old, zone, script):
    "new where zone, else the fitted pixel; crumbs dropped; old clean picture kept"
    o = old.astype(np.uint8); n = unpre(new); n[n[..., 3] < 6] = 0
    r = np.where(zone[..., None], n, o); c, lb, st, _ = cv2.connectedComponentsWithStats((r[..., 3] > 12).astype(np.uint8), connectivity=8)
    for i in range(1, c):
        if st[i, 4] < 30: r[cv2.dilate((lb == i).astype(np.uint8), np.ones((5, 5))) * zone * ((lb == i) | (lb == 0)) > 0] = 0
    ch = (r != o).any(2) & ((r[..., 3] > 0) | (o[..., 3] > 0))
    r = np.where(ch[..., None], r, o); d = f'{G}/clean/{key}'; b = f'{G}/superseded/clean_from_redraw/{key}'
    if os.path.isdir(d) and not os.path.isdir(b): os.makedirs(os.path.dirname(b), exist_ok=True); shutil.move(d, b)
    os.makedirs(d, exist_ok=True); Image.fromarray(r).save(d + '/master4x.png'); Image.fromarray(ch.astype(np.uint8) * 255).save(d + '/mask.png')
    f = json.load(open(f'{G}/fitted/{key}/fit.json')); f['clean'] = {'from': 'fitted', 'script': 'cleanpod/' + script}
    json.dump(f, open(d + '/fit.json', 'w')); print(key, 'changed', int(ch.sum()))
def sprite(k):
    sys.path.insert(0, T); import prep as P
    f = json.load(open(f'{G}/fitted/{k}/fit.json')); o, _ = P.body(f['name'], f['th'], 0)
    return P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), f['box'], 0)
def noise(shape, size, seed=1):
    r = np.random.default_rng(seed); a = r.random((int(shape[0] / size) + 3, int(shape[1] / size) + 3)).astype(np.float32)
    return cv2.resize(a, None, fx=size, fy=size, interpolation=cv2.INTER_CUBIC)[:shape[0], :shape[1]]
def worn_line(dst, key, part, k=.64, rust=1.):
    "house-colour line as the bare edge of the sprite: darker worn steel, crisp rust where the sprite has it"
    o = cv2.resize(sprite(key)[..., :3].astype(np.float32), (dst.shape[1], dst.shape[0]), interpolation=cv2.INTER_NEAREST)
    ru = np.clip((o[..., 0] - o[..., 2] - 22) / 25, 0, 1); ru = cv2.GaussianBlur(cv2.dilate(ru.astype(np.float32), np.ones((5, 5))), (0, 0), 5)
    ru = np.clip((ru * .8 + noise(ru.shape, 5.1, 5) * .75 + noise(ru.shape, 1.6, 6) * .35 - 1.08) * 6, 0, 1) * .75 * rust
    g = dst[..., :3].mean(2); t = k * (1 + (noise(ru.shape, 9, 2) - .5) * .16 + (noise(ru.shape, 1.2, 3) - .5) * .10)
    st = np.dstack([g * t] * 3) * np.array([1.0, 1.0, .98]); rs = np.dstack([g * .60, g * .41, g * .26])
    c = st * (1 - ru[..., None]) + rs * ru[..., None]; n = dst.copy(); p = part[..., None]
    n[..., :3] = dst[..., :3] * (1 - p) + c * p; return n.astype(np.float32)
def accent(key): return np.array(Image.open(f'{G}/fitted/{key}/accent4x.png')).astype(np.float32) / 255
def rust(dst, key, part, rgb=(112, 66, 30), al=.7, grow=5, seed=11):
    "crisp rust where the sprite has it"
    o = cv2.resize(sprite(key)[..., :3].astype(np.float32), (dst.shape[1], dst.shape[0]), interpolation=cv2.INTER_NEAREST)
    r = (np.clip((o[..., 0] - o[..., 2] - 18) / 20, 0, 1)).astype(np.float32); r = cv2.GaussianBlur(cv2.dilate(r, np.ones((grow, grow))), (0, 0), 2.5)
    m = np.clip((r * .9 + noise(r.shape, 4.3, seed) * .6 + noise(r.shape, 1.5, seed + 1) * .35 - 1.0) * 5, 0, 1)
    t = 1 + (noise(r.shape, 1.1, seed + 2) - .5) * .35; c = solid(dst.shape, rgb); c[..., :3] *= t[..., None]; c = np.clip(c, 0, 1)
    w = (m * al * part)[..., None]; n = dst.copy(); n[..., :3] = dst[..., :3] * (1 - w) + c[..., :3] * w * dst[..., 3:]; return n
