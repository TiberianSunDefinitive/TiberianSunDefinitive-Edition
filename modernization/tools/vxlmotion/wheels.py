"""Turning wheels for single-section voxel vehicles (plan-voxel-animation.md, W0 and the data half of W1).

    py -I wheels.py roundtrip <MODEL>             re-encode the stock VXL unchanged and compare bytes
    py -I wheels.py strip <MODEL> [<MODEL> ...]   W0: render a turning strip at 1x and 4x (PNG and GIF) into --out
    py -I wheels.py write <MODEL> [<MODEL> ...]   write the turned variants <MODEL>WH01.VXL .. into --data

Options: --out <folder for pictures>, --data <folder for VXL files> (default SUN-dev/game-src/PCACHE).

A variant is the whole model with every wheel turned by k/FRAMES of a turn about its axle: each cell of the wheel's
cylinder takes the voxel found at the back-turned position (nearest cell), with its normal turned the same way.
The body is untouched, so the model stays one section and the engine's section sort plays no part. The wheel
table below (voxel cells, axle along y, centre in cell units with the cell i spanning [i, i+1)) was read from
slices of the stock models.
"""
import math
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEV = os.path.normpath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(DEV, 'modernization', 'tools', 'voxeldemo'))
import voxcore as vc  # noqa: E402

vc.GFX = os.path.join(DEV, 'modernization', 'graphics')
vc.ENGINE = os.path.join(DEV, 'OpenTS-src', 'code')

FRAMES = 16
LEPTONS_PER_VOXEL = 8.0     # TurretOffset / 8 and FireFLH / 8 in unit.cpp: one model unit is 8 leptons

# Per model: wheels as (centre x, centre z, radius, first y, last y), in cells.
WHEELS = {
    'BGGY': [(5.25, 4.5, 4.75, 0, 5), (27.0, 4.5, 4.75, 0, 5),
             (5.25, 4.5, 4.75, 17, 22), (27.0, 4.5, 4.75, 17, 22)],
    'PICK': [(7.0, 2.5, 3.0, 0, 1), (25.5, 2.5, 3.0, 0, 1),
             (7.0, 2.5, 3.0, 10, 11), (25.5, 2.5, 3.0, 10, 11)],
    'BIKE': [(4.0, 4.5, 4.4, 5, 9), (25.0, 4.0, 4.2, 6, 8)],
}


class Vxl:
    def __init__(self, path):
        d = open(path, 'rb').read()
        if d[:15] != b'Voxel Animation':
            raise SystemExit('%s: not a VXL' % path)
        self.raw = d
        self.pal_count, self.nlay, self.ntail, self.bodysize = struct.unpack_from('<IIII', d, 16)
        self.base = 32 + 770 * self.pal_count
        self.body = self.base + 28 * self.nlay
        self.tail = self.body + self.bodysize
        if self.nlay != 1 or self.ntail != 1:
            raise SystemExit('%s: %d sections; only single-section models are handled' % (path, self.ntail))
        t = self.tail
        self.so, self.eo, self.do = struct.unpack_from('<III', d, t)
        self.xs, self.ys, self.zs, self.ntype = struct.unpack_from('<4B', d, t + 88)
        self.voxels = self._decode()

    def _decode(self):
        d = self.raw
        xs, ys, zs = self.xs, self.ys, self.zs
        starts = struct.unpack_from('<%di' % (xs * ys), d, self.body + self.so)
        out = {}
        for col in range(xs * ys):
            st = starts[col]
            if st < 0:
                continue
            x = col % xs
            y = col // xs
            p = self.body + self.do + st
            z = 0
            remaining = zs
            while remaining > 0:
                skip = d[p]
                run = d[p + 1]
                p += 2
                z += skip
                remaining -= skip
                for _ in range(run):
                    out[(x, y, z)] = (d[p], d[p + 1])
                    p += 2
                    z += 1
                remaining -= run
                p += 1
        return out

    def encode(self, voxels):
        """Section body (starts, ends, span data) for the voxels {(x, y, z): (colour, normal)}."""
        xs, ys, zs = self.xs, self.ys, self.zs
        cols = {}
        for (x, y, z), v in voxels.items():
            cols.setdefault(y * xs + x, []).append((z, v))
        starts = []
        ends = []
        data = bytearray()
        for col in range(xs * ys):
            if col not in cols:
                starts.append(-1)
                ends.append(-1)
                continue
            vs = sorted(cols[col])
            starts.append(len(data))
            z = 0
            i = 0
            while i < len(vs):
                j = i
                while j + 1 < len(vs) and vs[j + 1][0] == vs[j][0] + 1 and j + 1 - i < 255:
                    j += 1
                run = vs[i:j + 1]
                data += bytes((run[0][0] - z, len(run)))
                for _, (c, n) in run:
                    data += bytes((c, n))
                data.append(len(run))
                z = run[-1][0] + 1
                i = j + 1
            if z < zs:
                data += bytes((zs - z, 0, 0))
            ends.append(len(data) - 1)
        return struct.pack('<%di' % (xs * ys), *starts) + struct.pack('<%di' % (xs * ys), *ends), bytes(data)

    def write(self, path, voxels):
        offsets, data = self.encode(voxels)
        body = offsets + data
        d = self.raw
        out = bytearray(d[:self.body])
        struct.pack_into('<I', out, 28, len(body))
        out += body
        tail = bytearray(d[self.tail:self.tail + 92])
        n = self.xs * self.ys
        struct.pack_into('<III', tail, 0, 0, 4 * n, 8 * n)
        out += tail
        open(path, 'wb').write(bytes(out))


