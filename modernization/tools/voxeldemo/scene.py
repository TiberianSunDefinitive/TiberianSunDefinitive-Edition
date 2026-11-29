"""scene -- a vehicle drawn the way Unit_Draw_Voxel draws it: hull, then turret and barrel in the engine's order,
each its own VoxelDrawSystem render, composed on one canvas. Output is the 'base picture' (colour = house-remapped
palette colour x true colour shade scale, exactly the unlit result of fs_gpusprite.sc) plus per-pixel real normal,
view position and AO for the lighting models."""
import math
import numpy as np
from voxcore import *

CANVAS = 192
DRAW_X = DRAW_Y = 96          # where the object's origin lands on the canvas


class Spec:
    def __init__(self, key, title, side, hull, turret=None, barrel=None, turret_offset=0, aircraft=False, folder_map=None):
        self.key, self.title, self.side, self.hull, self.turret, self.barrel = key, title, side, hull, turret, barrel
        self.turret_offset = turret_offset
        self.aircraft = aircraft


def radian_of(f):
    """As_Radian32 convention: f in [0,1), 0 = north, clockwise -> pi/2 - f * 2 pi."""
    return math.pi / 2.0 - f * 2.0 * math.pi


_MODELS = {}


def get_model(name):
    if name not in _MODELS:
        folder = os.path.join(GFX, 'voxels', name)
        if not os.path.isdir(folder):
            folder = DATA
        _MODELS[name] = Model(name, folder=folder)
    return _MODELS[name]


def dir4(f):
    return int(((f * 65536) + 0x2000) // 0x4000) & 3


class Base:
    """Unlit picture of one vehicle at one pose, with everything a lighting model needs, per pixel."""
    pass


def draw_vehicle(spec, body_f, turret_f=None, frame=0):
    iso = iso_view_matrix()
    body_rad = radian_of(body_f)
    main = M3.identity(); main.rotate_z(body_rad)
    comps = []                     # (model, matrix, tag)
    hull = get_model(spec.hull)
    comps.append((hull, iso * main, 0))
    if spec.turret and turret_f is not None:
        main_t = main.copy()
        main_t.translate(int(spec.turret_offset / 8), 0, 0) if False else main_t.translate(float(int(spec.turret_offset / 8)), 0, 0)
        main_t.rotate_z(radian_of(turret_f) - body_rad)
        barrel_m = main_t.copy()                       # pitch 0: the translate / rotate / translate dance cancels
        away = dir4(turret_f) in (0, 3)
        if spec.barrel and away:
            comps.append((get_model(spec.barrel), iso * barrel_m, 2))
        comps.append((get_model(spec.turret), iso * main_t, 1))
        if spec.barrel and not away:
            comps.append((get_model(spec.barrel), iso * barrel_m, 2))
    elif spec.barrel and not spec.turret:
        pass
    vpl = get_vpl()
    pal = house_palette(load_palette(), HOUSES[spec.side])
    tc = vpl.scale_table()
    H = W = CANVAS
    idx = np.full((H, W), -1, dtype=np.int32)      # index into the concatenated voxel table
    cat = dict(col=[], code=[], nview=[], pos=[], ao=[], sec=[], row=[], shaded=[])
    base = 0
    renders = []
    for model, mat, tag in comps:
        r = render_object(model, mat, frame, vpl, tag=tag)
        renders.append(r)
        v = r.vid                                    # 256x256 (voxel ids local to this render, -1 empty)
        cxi = int(r.center[0]); cyi = int(r.center[1])
        ys, xs = np.nonzero(v >= 0)
        dx = DRAW_X + cxi + xs - 128; dy = DRAW_Y + cyi + ys - 128
        ok = (dx >= 0) & (dx < W) & (dy >= 0) & (dy < H)
        idx[dy[ok], dx[ok]] = base + v[ys[ok], xs[ok]]
        for k in cat:
            cat[k].append(r.G[k])
        base += len(r.G['col'])
    for k in cat:
        cat[k] = np.concatenate(cat[k])
    base_img = Base()
    base_img.spec = spec
    base_img.mask = idx >= 0
    gi = np.maximum(idx, 0)
    base_img.palidx = np.where(base_img.mask, cat['col'][gi], 0)
    code = np.minimum(cat['code'][gi], SHADE_UNITY - 1)
    scale = tc[code].astype(np.float64) / SHADE_ONE
    base_img.scale = np.where(base_img.mask, scale, 1.0)
    rgb = pal[base_img.palidx] * base_img.scale[..., None]
    rgb = np.minimum(rgb, 255.0)
    base_img.rgb = np.where(base_img.mask[..., None], rgb, 0.0)       # 0..255 float, unlit day colour
    base_img.nview = np.where(base_img.mask[..., None], cat['nview'][gi], 0.0)     # real normal, view frame (x right, y up, z to viewer)
    base_img.pos = np.where(base_img.mask[..., None], cat['pos'][gi], 0.0)          # view-space position (units), z = depth toward viewer
    base_img.ao = np.where(base_img.mask, cat['ao'][gi], 1.0)
    base_img.sec = np.where(base_img.mask, cat['sec'][gi], -1)
    base_img.row = np.where(base_img.mask, cat['row'][gi], 0)
    base_img.filled = sum(r.filled for r in renders)
    base_img.renders = renders
    base_img.comps = comps
    base_img.pal = pal
    ncode = normal_code(base_img.nview.reshape(-1, 3)).reshape(H, W)
    base_img.ncode = np.where(base_img.mask, ncode, 0)
    base_img.ndec = np.where(base_img.mask[..., None], decode_normal(ncode.reshape(-1)).reshape(H, W, 3), 0.0)
    ys, xs = np.nonzero(base_img.mask)
    base_img.bbox = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
    return base_img
