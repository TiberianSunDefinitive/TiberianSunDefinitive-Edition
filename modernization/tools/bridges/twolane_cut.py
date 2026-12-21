"""Cut finished painted 2-lane bridge pictures into NLOBRDG01..28 and NLOBRDGE1..4 (.TEM and .SNO).

  py -I twolane_cut.py TEM=<picture> SNO=<picture> [--out DIR] [--preview DIR]

IDs from twolane_guide.py encode slot and lane:
  Lane 0 (w <= 0.50): 2 * n + 1
  Lane 1 (w >= 0.50): 2 * n + 2
Each EW lane is extracted into a 144x96 canvas centered at its own cell:
  Lane 0 centered at (ox, oy)
  Lane 1 centered at (ox - 24, oy + 12)
North-south pieces mirror each EW lane horizontally about CX=72 WITHOUT swapping Lane 0 <-> Lane 1;
the mirrored outer near side beam on Lane 1 faces away from upper-left sunlight and is shaded 0.80x.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np
from PIL import Image
import twolane_guide as GU
import gen_narrow_lowbridge as N
from tslib import load_pal, write_shp

T = os.path.dirname(HERE)
G = os.path.join(os.path.dirname(T), "graphics", "twolane_bridge")
CW, CH, CX, CY = 144, 96, 72, 48
MIRROR = {1: 10, 2: 11, 3: 12, 4: 13, 5: 15, 6: 14, 7: 16, 8: 18, 9: 17, 19: 25, 20: 26, 21: 23, 22: 24, 27: 28}
SLOT_OF = {}
for n, (r, i, p) in enumerate(GU.SLOTS):
    SLOT_OF[p] = n
SLOT_OF[21], SLOT_OF[19] = 0, 5  # shore ends come from the intact row 0 span


def mask_of(a):
    """Share of not-background, 0..1, from the blue excess."""
    a = a.astype(np.float32)
    ex = a[..., 2] - np.maximum(a[..., 0], a[..., 1])
    key = np.median(np.concatenate([a[:40].reshape(-1, 3), a[-40:].reshape(-1, 3)]), 0)
    full = key[2] - max(key[0], key[1])
    return 1.0 - np.clip((ex - 0.12 * full) / (0.70 * full), 0.0, 1.0), key


def register(pic, gm):
    """Shift and scale that lay the picture's silhouette on the guide's (at 2x game pixels)."""
    S = 2
    w, h = GU.W * S, GU.H * S
    g = np.asarray(Image.fromarray((gm * 255).astype(np.uint8)).resize((w, h), Image.BOX), np.float32) / 255.0
    m, _ = mask_of(np.asarray(pic))
    mi = Image.fromarray((m * 255).astype(np.uint8))
    best = None
    for rng, st in ((0.03, 0.005), (0.005, 0.00125)):
        bx, by = (best[1], best[2]) if best else (1.0, 1.0)
        for sx in np.arange(bx - rng, bx + rng + 1e-9, st):
            for sy in np.arange(by - rng, by + rng + 1e-9, st):
                q = np.zeros((h, w), np.float32)
                r = mi.resize((round(w * sx), round(h * sy)), Image.BOX)
                a = np.asarray(r, np.float32) / 255.0
                hh, ww = min(h, a.shape[0]), min(w, a.shape[1])
                q[:hh, :ww] = a[:hh, :ww]
                c = np.fft.irfft2(np.fft.rfft2(g) * np.conj(np.fft.rfft2(q)), (h, w))
                y, x = np.unravel_index(c.argmax(), c.shape)
                v = float(c.max() / np.sqrt((q ** 2).sum() * (g ** 2).sum() + 1e-9))
                if best is None or v > best[0]:
                    best = (v, sx, sy, (x if x < w // 2 else x - w) / S, (y if y < h // 2 else y - h) / S)
    return best


def reduce_pic(path):
    pic = Image.open(path).convert("RGB")
    _, ids, _ = GU.make()
    v, sx, sy, dx, dy = register(pic, (ids > 0).astype(np.float32))
    print(os.path.basename(path), pic.size, "match %.3f scale %.4f %.4f shift %.1f %.1f px" % (v, sx, sy, dx, dy))
    W4, H4 = GU.W * 4, GU.H * 4
    q = pic.resize((round(W4 * sx), round(H4 * sy)), Image.LANCZOS)
    key = tuple(int(c) for c in mask_of(np.asarray(pic))[1])
    c = Image.new("RGB", (W4, H4), key)
    c.paste(q, (round(dx * 4), round(dy * 4)))
    a = np.asarray(c, np.float32)
    m, k = mask_of(a)
    fg = np.clip((a - (1.0 - m[..., None]) * k) / np.maximum(m[..., None], 0.25), 0.0, 255.0)
    fg[..., 2] = np.minimum(fg[..., 2], np.maximum(fg[..., 0], fg[..., 1]) * 1.12)
    wsum = m.reshape(GU.H, 4, GU.W, 4).sum((1, 3))
    col = (fg * m[..., None]).reshape(GU.H, 4, GU.W, 4, 3).sum((1, 3)) / np.maximum(wsum, 1e-3)[..., None]
    return col, wsum / 16.0, ids, v


def owner_map(ids):
    """Downsample KxK IDs to game pixels keeping all 2*N lane IDs distinct."""
    k = GU.K
    small = ids.reshape(GU.H, k, GU.W, k).transpose(0, 2, 1, 3).reshape(GU.H, GU.W, -1)
    o = np.zeros((GU.H, GU.W), int)
    cnt = np.zeros((GU.H, GU.W))
    max_id = len(GU.SLOTS) * 2
    for tid in range(1, max_id + 1):
        c = (small == tid).sum(-1)
        t = c > cnt
        o[t] = tid
        cnt[t] = c[t]
    for _ in range(3):  # grow 3 px past guide for splinters/rail caps
        z = o == 0
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            s = np.roll(o, (dy, dx), (0, 1))
            t = z & (o == 0) & (s > 0)
            o[t] = s[t]
    return o


def near_side_lane1(p, yy, xx):
    """True for pixels of the outer edge beam under Lane 1 (w = 1.36 -> local w_l = +0.36)."""
    s = (xx - CX) / 24.0 + 0.36
    z = np.vectorize(lambda q: GU.height(p, float(np.clip(q, -0.5, 0.5))))(s)
    return (yy - CY) > 12.0 * (s + 0.36) - z + 1.0


def to_frame(col, al, q):
    idx = np.zeros((CH, CW), np.uint8)
    for y, x in zip(*np.where(al >= 0.5)):
        b = (((x & 1) * 2 + (y & 1) * 3) - 2.5) * 1.2
        idx[y, x] = q(tuple(col[y, x] + b))
    ys, xs = np.where(idx)
    if not len(ys):
        return N.empty_frame()
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    return dict(
        x=int(x0),
        y=int(y0),
        w=int(x1 - x0),
        h=int(y1 - y0),
        flags=3,
        color=(0, 0, 0, 0),
        res=0,
        pix=bytearray(idx[y0:y1, x0:x1].tobytes()),
    )


def cut(path, th, out, pal_dir):
    col, al, ids, match_v = reduce_pic(path)
    if match_v < 0.85:
        print(f"WARNING: {th} match {match_v:.3f} < 0.85")
    own = owner_map(ids)
    if th == "SNO":
        # Warm grey timber slightly toward the palette wood ramp while leaving bright snow white
        lum = col.mean(-1, keepdims=True)
        t = np.clip((175.0 - lum) / 35.0, 0.0, 1.0)
        col = col * (1.0 - t) + col * np.array([0.99, 0.85, 0.62]) * t
    pal = load_pal(os.path.join(pal_dir, f"ISO{th}.PAL"))
    q = N.build_quantizer(pal, N.SAFE_TEM_INDICES if th == "TEM" else N.SAFE_SNO_INDICES)
    yy, xx = np.mgrid[:CH, :CW]
    lane_cache = {}
    made = 0

    for p, ns in MIRROR.items():
        n = SLOT_OF[p]
        r, i, _ = GU.SLOTS[n]
        ox, oy = GU.centre(r, i)

        ew_frames = []
        ns_frames = []
        ew_raw = []
        ns_raw = []

        for lane in (0, 1):
            tid = 2 * n + 1 + lane
            lox = ox if lane == 0 else (ox - 24)
            loy = oy if lane == 0 else (oy + 12)
            c = np.zeros((CH, CW, 3), np.float32)
            a = np.zeros((CH, CW), np.float32)
            for y in range(CH):
                Y = y - CY + loy
                if not 0 <= Y < GU.H:
                    continue
                for x in range(CW):
                    X = x - CX + lox
                    if 0 <= X < GU.W and own[Y, X] == tid:
                        c[y, x], a[y, x] = col[Y, X], al[Y, X]

            # Mirror horizontally about CX=72 WITHOUT swapping Lane 0 <-> Lane 1
            if lane == 1 and p != 27:
                dark = near_side_lane1(p, yy, xx)[..., None]
                c_ns = np.where(dark, c * 0.80, c)
            else:
                c_ns = c
            c_ns = np.roll(c_ns[:, ::-1], 1, 1)
            a_ns = np.roll(a[:, ::-1], 1, 1)

            f_ew = to_frame(c, a, q)
            f_ns = to_frame(c_ns, a_ns, q)
            assert f_ew["w"] > 0 and f_ns["w"] > 0, (p, ns, lane)
            ew_frames.append(f_ew)
            ns_frames.append(f_ns)
            ew_raw.append((c, a))
            ns_raw.append((c_ns, a_ns))

        write_shp(os.path.join(out, f"NLOBRDG{p:02d}.{th}"), CW, CH, ew_frames + [N.empty_frame()] * 4)
        write_shp(os.path.join(out, f"NLOBRDG{ns:02d}.{th}"), CW, CH, ns_frames + [N.empty_frame()] * 4)
        lane_cache[p] = ew_raw
        lane_cache[ns] = ns_raw
        made += 2

    # Combined 2-lane preview frames for NLOBRDGE1..4 (Frame 0 = both lanes centered, Frame 1 = empty)
    for e, k in ((1, 19), (2, 21), (3, 23), (4, 25)):
        ew = k in (19, 21)
        comb_c = np.zeros((CH, CW, 3), np.float32)
        comb_a = np.zeros((CH, CW), np.float32)
        for lane in (0, 1):
            c_l, a_l = lane_cache[k][lane]
            # Lane 0 shifted (+12, -6) for EW or (-12, -6) for NS; Lane 1 opposite
            dx = (12 if lane == 0 else -12) * (1 if ew else -1)
            dy = -6 if lane == 0 else 6
            for y in range(CH):
                sy = y - dy
                if not 0 <= sy < CH:
                    continue
                for x in range(CW):
                    sx = x - dx
                    if 0 <= sx < CW and a_l[sy, sx] >= 0.5:
                        comb_c[y, x] = c_l[sy, sx]
                        comb_a[y, x] = a_l[sy, sx]
        f0 = to_frame(comb_c, comb_a, q)
        assert f0["w"] > 0, (e, k)
        write_shp(os.path.join(out, f"NLOBRDGE{e}.{th}"), CW, CH, [f0, N.empty_frame()])
        made += 1

    print(th, made, "files, match=%.3f" % match_v)
    return match_v


if __name__ == "__main__":
    av = sys.argv[1:]
    out = os.path.join(G, "stage", "PCACHE")
    preview = ""
    if "--out" in av:
        idx = av.index("--out")
        out = av[idx + 1]
        del av[idx : idx + 2]
    if "--preview" in av:
        idx = av.index("--preview")
        preview = av[idx + 1]
        del av[idx : idx + 2]
    pal_dir = os.path.join(T, "batch12", "raw")
    os.makedirs(out, exist_ok=True)
    for arg in av:
        th, p = arg.split("=", 1)
        cut(p, th, out, pal_dir)
    tem_pal = load_pal(os.path.join(pal_dir, "ISOTEM.PAL"))
    sno_pal = load_pal(os.path.join(pal_dir, "ISOSNO.PAL"))
    checked, errors = N.verify_pcache_shps(out, tem_pal, sno_pal)
    print(f"Verified {checked}/64 SHPs; errors={len(errors)}")
    if errors:
        for e in errors[:20]:
            print("ERROR:", e)
        sys.exit(1)
    if preview:
        N.render_contact_sheets(out, preview, tem_pal, sno_pal)
        print("Wrote contact sheets to", preview)