def normal_table(ntype):
    tab = vc.normal_tables()[ntype].astype(np.float64)
    return tab / np.maximum(np.linalg.norm(tab, axis=1, keepdims=True), 1e-9)


def turned(voxels, wheels, theta, normals, size):
    """The voxels with every wheel turned by theta about its axle (+y); positive theta rolls the model toward +x."""
    out = dict(voxels)
    c = math.cos(theta)
    s = math.sin(theta)
    rot = np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]])
    for cx, cz, r, y0, y1 in wheels:
        # House-coloured cells (16..31) are body paint, never tyre or hub.
        inside = [k for k in voxels if y0 <= k[1] <= y1 and (k[0] + 0.5 - cx) ** 2 + (k[2] + 0.5 - cz) ** 2 <= r * r
                  and not 16 <= voxels[k][0] <= 31]
        for k in inside:
            del out[k]
        wheel = set(inside)
        for x in range(max(int(cx - r) - 1, 0), min(int(cx + r) + 2, size[0])):
            for z in range(max(int(cz - r) - 1, 0), min(int(cz + r) + 2, size[2])):
                dx = x + 0.5 - cx
                dz = z + 0.5 - cz
                if dx * dx + dz * dz > r * r:
                    continue
                if any(16 <= voxels.get((x, y, z), (0, 0))[0] <= 31 for y in range(y0, y1 + 1)):
                    continue
                # Back-turn: the cell that lands here after turning by theta.
                sx = c * dx - s * dz
                sz = s * dx + c * dz
                src_x = int(math.floor(cx + sx))
                src_z = int(math.floor(cz + sz))
                for y in range(y0, y1 + 1):
                    src = (src_x, y, src_z)
                    if src in wheel:
                        colour, n = voxels[src]
                        if 0 < n < len(normals):
                            v = rot @ normals[n]
                            n = int(np.argmax(normals @ v))
                        out[(x, y, z)] = (colour, n)
    return out


def model_path(name, ext):
    return os.path.join(vc.GFX, 'voxels', name, name + ext)


class TurnedModel(vc.Model):
    """voxcore.Model with the section's voxels replaced."""

    def __init__(self, name, voxels):
        super().__init__(name, folder=os.path.join(vc.GFX, 'voxels', name))
        sec = self.section(0)
        keys = sorted(voxels, key=lambda k: (k[1], k[0], k[2]))
        sec.vx = np.array([k[0] for k in keys], dtype=np.int32)
        sec.vy = np.array([k[1] for k in keys], dtype=np.int32)
        sec.vz = np.array([k[2] for k in keys], dtype=np.int32)
        sec.vc = np.array([voxels[k][0] for k in keys], dtype=np.int32)
        sec.vn = np.array([voxels[k][1] for k in keys], dtype=np.int32)
        sec.ao = None


def picture(model, facing):
    """The day picture of the model at a body facing (0 = north, clockwise, as As_Radian32), RGB uint8."""
    iso = vc.iso_view_matrix()
    main = vc.M3.identity()
    main.rotate_z(math.pi / 2.0 - facing * 2.0 * math.pi)
    vpl = vc.get_vpl()
    pal = vc.house_palette(vc.load_palette(), vc.HOUSES['Nod'])
    tc = vpl.scale_table()
    r = vc.render_object(model, iso * main, 0, vpl)
    v = r.vid
    img = np.zeros((vc.BH, vc.BW, 3), dtype=np.float64)
    m = v >= 0
    g = np.maximum(v, 0)
    col = r.G['col'][g]
    code = np.minimum(r.G['code'][g], vc.SHADE_UNITY - 1)
    scale = tc[code].astype(np.float64) / vc.SHADE_ONE
    rgb = np.minimum(pal[col] * scale[..., None], 255.0)
    img[m] = rgb[m]
    return img.astype(np.uint8), m


