"""voxcore -- offline port of OpenTS's voxel rasteriser (read-only use of the engine sources).

Reproduces, step by step, what voxdrsys.cpp / voxlib.cpp / voxtc.h do for a vehicle in the GPU world
view: Matrix3D maths, Prep_For_Object, section sort, Render_Object's 8.8 fixed point projection,
the lit forward/reverse drawers (two-pixel splat, last write wins), Precalculate_Normal_Lookup,
the pinhole fill, the true colour shade scale (Fit_Scale_Table) and the turret compositing.
Besides the colour it keeps, per pixel, the winning voxel's real view-space normal, its view-space
position (depth) and its ambient occlusion, so a lighting model can be applied afterwards.

Nothing here writes to the engine tree.
"""
import math, os, re, struct
import numpy as np

ROOT = r'C:\Westwood\SUN'
GFX = ROOT + r'\modernization\graphics'
ENGINE = ROOT + r'\OpenTS-src\code'
HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, 'data')

F32 = np.float32

# VoxelRenderOrientations: reversed, corner0, cornerX, cornerY, cornerZ, ZIndexFactor, YIndexFactor, XIndexStride, YIndexStride
ORIENT = [(0, 0, 3, 1, 4, 1, 1, -1, -1), (0, 1, 2, 0, 5, 1, 0, -1, 1), (0, 2, 1, 3, 6, 0, 0, 1, 1), (0, 3, 0, 2, 7, 0, 1, 1, -1),
          (1, 4, 7, 5, 0, 1, 1, -1, -1), (1, 5, 6, 4, 1, 1, 0, -1, 1), (1, 6, 5, 7, 2, 0, 0, 1, 1), (1, 7, 4, 6, 3, 0, 1, 1, -1)]
NEUTRAL = 16            # VOXEL_PALETTE_LOOKUP_NEUTRAL
SHADE_STEPS = 8
SHADE_UNITY = 255
SHADE_ONE = 8192
NORMAL_GRID = 15
BW = BH = 256           # VOXEL_BITMAP_WIDTH / HEIGHT


# ----------------------------------------------------------------------------------------------
# Matrix3D (matrix3d.cpp): rows of 4 floats, float storage, double accumulation
# ----------------------------------------------------------------------------------------------
class M3:
    def __init__(self, rows=None):
        self.r = np.zeros((3, 4), dtype=np.float32) if rows is None else np.array(rows, dtype=np.float32).reshape(3, 4)

    @staticmethod
    def identity():
        m = M3(); m.r[0, 0] = m.r[1, 1] = m.r[2, 2] = 1.0; return m

    def copy(self):
        return M3(self.r.copy())

    def _rot(self, a, b, s, c, flip):
        # new[a] = c*a + s*b ; new[b] = -s*a + c*b   (Rotate_X: a=Y,b=Z ; Rotate_Z: a=X,b=Y ; Rotate_Y: new[X]=c*X - s*Z, new[Z]=s*X + c*Z)
        for i in range(3):
            t1 = float(self.r[i, a]); t2 = float(self.r[i, b])
            if not flip:
                self.r[i, a] = c * t1 + s * t2
                self.r[i, b] = -s * t1 + c * t2
            else:
                self.r[i, a] = c * t1 - s * t2
                self.r[i, b] = s * t1 + c * t2

    def rotate_x(self, th):
        s = float(np.float32(math.sin(th))); c = float(np.float32(math.cos(th))); self._rot(1, 2, s, c, False)

    def rotate_y(self, th):
        s = float(np.float32(math.sin(th))); c = float(np.float32(math.cos(th))); self._rot(0, 2, s, c, True)

    def rotate_z(self, th):
        s = float(np.float32(math.sin(th))); c = float(np.float32(math.cos(th))); self._rot(0, 1, s, c, False)

    def translate(self, x, y, z):
        # Translate_X/Y/Z are applied one after another in Translate(Vector3)
        for ax, v in ((0, x), (1, y), (2, z)):
            for i in range(3):
                self.r[i, 3] = float(self.r[i, 3]) + float(self.r[i, ax]) * float(F32(v))

    def get_translation(self):
        return self.r[:, 3].copy()

    def __mul__(self, o):
        A = self.r.astype(np.float64); B = o.r.astype(np.float64)
        c = np.zeros((3, 4))
        c[:, :3] = A[:, :3] @ B[:, :3]
        c[:, 3] = A[:, :3] @ B[:, 3] + A[:, 3]
        return M3(c)

    def point(self, v):      # operator * (Matrix3D, Vector3): double, narrow once
        v = np.asarray(v, dtype=np.float64)
        return (self.r[:, :3].astype(np.float64) @ v + self.r[:, 3].astype(np.float64)).astype(np.float32)

    def rotate_vector(self, v):   # Rotate_Vector: float products
        v = np.asarray(v, dtype=np.float32)
        out = np.zeros(3, dtype=np.float32)
        for i in range(3):
            out[i] = F32(F32(F32(self.r[i, 0] * v[0]) + F32(self.r[i, 1] * v[1])) + F32(self.r[i, 2] * v[2]))
        return out

    def ortho_inverse(self):
        s = self.r; inv = np.zeros((3, 4), dtype=np.float32)
        inv[:, :3] = s[:, :3].T
        for i in range(3):
            inv[i, 3] = -(inv[i, 0] * s[0, 3] + inv[i, 2] * s[2, 3] + inv[i, 1] * s[1, 3])
        return M3(inv)


