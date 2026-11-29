"""Render all VXL+HVA voxels in isometric 3D into reference, true-normal, AO, height, and emissive grids."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os
import struct
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from gcommon import pal_from_bytes

ROOT = r"c:\Westwood\SUN"
VXL_DIR = os.path.join(ROOT, "modernization", "graphics", "voxels")
PAL_PATH = os.path.join(ROOT, "modernization", "graphics", "palettes", "UNITTEM.PAL")
REF_OUT = os.path.join(ROOT, "modernization", "exports", "reference_grids", "voxels")
NRM_OUT = os.path.join(ROOT, "modernization", "exports", "normal_maps", "voxels")
LGT_OUT = os.path.join(ROOT, "modernization", "exports", "light_maps", "voxels")

# Exact Tiberian Sun 36-normal table (OpenTS-src/code/voxlib.cpp VoxelNormals2)
TS_NORMALS_36 = np.array([
    [0.67121398, 0.19849201, -0.714194],
    [0.26964301, 0.58439398, -0.76536],
    [-0.040546, 0.096988, -0.99445897],
    [-0.57242799, -0.091913998, -0.81478697],
    [-0.17140099, -0.57270998, -0.80163902],
    [0.36255699, -0.30299899, -0.88133103],
    [0.81034702, -0.34897199, -0.470698],
    [0.103962, 0.93867201, -0.328767],
    [-0.324047, 0.58766901, -0.74137598],
    [-0.80086499, 0.34046099, -0.49264699],
    [-0.66549802, -0.59014702, -0.45698899],
    [0.314767, -0.803002, -0.506073],
    [0.97262901, 0.151076, -0.17655],
    [0.680291, 0.68423599, -0.26272699],
    [-0.52007902, 0.82777703, -0.210483],
    [-0.96164399, -0.179001, -0.207847],
    [-0.262714, -0.937451, -0.22840101],
    [0.219707, -0.97130102, 0.091124997],
    [0.92380798, -0.229975, 0.30608699],
    [-0.082488999, 0.97065997, 0.225866],
    [-0.59179801, 0.69678998, 0.40528899],
    [-0.92529601, 0.36660099, 0.097111002],
    [-0.705051, -0.68777502, 0.172828],
    [0.7324, -0.68036699, -0.026304999],
    [0.85516202, 0.37458199, 0.358311],
    [0.47300601, 0.83648002, 0.276705],
    [-0.097617, 0.65411198, 0.750072],
    [-0.90412402, -0.153725, 0.39865801],
    [-0.211916, -0.85808998, 0.46773201],
    [0.50022697, -0.67440802, 0.543091],
    [0.584539, -0.110249, 0.80384099],
    [0.43737301, 0.45464399, 0.77588898],
    [-0.042440999, 0.083318003, 0.995619],
    [-0.59625101, 0.22013199, 0.77202803],
    [-0.506455, -0.39697701, 0.76544899],
    [0.070569001, -0.47847399, 0.87526202],
], dtype=np.float32)


def get_font(size=11):
    try:
        return ImageFont.truetype("consola.ttf", size)
    except Exception:
        return ImageFont.load_default()


def read_hva(hva_bytes):
    """Parse HVA frame 0 3x4 transforms per limb."""
    if len(hva_bytes) < 24:
        return None
    nframes, nlimbs = struct.unpack_from("<II", hva_bytes, 16)
    if nframes == 0 or nlimbs == 0:
        return None
    ofs = 24 + nlimbs * 16
    mats = []
    for i in range(nlimbs):
        if ofs + 48 > len(hva_bytes):
            mats.append(np.eye(3, 4, dtype=np.float32))
        else:
            m = np.array(struct.unpack_from("<12f", hva_bytes, ofs), dtype=np.float32).reshape(3, 4)
            mats.append(m)
        ofs += 48
    return mats


def parse_vxl_and_render(vxl_bytes, hva_bytes, fallback_pal):
    """Parse VXL, extract surface voxels + true 3D normals + 3D AO, render isometric 2D maps."""
    if len(vxl_bytes) < 802 or not vxl_bytes.startswith(b"Voxel Animation"):
        return None
    unk1, nlimbs, nlimbs2, bodysize, unk2 = struct.unpack_from("<IIIII", vxl_bytes, 16)
    if nlimbs == 0 or nlimbs > 64:
        return None

    # Embedded palette at 34..802 (after 16 magic + 16 header + 2 remap = 34? Wait: 16+20=36? Let's use fallback_pal which is exact UNITTEM.PAL)
    tbase = 802 + nlimbs * 28 + bodysize
    if tbase + nlimbs * 92 > len(vxl_bytes):
        return None

    hva_mats = read_hva(hva_bytes) if hva_bytes else None
    bbase = 802 + nlimbs * 28

    all_pts = []
    all_cols = []
    all_nrms = []
    all_ao = []

    for li in range(nlimbs):
        t = vxl_bytes[tbase + li * 92 : tbase + (li + 1) * 92]
        spanstart, spanend, spandata = struct.unpack_from("<III", t, 0)
        det, scale = struct.unpack_from("<ff", t, 12)
        min_b = struct.unpack_from("<3f", t, 52)
        max_b = struct.unpack_from("<3f", t, 64)
        xs, ys, zs = struct.unpack_from("<BBB", t, 88)
        if xs == 0 or ys == 0 or zs == 0:
            continue

        n_cols = xs * ys
        so_ofs = bbase + spanstart
        se_ofs = bbase + spanend
        sd_ofs = bbase + spandata
        if se_ofs + n_cols * 4 > len(vxl_bytes):
            continue

        starts = struct.unpack_from(f"<{n_cols}i", vxl_bytes, so_ofs)
        ends = struct.unpack_from(f"<{n_cols}i", vxl_bytes, se_ofs)

        vol_occ = np.zeros((xs, ys, zs), dtype=bool)
        vox_list = []

        for xy in range(n_cols):
            st = starts[xy]
            if st < 0:
                continue
            x = xy % xs
            y = xy // xs
            p = sd_ofs + st
            z = 0
            while z < zs and p < len(vxl_bytes):
                skip = vxl_bytes[p]
                p += 1
                z += skip
                if z >= zs or p >= len(vxl_bytes):
                    break
                count = vxl_bytes[p]
                p += 1
                if count == 0:
                    continue
                for _ in range(count):
                    if p + 2 > len(vxl_bytes) or z >= zs:
                        break
                    cidx = vxl_bytes[p]
                    nidx = vxl_bytes[p + 1]
                    p += 2
                    vol_occ[x, y, z] = True
                    vox_list.append((x, y, z, cidx, nidx))
                    z += 1
                if p < len(vxl_bytes):
                    p += 1  # trailing count

        if not vox_list:
            continue

        arr = np.array(vox_list, dtype=np.int32)
        vx, vy, vz, vc, vn = arr[:, 0], arr[:, 1], arr[:, 2], arr[:, 3], arr[:, 4]

        # 6-neighbor AO (fast vectorized occupancy check)
        pad = np.pad(vol_occ, 1, mode="constant", constant_values=False)
        px, py, pz = vx + 1, vy + 1, vz + 1
        occ_cnt = (
            pad[px + 1, py, pz].astype(np.int32) + pad[px - 1, py, pz].astype(np.int32)
            + pad[px, py + 1, pz].astype(np.int32) + pad[px, py - 1, pz].astype(np.int32)
            + pad[px, py, pz + 1].astype(np.int32) + pad[px, py, pz - 1].astype(np.int32)
            + pad[px + 1, py + 1, pz + 1].astype(np.int32) + pad[px - 1, py - 1, pz + 1].astype(np.int32)
            + pad[px + 1, py - 1, pz + 1].astype(np.int32) + pad[px - 1, py + 1, pz + 1].astype(np.int32)
        )
        # Keep only surface voxels (at least 1 exposed 6-neighbor)
        exposed = (
            (~pad[px + 1, py, pz]) | (~pad[px - 1, py, pz])
            | (~pad[px, py + 1, pz]) | (~pad[px, py - 1, pz])
            | (~pad[px, py, pz + 1]) | (~pad[px, py, pz - 1])
        )
        vx, vy, vz, vc, vn, occ_cnt = vx[exposed], vy[exposed], vz[exposed], vc[exposed], vn[exposed], occ_cnt[exposed]
        ao = np.clip(1.0 - occ_cnt * 0.085, 0.25, 1.0).astype(np.float32)

        # Limb local coordinates -> world coordinates via bounds + HVA
        span_v = np.array(max_b, dtype=np.float32) - np.array(min_b, dtype=np.float32)
        if np.all(span_v > 0.1):
            pts = np.stack([
                min_b[0] + (vx + 0.5) / xs * span_v[0],
                min_b[1] + (vy + 0.5) / ys * span_v[1],
                min_b[2] + (vz + 0.5) / zs * span_v[2],
            ], axis=1)
        else:
            pts = np.stack([vx - xs * 0.5, vy - ys * 0.5, vz - zs * 0.5], axis=1).astype(np.float32)

        nrm = TS_NORMALS_36[np.clip(vn, 0, 35)].copy()

        if hva_mats and li < len(hva_mats):
            m = hva_mats[li]
            rot = m[:, :3]
            if abs(float(np.linalg.det(rot))) > 1e-4:
                trn = m[:, 3] * (scale if abs(scale) > 1e-4 else 1.0)
                pts = pts @ rot.T + trn
                nrm = nrm @ rot.T
                nlen = np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-6
                nrm /= nlen

        all_pts.append(pts)
        all_cols.append(vc)
        all_nrms.append(nrm)
        all_ao.append(ao)

    if not all_pts:
        return None

    pts = np.concatenate(all_pts, axis=0)
    cols = np.concatenate(all_cols, axis=0)
    nrms = np.concatenate(all_nrms, axis=0)
    aos = np.concatenate(all_ao, axis=0)

    # Isometric projection (SE view: yaw 45 deg, pitch 30 deg)
    # Screen X = (x - y) * cos(45), Screen Y = -(x + y) * sin(45)*sin(30) - z * cos(30)
    # Depth = -(x + y) * sin(45)*cos(30) + z * sin(30) (larger = closer)
    c45 = 0.70710678
    s30 = 0.5
    c30 = 0.8660254
    sx = (pts[:, 0] - pts[:, 1]) * c45
    sy = -((pts[:, 0] + pts[:, 1]) * c45 * s30 + pts[:, 2] * c30)
    sz = (pts[:, 0] + pts[:, 1]) * c45 * c30 - pts[:, 2] * s30  # wait: camera at (+, +, +) -> larger x+y+z is closer!
    sz = (pts[:, 0] + pts[:, 1]) * c45 * c30 + pts[:, 2] * s30

    # Scale to ~56px sprite size for solid coverage without scanline gaps
    span_xy = max(float(sx.max() - sx.min()), float(sy.max() - sy.min()), 1e-3)
    px_scale = 56.0 / span_xy
    ix = np.round((sx - sx.min()) * px_scale).astype(np.int32) + 4
    iy = np.round((sy - sy.min()) * px_scale).astype(np.int32) + 4
    W = int(ix.max()) + 6
    H = int(iy.max()) + 6

    # Sort back-to-front by sz (painter's algorithm with 2x2 splat to prevent pinholes)
    order = np.argsort(sz)
    ix, iy, cols, nrms, aos, sz = ix[order], iy[order], cols[order], nrms[order], aos[order], sz[order]

    # Transform normals to camera tangent space:
    # cam_right = (c45, -c45, 0), cam_up = (-c45*s30, -c45*s30, c30), cam_fwd = (c45*c30, c45*c30, s30)
    cam_r = np.array([c45, -c45, 0.0], dtype=np.float32)
    cam_u = np.array([-c45 * s30, -c45 * s30, c30], dtype=np.float32)
    cam_f = np.array([c45 * c30, c45 * c30, s30], dtype=np.float32)
    nx_c = nrms @ cam_r
    ny_c = nrms @ cam_u
    nz_c = np.abs(nrms @ cam_f)  # face camera

    pal_arr = np.array(fallback_pal, dtype=np.uint8)
    rgb = pal_arr[np.clip(cols, 0, 255)]
    # Simple directional light on albedo so 3D form reads clearly
    sun = np.array([0.201, -0.907, 0.362], dtype=np.float32)
    sun /= np.linalg.norm(sun)
    ndotl = np.clip(nrms @ sun, 0.0, 1.0)
    shade = (0.45 + 0.70 * ndotl) * aos
    lit_rgb = np.clip(rgb.astype(np.float32) * shade[:, None], 0, 255).astype(np.uint8)

    alb_buf = np.zeros((H, W, 4), dtype=np.uint8)
    nrm_buf = np.zeros((H, W, 4), dtype=np.uint8)
    ao_buf = np.zeros((H, W, 4), dtype=np.uint8)
    ht_buf = np.zeros((H, W, 4), dtype=np.uint8)
    em_buf = np.zeros((H, W, 4), dtype=np.uint8)

    nrm_u8 = np.stack([
        np.clip((nx_c * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8),
        np.clip((ny_c * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8),
        np.clip((nz_c * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8),
        np.full(len(ix), 255, dtype=np.uint8),
    ], axis=1)
    ao_u8 = np.clip(aos * 255.0, 0, 255).astype(np.uint8)
    z_norm = (pts[order, 2] - pts[:, 2].min()) / max(float(pts[:, 2].max() - pts[:, 2].min()), 1e-3)
    ht_u8 = np.clip(z_norm * 255.0, 0, 255).astype(np.uint8)
    is_pal_em = (cols >= 240) & (cols <= 254)
    is_house = (cols >= 16) & (cols <= 31)

    for dx, dy in ((0, 0), (1, 0), (0, 1)):
        px_x = np.clip(ix + dx, 0, W - 1)
        px_y = np.clip(iy + dy, 0, H - 1)
        alb_buf[px_y, px_x, :3] = lit_rgb
        alb_buf[px_y, px_x, 3] = 255
        nrm_buf[px_y, px_x] = nrm_u8
        ao_buf[px_y, px_x, 0] = ao_u8
        ao_buf[px_y, px_x, 1] = ao_u8
        ao_buf[px_y, px_x, 2] = ao_u8
        ao_buf[px_y, px_x, 3] = 255
        ht_buf[px_y, px_x, 0] = ht_u8
        ht_buf[px_y, px_x, 1] = ht_u8
        ht_buf[px_y, px_x, 2] = ht_u8
        ht_buf[px_y, px_x, 3] = 255
        em_buf[px_y, px_x, :3] = np.where(is_pal_em[:, None], rgb, 0)
        em_buf[px_y, px_x, 3] = 255

    return (
        Image.fromarray(alb_buf, "RGBA"),
        Image.fromarray(nrm_buf, "RGBA"),
        Image.fromarray(ao_buf, "RGBA"),
        Image.fromarray(ht_buf, "RGBA"),
        Image.fromarray(em_buf, "RGBA"),
        nlimbs,
    )


def render_grid(items, title, out_path, cols=8, bg=(26, 29, 36, 255)):
    font = get_font(11)
    font_hdr = get_font(15)
    cw, ch = 140, 130
    rows = (len(items) + cols - 1) // cols
    out = Image.new("RGBA", (16 + cols * cw, 52 + rows * ch), (20, 22, 28, 255))
    draw = ImageDraw.Draw(out)
    draw.rectangle([0, 0, out.width, 36], fill=(32, 36, 46, 255))
    draw.text((8, 9), title, fill=(235, 240, 250, 255), font=font_hdr)
    for idx, (lbl, im) in enumerate(items):
        r, c = idx // cols, idx % cols
        x0, y0 = 8 + c * cw, 44 + r * ch
        draw.rectangle([x0, y0, x0 + cw - 3, y0 + ch - 3], fill=bg, outline=(56, 62, 76, 255))
        draw.rectangle([x0 + 1, y0 + 1, x0 + cw - 4, y0 + 18], fill=(28, 32, 42, 255))
        draw.text((x0 + 4, y0 + 4), lbl, fill=(255, 225, 120, 255), font=font)
        sc = min(1.0, (cw - 12) / max(1, im.width), (ch - 26) / max(1, im.height))
        tim = im.resize((max(1, int(im.width * sc)), max(1, int(im.height * sc))), Image.Resampling.BILINEAR) if sc < 1.0 else im
        out.alpha_composite(tim, (x0 + (cw - tim.width) // 2, y0 + 20 + (ch - 24 - tim.height) // 2))
    out.convert("RGB").save(out_path, optimize=True)
    print(f"Generated {out_path}")


def main():
    os.makedirs(REF_OUT, exist_ok=True)
    os.makedirs(NRM_OUT, exist_ok=True)
    os.makedirs(LGT_OUT, exist_ok=True)
    pal = pal_from_bytes(open(PAL_PATH, "rb").read())

    # Collect all voxels from modernization/graphics/voxels + root *.VXL
    sources = []
    for name in sorted(os.listdir(VXL_DIR)):
        d = os.path.join(VXL_DIR, name)
        if not os.path.isdir(d):
            continue
        vx = [f for f in os.listdir(d) if f.upper().endswith(".VXL")]
        hv = [f for f in os.listdir(d) if f.upper().endswith(".HVA")]
        if vx:
            sources.append((name, os.path.join(d, vx[0]), os.path.join(d, hv[0]) if hv else None))

    for f in sorted(os.listdir(ROOT)):
        if f.upper().endswith(".VXL"):
            stem = os.path.splitext(f)[0]
            hva_p = os.path.join(ROOT, stem + ".HVA")
            sources.append((f"ROOT_{stem}", os.path.join(ROOT, f), hva_p if os.path.exists(hva_p) else None))

    alb_items, nrm_items, ao_items, ht_items, em_items = [], [], [], [], []
    demo_rows = []
    for name, vp, hp in sources:
        vb = open(vp, "rb").read()
        hb = open(hp, "rb").read() if hp else None
        res = parse_vxl_and_render(vb, hb, pal)
        if res is None:
            continue
        alb, nrm, ao, ht, em, nlimbs = res
        lbl = f"{name} ({nlimbs}L)"
        alb_items.append((lbl, alb))
        nrm_items.append((lbl, nrm))
        ao_items.append((lbl, ao))
        ht_items.append((lbl, ht))
        em_items.append((lbl, em))
        demo_rows.append((lbl, alb, nrm, ao, ht, em))

    render_grid(alb_items, f"Voxels Reference Overview ({len(alb_items)} VXL models)", os.path.join(REF_OUT, "voxels_overview_grid.png"))
    render_grid(nrm_items, f"Voxels True 3D Normals (TS VoxelNormals2, {len(nrm_items)} models)", os.path.join(NRM_OUT, "voxels_normals_grid.png"), bg=(128, 128, 255, 255))
    render_grid(ao_items, f"Voxels 3D Ambient Occlusion ({len(ao_items)} models)", os.path.join(LGT_OUT, "voxels_ao_grid.png"))
    render_grid(ht_items, f"Voxels 3D Height ({len(ht_items)} models)", os.path.join(LGT_OUT, "voxels_height_grid.png"))
    render_grid(em_items, f"Voxels Emissive (Palette 240-254, {len(em_items)} models)", os.path.join(LGT_OUT, "voxels_emissive_grid.png"), bg=(12, 14, 18, 255))


if __name__ == "__main__":
    main()