def strip(names, out):
    from PIL import Image, ImageDraw
    os.makedirs(out, exist_ok=True)
    facings = [0.125, 0.25, 0.0]       # side on, and the two diagonals
    for name in names:
        vx = Vxl(model_path(name, '.VXL'))
        normals = normal_table(vx.ntype)
        frames = []
        for k in range(FRAMES):
            vox = turned(vx.voxels, WHEELS[name], 2.0 * math.pi * k / FRAMES, normals, (vx.xs, vx.ys, vx.zs))
            model = TurnedModel(name, vox)
            row = [picture(model, f) for f in facings]
            frames.append(row)
        # Crop to the union of every frame's coverage.
        mask = np.zeros((vc.BH, vc.BW), dtype=bool)
        for row in frames:
            for _, m in row:
                mask |= m
        ys, xs = np.nonzero(mask)
        x0, x1, y0, y1 = xs.min() - 2, xs.max() + 3, ys.min() - 2, ys.max() + 3
        w, h = x1 - x0, y1 - y0
        bg = (58, 62, 54)
        for scale in (1, 4):
            sheet = Image.new('RGB', ((w * scale + 4) * FRAMES + 4, (h * scale + 4) * len(facings) + 4), bg)
            gif = []
            for k, row in enumerate(frames):
                tile_row = []
                for fi, (img, m) in enumerate(row):
                    tile = np.zeros((h, w, 3), dtype=np.uint8)
                    tile[:] = bg
                    sub = img[y0:y1, x0:x1]
                    sm = m[y0:y1, x0:x1]
                    tile[sm] = sub[sm]
                    t = Image.fromarray(tile).resize((w * scale, h * scale), Image.NEAREST)
                    sheet.paste(t, (4 + k * (w * scale + 4), 4 + fi * (h * scale + 4)))
                    tile_row.append(t)
                frame_img = Image.new('RGB', ((w * scale + 4) * len(facings) + 4, h * scale + 8), bg)
                for fi, t in enumerate(tile_row):
                    frame_img.paste(t, (4 + fi * (w * scale + 4), 4))
                gif.append(frame_img)
            sheet.save(os.path.join(out, '%s_wheels_%dx.png' % (name.lower(), scale)))
            gif[0].save(os.path.join(out, '%s_wheels_%dx.gif' % (name.lower(), scale)), save_all=True,
                        append_images=gif[1:], duration=80, loop=0)
        # A still pair: stock against a quarter turn, with the changed pixels marked.
        for fi, f in enumerate(facings):
            a, am = frames[0][fi]
            changed = [int(np.any(frames[k][fi][0] != a, axis=2).sum()) for k in range(1, FRAMES)]
            print('%s facing %.3f: %d drawn pixels; pixels changed against the stock pose, per step: %s' % (
                name, f, int(am.sum()), changed))


def write(names, data):
    for name in names:
        vx = Vxl(model_path(name, '.VXL'))
        normals = normal_table(vx.ntype)
        for k in range(1, FRAMES):
            vox = turned(vx.voxels, WHEELS[name], 2.0 * math.pi * k / FRAMES, normals, (vx.xs, vx.ys, vx.zs))
            path = os.path.join(data, '%sWH%02d.VXL' % (name, k))
            vx.write(path, vox)
            back = Vxl(path)
            if back.voxels != vox:
                raise SystemExit('%s: read-back differs' % path)
        r = max(w[2] for w in WHEELS[name])
        print('%s: wrote %d variants to %s; wheel cylinder radius %.2f voxels = %.1f leptons (the engine table holds the tyre radius)' % (
            name, FRAMES - 1, data, r, r * LEPTONS_PER_VOXEL))


def roundtrip(name):
    vx = Vxl(model_path(name, '.VXL'))
    offsets, data = vx.encode(vx.voxels)
    n = vx.xs * vx.ys
    orig = vx.raw[vx.body:vx.body + vx.bodysize]
    same = orig == offsets + data
    print('%s: %d voxels, body %d bytes, re-encoded %d bytes, identical %s' % (
        name, len(vx.voxels), len(orig), len(offsets) + len(data), same))
    if not same:
        o = vx.raw[vx.body + vx.do:vx.body + vx.bodysize]
        print('  offsets identical %s, data identical %s' % (orig[:8 * n] == offsets, o == data))


def main(argv):
    out = os.path.join(DEV, 'modernization', 'docs', '_triage', 'shots-fixes-1300', 'smooth-1304')
    data = os.path.join(DEV, 'game-src', 'PCACHE')
    args = []
    i = 0
    while i < len(argv):
        if argv[i] == '--out':
            out = argv[i + 1]
            i += 2
        elif argv[i] == '--data':
            data = argv[i + 1]
            i += 2
        else:
            args.append(argv[i])
            i += 1
    if len(args) >= 2 and args[0] == 'roundtrip':
        for n in args[1:]:
            roundtrip(n)
        return 0
    if len(args) >= 2 and args[0] == 'strip':
        strip(args[1:], out)
        return 0
    if len(args) >= 2 and args[0] == 'write':
        write(args[1:], data)
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