RAD_45 = 45 * (math.pi / 180.0)   # globals.cpp: ONE_RAD multiples; checked below against the 1999 values
RAD_60 = 60 * (math.pi / 180.0)


def iso_view_matrix():
    m = M3.identity(); m.rotate_x(-RAD_60); m.rotate_z(-RAD_45); return m


DEFAULT_LIGHT_ANGLE = float(np.float32(45 * (3.1415 / 180.0)))


def voxel_light_source():
    m = M3.identity(); m.rotate_y(DEFAULT_LIGHT_ANGLE)
    return m.point(np.array([-1, 0, 0], dtype=np.float32))     # VoxelLightSource = mtx * (-1,0,0)


# ----------------------------------------------------------------------------------------------
# Static data: normal tables (parsed from voxlib.cpp), VPL, palette, house ramps
# ----------------------------------------------------------------------------------------------
_NT = None


def normal_tables():
    global _NT
    if _NT is None:
        txt = open(ENGINE + r'\voxlib.cpp', errors='replace').read()
        _NT = {}
        for m in re.finditer(r'float VoxelNormals(\d)\[\]\[3\] = \{(.*?)\n\};', txt, re.S):
            body = re.sub(r'//[^\n]*', '', m.group(2))
            nums = re.findall(r'[-+]?\d*\.\d+(?:[eE][-+]?\d+)?|[-+]?\d+(?:[eE][-+]?\d+)?', body)
            _NT[int(m.group(1))] = np.array(nums, dtype=np.float64).astype(np.float32).reshape(-1, 3)
    return _NT


class VPL:
    def __init__(self, path=None):
        d = open(path or os.path.join(DATA, 'VOXELS.VPL'), 'rb').read()
        self.remap_start, self.remap_end, self.lut_count, self.unused = struct.unpack_from('<IIII', d, 0)
        self.colors = np.frombuffer(d, np.uint8, 768, 16).reshape(256, 3).astype(np.float64)
        self.lut = np.frombuffer(d, np.uint8, self.lut_count * 256, 16 + 768).reshape(self.lut_count, 256).copy()
        self._scale_rows = None
        self._tc = None

    def scale_table(self):
        """Fit_Scale_Table (voxdrsys.cpp): shade code -> scale 3.13 (uint16)."""
        if self._tc is not None:
            return self._tc
        rows = self.lut_count if 0 < self.lut_count <= 32 else 32
        scale = np.zeros(32)
        P = self.colors[1:]
        for row in range(rows):
            Q = self.colors[self.lut[row][1:]]
            num = float((P * Q).sum()); den = float((P * P).sum())
            scale[row] = num / den if den > 0 else row / NEUTRAL
        tc = np.zeros(256, dtype=np.uint16)
        for code in range(SHADE_UNITY):
            f = code / SHADE_STEPS
            i0 = min(int(f), rows - 1); i1 = min(i0 + 1, rows - 1)
            t = (f - i0) if i1 > i0 else 0.0
            s = scale[i0] + (scale[i1] - scale[i0]) * t
            tc[code] = int(min(max(int(math.floor(s * SHADE_ONE + 0.5)), 0), 65535))
        tc[SHADE_UNITY] = SHADE_ONE
        self._tc = tc
        return tc


