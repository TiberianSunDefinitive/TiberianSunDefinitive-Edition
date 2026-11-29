import numpy as np
from PIL import Image
from scipy import ndimage, optimize

EARTH = None
EARTH_PATH = '/tmp/claude-0/-home-claude/6667a80e-4007-5995-920f-0692f380552e/scratchpad/earth/EARTHMAP.PNG'
def earth():
    global EARTH
    if EARTH is None:
        a = np.asarray(Image.open(EARTH_PATH))[..., 0].astype(np.float32) / 255
        EARTH = ndimage.uniform_filter(a, 3)
    return EARTH

def sample_land(lat, lon):
    e = earth(); H, W = e.shape
    x = ((lon + 180) / 360 * W).astype(int) % W
    y = np.clip(((90 - lat) / 180 * H).astype(int), 0, H - 1)
    return e[y, x]

D = np.pi / 180

def inverse(params, x, y):
    """image px -> lat, lon (orthographic about lat0, lon0, radius R px, rotation rot deg, centre cx, cy)."""
    lat0, lon0, R, rot, cx, cy = params[:6]
    e2, e3, e4 = (list(params[6:9]) + [0.0, 0.0, 0.0])[:3]
    t = rot * D
    dx0 = x - cx; dy0 = y - cy
    dx = dx0 + dy0 * e2
    dy = dx0 * e3 + dy0 * (1 + e4)
    u = (dx * np.cos(t) + dy * np.sin(t)) / R
    v = -(-dx * np.sin(t) + dy * np.cos(t)) / R
    rho = np.sqrt(u * u + v * v)
    ok = rho < 0.999
    c = np.arcsin(np.clip(rho, 0, 0.999))
    p0 = lat0 * D
    with np.errstate(invalid='ignore', divide='ignore'):
        lat = np.arcsin(np.clip(np.cos(c) * np.sin(p0) + np.where(rho > 1e-9, v * np.sin(c) * np.cos(p0) / np.maximum(rho, 1e-9), 0), -1, 1))
        lon = lon0 * D + np.arctan2(u * np.sin(c), rho * np.cos(c) * np.cos(p0) - v * np.sin(c) * np.sin(p0))
    return lat / D, (lon / D + 180) % 360 - 180, ok

def forward(params, lat, lon):
    lat0, lon0, R, rot, cx, cy = params
    p, l, p0, l0 = lat * D, lon * D, lat0 * D, lon0 * D
    u = np.cos(p) * np.sin(l - l0)
    v = np.cos(p0) * np.sin(p) - np.sin(p0) * np.cos(p) * np.cos(l - l0)
    front = np.sin(p0) * np.sin(p) + np.cos(p0) * np.cos(p) * np.cos(l - l0) > 0
    t = rot * D
    X = cx + (u * np.cos(t) - (-v) * np.sin(t)) * R
    Y = cy + (u * np.sin(t) + (-v) * np.cos(t)) * R
    return X, Y, front

def map_area():
    m = Image.new('L', (640, 400), 0)
    from PIL import ImageDraw
    ImageDraw.Draw(m).polygon([(2, 2), (637, 2), (637, 134), (570, 134), (406, 300), (2, 300)], fill=255)
    return np.asarray(m) > 0

def image_land(rgb):
    r, g, b = [rgb[..., i].astype(np.int32) for i in range(3)]
    sea = (b - r >= 7) & (b >= g - 2)
    # Graticule lines are thin cyan strokes across the land: open them away, then drop
    # the small specks either way.
    sea = ndimage.binary_opening(sea, structure=np.ones((3, 3)), iterations=1)
    lab, n = ndimage.label(sea)
    if n:
        sizes = ndimage.sum(sea, lab, range(1, n + 1))
        sea = np.isin(lab, 1 + np.nonzero(sizes >= 150)[0])
    land = ~sea
    lab, n = ndimage.label(land)
    if n:
        sizes = ndimage.sum(land, lab, range(1, n + 1))
        land = np.isin(lab, 1 + np.nonzero(sizes >= 12)[0])
    return land.astype(np.float32)


def score(params, xs, ys, target, weights):
    lat, lon, ok = inverse(params, xs, ys)
    s = sample_land(lat, lon)
    s = np.where(ok, s, 0.0)
    return float(np.sum(weights * np.abs(s - target)) / np.sum(weights))

def fit(rgb, guess, coarse=True):
    area = map_area()
    land = ndimage.uniform_filter(image_land(rgb), 3)
    ys, xs = np.nonzero(area)
    tgt = land[ys, xs]
    # Emphasise pixels near coasts (where the information is).
    grad = ndimage.gaussian_gradient_magnitude(land, 2)[ys, xs]
    w = 0.25 + grad * 8
    step = 3
    sx, sy, st, sw = xs[::step], ys[::step], tgt[::step], w[::step]
    best = None
    lat0, lon0, R = guess
    if coarse:
        for dlat in (-6, -3, 0, 3, 6):
            for dlon in (-8, -4, 0, 4, 8):
                for k in (0.6, 0.75, 0.9, 1.1, 1.35, 1.7):
                    for rot in (-8, -4, 0, 4, 8):
                        p = (lat0 + dlat, lon0 + dlon, R * k, rot, 320, 150)
                        s = score(p, sx, sy, st, sw)
                        if best is None or s < best[0]:
                            best = (s, p)
        p = best[1]
    else:
        p = (lat0, lon0, R, 0, 320, 150)
    p = list(p)[:6] + [0.0, 0.0, 0.0]
    for it in range(3):
        res = optimize.minimize(lambda q: score(q, sx, sy, st, sw), p, method='Powell',
                                options={'xtol': 1e-3, 'ftol': 1e-5, 'maxfev': 6000})
        p = res.x
    full = score(p, xs, ys, tgt, w)
    agree = 1 - score(p, xs, ys, (land[ys, xs] > 0.5).astype(np.float32), np.ones_like(tgt))
    return p, full, agree

def check_image(rgb, p, out):
    ys, xs = np.mgrid[0:400, 0:640]
    lat, lon, ok = inverse(p, xs.ravel().astype(float), ys.ravel().astype(float))
    s = sample_land(lat, lon).reshape(400, 640)
    edge = (s > 0.5) != ndimage.binary_erosion(s > 0.5)
    img = rgb.copy()
    img[edge] = [255, 0, 255]
    Image.fromarray(img).save(out)


def chamfer(rgb, p):
    """Mean distance in image px from each image coastline pixel to the fitted coastline."""
    area = map_area()
    land = image_land(rgb) > 0.5
    e_img = (land != ndimage.binary_erosion(land)) & ndimage.binary_erosion(area, iterations=4)
    ys, xs = np.mgrid[0:400, 0:640]
    lat, lon, ok = inverse(p, xs.ravel().astype(float), ys.ravel().astype(float))
    s = sample_land(lat, lon).reshape(400, 640) > 0.5
    e_fit = s != ndimage.binary_erosion(s)
    dist = ndimage.distance_transform_edt(~e_fit)
    d = dist[e_img]
    return float(np.median(d)), float(np.mean(np.minimum(d, 30)))