def load_palette(name='UNITTEM.PAL'):
    d = open(os.path.join(DATA, name), 'rb').read()
    return np.array([[d[i * 3 + c] * 255 // 63 for c in range(3)] for i in range(256)], dtype=np.float64)


def hsv_to_rgb255(h, s, v):
    """HSVClass -> RGB, all 0..255 (hue 0..255 = 0..360 degrees)."""
    h = (h / 255.0) * 6.0; s = s / 255.0; v = v / 255.0
    i = int(math.floor(h)) % 6; f = h - math.floor(h)
    p = v * (1 - s); q = v * (1 - s * f); t = v * (1 - s * (1 - f))
    r, g, b = [(v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q)][i]
    return np.array([r, g, b]) * 255.0


def house_palette(base, hsv):
    """Build_Converter (scheme.cpp): entries 16..31 become the scheme's ramp. hsv = (hue, sat, value) 0..255."""
    hue, sat, val = hsv
    pal = base.copy()
    cos_step = math.radians(14.0 / 3.0); sin_step = math.radians(8.0 / 3.0)
    for i in range(16):
        cosv = math.radians(20) + i * cos_step; sinv = math.radians(50) + i * sin_step
        if i == 0:
            cosv = math.radians(360.0 / 32.0)
        s = int(math.sin(sinv) * sat); v = int(math.cos(cosv) * val)
        pal[16 + i] = np.round(hsv_to_rgb255(hue, s, v))
    return pal


HOUSES = {'GDI': (34, 160, 255), 'Nod': (0, 235, 255)}      # rules.ini [Colors] Gold, DarkRed


# ----------------------------------------------------------------------------------------------
# VXL / HVA
# ----------------------------------------------------------------------------------------------
class Section:
    pass


def decode_columns(d, body, sec):
    """Forward parse of every column (Draw_Voxel_Regular_*): returns arrays (x, y, z, colour, normal) in data order,
    and checks the reverse parse sees the same voxels."""
    xs, ys, zs = sec.xs, sec.ys, sec.zs
    X = []; Y = []; Z = []; C = []; N = []
    starts = np.frombuffer(d, '<i4', xs * ys, body + sec.so)
    ends = np.frombuffer(d, '<i4', xs * ys, body + sec.eo)
    base = body + sec.do
    bad = 0
    for col in range(xs * ys):
        st = int(starts[col])
        if st < 0:
            continue
        x = col % xs; y = col // xs
        p = base + st; remaining = zs; z = 0
        cx = []
        while remaining > 0:
            delta = d[p]; p += 1; z += delta; remaining -= delta
            run = d[p]; p += 1
            for _ in range(run):
                cx.append((x, y, z, d[p], d[p + 1])); p += 2; z += 1
            remaining -= run
            p += 1
        # reverse parse, for the cross-check
        q = base + int(ends[col]); remaining = zs; z = zs; rv = []
        while remaining > 0:
            run = d[q]; q -= 1
            for _ in range(run):
                n = d[q]; q -= 1; c = d[q]; q -= 1
                z -= 1; rv.append((x, y, z, c, n))
            q -= 1
            delta = d[q]; q -= 1; z -= delta; remaining -= delta + run
        if sorted(rv) != sorted(cx):
            bad += 1
        for t in cx:
            X.append(t[0]); Y.append(t[1]); Z.append(t[2]); C.append(t[3]); N.append(t[4])
    sec.parse_mismatch = bad
    return [np.array(a, dtype=np.int32) for a in (X, Y, Z, C, N)]


class Model:
    def __init__(self, name, folder=None, vxl=None, hva=None):
        folder = folder or os.path.join(GFX, 'voxels', name)
        vxl = vxl or os.path.join(folder, name + '.VXL')
        hva = hva or os.path.join(folder, name + '.HVA')
        self.name = name
        d = open(vxl, 'rb').read()
        assert d[:15] == b'Voxel Animation', vxl
        pal_count, nlay, ntail, bodysize = struct.unpack_from('<IIII', d, 16)
        base = 32 + 770 * pal_count
        body = base + 28 * nlay
        tail = body + bodysize
        self.layer_info = [struct.unpack_from('<i', d, base + 28 * i + 16)[0] for i in range(nlay)]
        self.tails = []
        for i in range(ntail):
            t = tail + 92 * i
            s = Section()
            s.so, s.eo, s.do = struct.unpack_from('<III', d, t)
            s.scale = struct.unpack_from('<f', d, t + 12)[0]
            s.minb = np.array(struct.unpack_from('<3f', d, t + 64), dtype=np.float32)
            s.maxb = np.array(struct.unpack_from('<3f', d, t + 76), dtype=np.float32)
            s.xs, s.ys, s.zs, s.ntype = struct.unpack_from('<4B', d, t + 88)
            s.vx, s.vy, s.vz, s.vc, s.vn = decode_columns(d, body, s)
            s.ao = None
            self.tails.append(s)
        self.layer_count = nlay
        # HVA
        h = open(hva, 'rb').read()
        frames, lcount = struct.unpack_from('<II', h, 16)
        off = 24 + 16 * lcount
        self.frame_count = frames
        scale = self.tails[self.layer_info[0]].scale
        self.mats = []
        for f in range(frames):
            row = []
            for l in range(lcount):
                m = np.array(struct.unpack_from('<12f', h, off), dtype=np.float32).reshape(3, 4); off += 48
                m[:, 3] = (np.float32(scale) * m[:, 3]).astype(np.float32)     # MotionLibrary::Scale
                row.append(M3(m))
            self.mats.append(row)

    def section(self, layer):
        return self.tails[self.layer_info[layer]]

    def layer_matrix(self, layer, frame=0):
        return self.mats[frame][layer]


def section_ao(sec):
    """Ambient occlusion from the voxel grid itself: 15 samples per voxel in the hemisphere around its (section space)
    normal at 1.5, 2.5 and 3.5 voxels; the occupied share darkens (0.55 .. 1)."""
    if sec.ao is not None:
        return sec.ao
    occ = np.zeros((sec.xs, sec.ys, sec.zs), dtype=bool)
    occ[sec.vx, sec.vy, sec.vz] = True
    tab = normal_tables().get(sec.ntype)
    n = len(sec.vx)
    if tab is None:
        sec.ao = np.ones(n, dtype=np.float32); return sec.ao
    nrm = tab[np.minimum(sec.vn, len(tab) - 1)].astype(np.float64)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-6)
    # tangent basis
    a = np.where(np.abs(nrm[:, 2:3]) < 0.9, np.array([[0, 0, 1.0]]), np.array([[1.0, 0, 0]]))
    t1 = np.cross(nrm, a); t1 /= np.maximum(np.linalg.norm(t1, axis=1, keepdims=True), 1e-6)
    t2 = np.cross(nrm, t1)
    dirs = [nrm, nrm + 0.8 * t1, nrm - 0.8 * t1, nrm + 0.8 * t2, nrm - 0.8 * t2]
    pos = np.stack([sec.vx, sec.vy, sec.vz], 1).astype(np.float64) + 0.5
    hit = np.zeros(n); cnt = 0
    for dv in dirs:
        dv = dv / np.maximum(np.linalg.norm(dv, axis=1, keepdims=True), 1e-6)
        for r in (1.5, 2.5, 3.5):
            q = np.floor(pos + dv * r).astype(np.int64)
            ok = (q[:, 0] >= 0) & (q[:, 0] < sec.xs) & (q[:, 1] >= 0) & (q[:, 1] < sec.ys) & (q[:, 2] >= 0) & (q[:, 2] < sec.zs)
            h = np.zeros(n, dtype=bool)
            h[ok] = occ[q[ok, 0], q[ok, 1], q[ok, 2]]
            hit += h; cnt += 1
    sec.ao = (1.0 - 0.45 * hit / cnt).astype(np.float32)
    return sec.ao


# ----------------------------------------------------------------------------------------------
# Precalculate_Normal_Lookup (voxlib.cpp), float32 step by step
# ----------------------------------------------------------------------------------------------
def precalc_normal_lookup(table, light, up, top_row=17):
    WRAP = F32(0.30); AMBIENT = F32(0.24); GAIN = F32(1.06); SKY = F32(0.35)
    n = table.astype(np.float32)
    light = np.asarray(light, dtype=np.float32); up = np.asarray(up, dtype=np.float32)
    dot_l = F32(n[:, 0] * light[0]) + F32(n[:, 1] * light[1]); dot_l = F32(dot_l + F32(n[:, 2] * light[2]))
    diffuse = F32(F32(dot_l + WRAP) / F32(F32(1.0) + WRAP))
    diffuse = np.where(diffuse < 0, F32(0), diffuse).astype(np.float32)
    dot_u = F32(n[:, 0] * up[0]) + F32(n[:, 1] * up[1]); dot_u = F32(dot_u + F32(n[:, 2] * up[2]))
    ambient = F32(AMBIENT * F32(F32(1.0) + F32(SKY * dot_u)))
    bright = F32(F32(ambient + F32(F32(F32(1.0) - ambient) * diffuse)) * GAIN)
    row = np.floor(F32(F32(bright * F32(NEUTRAL)) + F32(0.5))).astype(np.int64)
    row = np.clip(row, 0, top_row)
    x = F32(F32(bright * F32(NEUTRAL)) * F32(SHADE_STEPS))
    code = np.where(x >= 0, np.floor(x + 0.5), -np.floor(-x + 0.5)).astype(np.int64)
    code = np.clip(code, 0, top_row * SHADE_STEPS)
    tr = np.full(256, NEUTRAL, dtype=np.int64); cd = np.full(256, NEUTRAL * SHADE_STEPS, dtype=np.int64)
    tr[:len(row)] = row; cd[:len(row)] = code
    tr[253:] = NEUTRAL; cd[253:] = NEUTRAL * SHADE_STEPS
    return tr, cd


def normal_code(v):
    """VoxelTc::Normal_Code for an array of vectors (N,3) -> uint8 codes 1..225 (0 for zero)."""
    v = v.astype(np.float32)
    s = np.abs(v).sum(1)
    ok = s >= 1e-6
    vv = v / np.where(ok, s, 1)[:, None]
    x, y, z = vv[:, 0], vv[:, 1], vv[:, 2]
    u = x.copy(); w = y.copy()
    neg = z < 0
    u[neg] = ((1 - np.abs(y)) * np.where(x >= 0, 1, -1))[neg]
    w[neg] = ((1 - np.abs(x)) * np.where(y >= 0, 1, -1))[neg]
    g = NORMAL_GRID - 1
    iu = np.clip(np.floor((u * 0.5 + 0.5) * g + 0.5).astype(np.int64), 0, g)
    iv = np.clip(np.floor((w * 0.5 + 0.5) * g + 0.5).astype(np.int64), 0, g)
    code = (1 + iu * NORMAL_GRID + iv).astype(np.uint8)
    code[~ok] = 0
    return code


def decode_normal(code):
    """Decode_Normal (fs_gpusprite.sc)."""
    c = code.astype(np.float32) - 1.0
    iu = np.floor((c + 0.5) / 15.0); iv = c - iu * 15.0
    ex = iu * (2.0 / 14.0) - 1.0; ey = iv * (2.0 / 14.0) - 1.0
    nz = 1.0 - np.abs(ex) - np.abs(ey)
    nx = ex.copy(); ny = ey.copy()
    neg = nz < 0
    sx = np.where(ex >= 0, 1.0, -1.0); sy = np.where(ey >= 0, 1.0, -1.0)
    nx = np.where(neg, (1.0 - np.abs(ey)) * sx, nx)
    ny = np.where(neg, (1.0 - np.abs(ex)) * sy, ny)
    n = np.stack([nx, ny, nz], 1).astype(np.float32)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)


# ----------------------------------------------------------------------------------------------
# One render (Reset, Prep_For_Object per layer, Render) -> pixel buffers
# ----------------------------------------------------------------------------------------------
def lround(v):
    return int(math.floor(abs(v) + 0.5)) * (1 if v >= 0 else -1)


def fixed16(v):
    return lround(v * 256.0) & 0xFFFF


class Render:
    """Result of one VoxelDrawSystem::Render: pixel attribute buffers in the 256x256 draw buffer (flat, +2 slack)."""
    pass


def render_object(model, matrix, frame=0, vpl=None, light_src=None, tag=0, want_debug=False):
    """matrix = Get_Isometric_View_Matrix() * main_matrix (what Draw_Voxel receives).
    Returns Render with: vid (int32 per buffer pixel, -1 empty) and per-voxel arrays."""
    vpl = vpl or get_vpl()
    light_src = voxel_light_source() if light_src is None else light_src
    mtx2 = matrix
    iso = iso_view_matrix()
    up_view = iso.rotate_vector(np.array([0, 0, 1], dtype=np.float32))
    zs_sign = -1.0 if up_view[2] < 0 else 1.0
    tabs = normal_tables()
    secs = []
    minb = np.array([10000, 10000, 10000], dtype=np.float32); maxb = np.array([-10000, -10000, -10000], dtype=np.float32)
    for layer in range(model.layer_count):
        sec = model.section(layer)
        lm = model.layer_matrix(layer, frame)
        transform = mtx2 * lm                                    # VoxelCameraMatrix is identity
        mn = np.array([10000, 10000, 10000], dtype=np.float32); mx = np.array([-10000, -10000, -10000], dtype=np.float32)
        anchor = 0
        corners = []
        lo, hi = sec.minb, sec.maxb
        local = [(hi[0], hi[1], lo[2]), (hi[0], lo[1], lo[2]), (lo[0], lo[1], lo[2]), (lo[0], hi[1], lo[2]),
                 (hi[0], hi[1], hi[2]), (hi[0], lo[1], hi[2]), (lo[0], lo[1], hi[2]), (lo[0], hi[1], hi[2])]
        for i, c in enumerate(local):
            bc = transform.point(c); bc[1] = -bc[1]
            corners.append(bc)
            if bc[0] < mn[0]: mn[0] = bc[0]
            if bc[0] > mx[0]: mx[0] = bc[0]
            if bc[1] < mn[1]: mn[1] = bc[1]
            if bc[1] > mx[1]: mx[1] = bc[1]
            if bc[2] < mn[2]: mn[2] = bc[2]; anchor = i
            if bc[2] > mx[2]: mx[2] = bc[2]
        for k in range(3):
            if mn[k] < minb[k]: minb[k] = mn[k]
            if mx[k] > maxb[k]: maxb[k] = mx[k]
        # Prep_For_Object: the light and sky in section space
        inv = transform.ortho_inverse()
        l = inv.rotate_vector(light_src); u = inv.rotate_vector(up_view)
        ll = F32(np.sqrt(F32(F32(l[0] * l[0]) + F32(l[1] * l[1]) + F32(l[2] * l[2]))))
        ul = F32(np.sqrt(F32(F32(u[0] * u[0]) + F32(u[1] * u[1]) + F32(u[2] * u[2]))))
        light_len = F32(np.sqrt(F32(F32(light_src[0] * light_src[0]) + F32(light_src[1] * light_src[1]) + F32(light_src[2] * light_src[2]))))
        s_light = (l * F32(light_len / ll)).astype(np.float32)
        s_up = (u * F32(F32(1.0) / ul)).astype(np.float32)
        rot = transform.r[:, :3].astype(np.float64)
        secs.append(dict(sec=sec, layer=layer, transform=transform, corners=corners, min=mn, max=mx, anchor=anchor,
                         light=s_light, up=s_up, rot=rot))
    # exchange sort by MaxBounds.Z (Render)
    order = list(range(len(secs)))
    n = len(order)
    for index in range(1, n):
        for index2 in range(index, n):
            first = order[index - 1]; second = order[index2]
            if secs[first]['max'][2] > secs[second]['max'][2]:
                order[index - 1] = second; order[index2] = first
    center = (F32(F32(maxb + minb) * F32(0.5)))
    width = int(maxb[0] - minb[0]); height = int(maxb[1] - minb[1])
    out = Render()
    out.width = width; out.height = height
    out.center = center
    out.bounds_x = BW // 2 - width // 2 - 4; out.bounds_y = BH // 2 - height // 2 - 4
    out.bounds_w = width + 8; out.bounds_h = height + 8
    out.point_x = int(center[0]) - (width + 8) // 2; out.point_y = int(center[1]) - (height + 8) // 2
    out.orient = [secs[i]['anchor'] for i in order]
    out.T = []
    vid = np.full(BW * BH + 2, -1, dtype=np.int64)
    # per-voxel global arrays
    G = dict(col=[], code=[], nview=[], pos=[], ao=[], sec=[], row=[], nraw=[], shaded=[])
    gbase = 0
    for oi in order:
        S = secs[oi]; sec = S['sec']
        o = ORIENT[S['anchor']]
        reversed_, c0, cx, cy, cz, zf, yf, sx, sy = o
        C = S['corners']
        def fx(a, b, size):
            return fixed16(float(F32(C[a][0] - C[b][0])) / float(size))
        def fy(a, b, size):
            return fixed16(float(F32(C[a][1] - C[b][1])) / float(size))
        T = np.zeros((4, 2), dtype=np.int64)
        T[0, 0] = fixed16(float(C[c0][0]) + 128 - float(center[0])); T[0, 1] = fixed16(float(C[c0][1]) + 128 - float(center[1]))
        T[1, 0] = fx(cx, c0, sec.xs); T[2, 0] = fx(cy, c0, sec.ys); T[3, 0] = fx(cz, c0, sec.zs)
        T[1, 1] = fy(cx, c0, sec.xs); T[2, 1] = fy(cy, c0, sec.ys); T[3, 1] = fy(cz, c0, sec.zs)
        out.T.append(T.copy())
        # shade tables for this section
        tab = tabs.get(sec.ntype)
        if tab is None or not (1 <= sec.ntype <= 4):
            row_t = np.full(256, NEUTRAL, dtype=np.int64); code_t = np.full(256, NEUTRAL * SHADE_STEPS, dtype=np.int64)
        else:
            row_t, code_t = precalc_normal_lookup(tab, S['light'], S['up'])
        # view space normals: R * n
        tabn = tab if tab is not None else np.zeros((256, 3), dtype=np.float32)
        nv_tab = np.zeros((256, 3), dtype=np.float64)
        m = min(len(tabn), 256)
        nv_tab[:m] = tabn[:m].astype(np.float64) @ S['rot'].T
        nv_tab[:, 2] *= zs_sign
        # walk
        vx, vy, vz = sec.vx.astype(np.int64), sec.vy.astype(np.int64), sec.vz.astype(np.int64)
        xi = (sec.xs - 1 - vx) if sx == -1 else vx
        yi = (sec.ys - 1 - vy) if sy == -1 else vy
        k = (sec.zs - 1 - vz) if reversed_ else vz
        key_z = -vz if reversed_ else vz
        walk = np.lexsort((key_z, xi, yi))
        px = (T[0, 0] + xi * T[1, 0] + yi * T[2, 0] + k * T[3, 0]) & 0xFFFF
        py = (T[0, 1] + xi * T[1, 1] + yi * T[2, 1] + k * T[3, 1]) & 0xFFFF
        idx = (px >> 8) | (py & 0xFF00)
        idx = idx[walk]
        nv = len(idx)
        P = np.empty(2 * nv, dtype=np.int64); P[0::2] = idx; P[1::2] = idx + 1
        V = np.repeat(np.arange(nv), 2)
        srt = np.lexsort((np.arange(2 * nv), P))
        Ps = P[srt]; Vs = V[srt]
        last = np.ones(2 * nv, dtype=bool); last[:-1] = Ps[1:] != Ps[:-1]
        wp = Ps[last]; wv = Vs[last]
        keep = wp < BW * BH
        gid = gbase + walk[wv[keep]]
        vid[wp[keep]] = gid
        # per-voxel attributes (data order)
        nidx = np.minimum(sec.vn, 255)
        pos_sec = np.stack([sec.minb[0] + (vx + 0.5) * (sec.maxb[0] - sec.minb[0]) / sec.xs,
                            sec.minb[1] + (vy + 0.5) * (sec.maxb[1] - sec.minb[1]) / sec.ys,
                            sec.minb[2] + (vz + 0.5) * (sec.maxb[2] - sec.minb[2]) / sec.zs], 1)
        pview = pos_sec @ S['transform'].r[:, :3].astype(np.float64).T + S['transform'].r[:, 3].astype(np.float64)
        pview[:, 2] *= zs_sign
        G['col'].append(sec.vc.astype(np.int64)); G['code'].append(code_t[nidx]); G['row'].append(row_t[nidx])
        G['shaded'].append(vpl.lut[np.minimum(row_t[nidx], vpl.lut_count - 1), sec.vc].astype(np.int64))
        G['nview'].append(nv_tab[nidx]); G['pos'].append(pview); G['ao'].append(section_ao(sec))
        G['sec'].append(np.full(len(vx), tag * 10 + S['layer'], dtype=np.int64)); G['nraw'].append(nidx)
        gbase += len(vx)
    for k_ in G:
        G[k_] = np.concatenate(G[k_]) if G[k_] else np.zeros(0)
    # Fill_Voxel_Pinholes over the drawn rectangle
    v2 = vid[:BW * BH].reshape(BH, BW)
    x0 = max(out.bounds_x, 1); y0 = max(out.bounds_y, 1)
    x1 = min(out.bounds_x + out.bounds_w, BW - 1); y1 = min(out.bounds_y + out.bounds_h, BH - 1)
    filled = 0
    sub = v2[y0:y1, x0:x1]
    if sub.shape[0] > 2 and sub.shape[1] > 2:
        # a pixel is "drawn" when the 8-bit buffer byte (VPL[row][colour]) is not 0
        shaded_px = np.where(v2 >= 0, G['shaded'][np.maximum(v2, 0)], 0)
        occ = shaded_px != 0
        cond = (~occ[y0:y1, x0:x1]) & occ[y0 - 1:y1 - 1, x0:x1] & occ[y0 + 1:y1 + 1, x0:x1] & occ[y0:y1, x0 - 1:x1 - 1] & occ[y0:y1, x0 + 1:x1 + 1]
        above = v2[y0 - 1:y1 - 1, x0:x1]
        sub[cond] = above[cond]
        filled = int(cond.sum())
    # transparent where the shaded index is 0
    v2[(v2 >= 0) & (G['shaded'][np.maximum(v2, 0)] == 0)] = -1
    out.filled = filled
    out.vid = v2
    out.G = G
    return out


_VPL = None


def get_vpl():
    global _VPL
    if _VPL is None:
        _VPL = VPL()
    return _VPL
