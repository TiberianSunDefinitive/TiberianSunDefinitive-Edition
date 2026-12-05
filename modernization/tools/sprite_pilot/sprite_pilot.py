"""Offline in-between frames pilot (plan-sprite-frames.md section 10, owner answer 8, lane smooth-1304).

Makes one in-between per frame pair (twice the frame count) for three pilot animations and lays them out next to
the originals for the owner. Never writes into game-src or the game folder: nothing here is installed.

Routes
  flow  classic optical flow (OpenCV DIS, both directions, frames warped toward the middle and blended). Deterministic.
  rife  RIFE 4.25 (MIT, hzwer/Practical-RIFE), run locally on the CPU through the vetted install in
        tools/upscale/interp (weights) and the ComfyUI embedded Python (torch). Skipped when either is missing.
No generative model is used on any animation (owner rule: none on soldiers).

Back to sprite form: alpha thresholded at 0.5; colour snapped to the palette indices present in the source pair
(snapping to the whole palette pulls in key-colour speckle); team colour (indices 16-31) kept as its own plane and
re-snapped to the 16-31 ramp; the shadow (second half of an infantry sheet) interpolated by its own flow.

Usage (from any folder):
  py -I sprite_pilot.py                 all three animations, both routes when available
  py -I sprite_pilot.py --anim SMOKEY --no-rife
Outputs: <graphics>/_sprite_pilot/<anim>/<route>/ (indexed PNG frames + index.json) and comparison sheets and GIFs
in docs/_triage/shots-fixes-1300/smooth-1304/.
"""
import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile

import cv2
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(os.path.dirname(HERE))           # <DEV>/modernization
GFX = os.path.join(MOD, 'graphics')
OUT = os.path.join(GFX, '_sprite_pilot')
SHOTS = os.path.join(MOD, 'docs', '_triage', 'shots-fixes-1300', 'smooth-1304')
INTERP = os.path.join(MOD, 'tools', 'upscale', 'interp')
EMBEDDED_PY = os.path.join(MOD, 'tools', 'upscale', 'comfy', 'ComfyUI_windows_portable', 'python_embeded', 'python.exe')

KEY = np.array([255, 0, 255], np.float32) / 255.0
GROUND = (74, 78, 58)       # A temperate ground tone behind the sprites on the sheets.
SCALE = 3                   # Nearest-neighbour enlargement on the sheets.

# Sequences of body frames (one list per facing). E1 walk: 8 facings x 6 frames from frame 8, shadow in the second
# half of the sheet (292 frames on). Effects: one sequence, no shadow. ms = time one original frame shows at speed 4.
ANIMS = {
    'E1walk': dict(shp='infantry/E1/E1.SHP/E1.SHP.SHP', pal='UNITTEM.PAL', loop=True, team=True, shadow_off=292,
                   seqs=[[8 + 6 * f + k for k in range(6)] for f in range(8)], ms=200, label='E1 rifle infantry, walk (8 facings)'),
    'SMOKEY': dict(shp='anims/SMOKEY/SMOKEY.SHP/SMOKEY.SHP.SHP', pal='ANIM.PAL', loop=False, team=False, shadow_off=None,
                   seqs=[list(range(11))], ms=133, label='SMOKEY smoke puff'),
    'EXPLOSML': dict(shp='anims/EXPLOSML/EXPLOSML.SHP/EXPLOSML.SHP.SHP', pal='ANIM.PAL', loop=False, team=False, shadow_off=None,
                     seqs=[list(range(14))], ms=133, label='EXPLOSML small explosion'),
}


# --- SHP and palette (read only) -----------------------------------------------------------------------------

def read_shp(data):
    _, width, height, count = struct.unpack_from('<4H', data, 0)
    frames = []
    for i in range(count):
        x, y, w, h, flags, _r, _g, _b, _a, _res, off = struct.unpack_from('<4HI4BII', data, 8 + i * 24)
        pix = bytearray(w * h)
        if w and h and off:
            if flags & 2:
                p = off
                for row in range(h):
                    length = struct.unpack_from('<H', data, p)[0]
                    q = p + 2
                    end = p + length
                    col = 0
                    while q < end and col < w:
                        v = data[q]
                        q += 1
                        if v == 0:
                            col += data[q]
                            q += 1
                        else:
                            pix[row * w + col] = v
                            col += 1
                    p = end
            else:
                pix[:] = data[off:off + w * h]
        frames.append((x, y, w, h, bytes(pix)))
    return width, height, frames


def canvas(frames, k, width, height):
    x, y, w, h, pix = frames[k]
    out = np.zeros((height, width), np.uint8)
    if w and h:
        out[y:y + h, x:x + w] = np.frombuffer(pix, np.uint8).reshape(h, w)
    return out


def load_palette(name):
    d = open(os.path.join(GFX, 'palettes', name), 'rb').read()
    return np.array([(d[i * 3] * 255 // 63, d[i * 3 + 1] * 255 // 63, d[i * 3 + 2] * 255 // 63) for i in range(256)], np.uint8)


# --- Interpolation --------------------------------------------------------------------------------------------

def to_rgb(idx, pal):
    rgb = pal[idx].astype(np.float32) / 255.0
    rgb[idx == 0] = KEY
    return rgb


def flow_pair(a, b, up=4):
    """Dense flow a->b on a 4x enlarged grey image (DIS, medium preset), returned at sprite scale."""
    def grey(x):
        big = cv2.resize(x, None, fx=up, fy=up, interpolation=cv2.INTER_CUBIC)
        return (np.clip(cv2.cvtColor(big, cv2.COLOR_RGB2GRAY), 0, 1) * 255).astype(np.uint8)
    dis = cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM)
    f = dis.calc(grey(a), grey(b), None)
    return (cv2.resize(f, (a.shape[1], a.shape[0]), interpolation=cv2.INTER_AREA) / up).astype(np.float32)


def warp(img, flow, k):
    h, w = img.shape[:2]
    gx, gy = np.meshgrid(np.arange(w, dtype=np.float32), np.arange(h, dtype=np.float32))
    return cv2.remap(img, gx + k * flow[..., 0], gy + k * flow[..., 1], cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)


def flow_mid(planes_a, planes_b, guide_a, guide_b, t=0.5):
    """Warps every plane of a and b to time t along the flow of the guide images, then blends."""
    f_ab = flow_pair(guide_a, guide_b)
    f_ba = flow_pair(guide_b, guide_a)
    out = []
    for pa, pb in zip(planes_a, planes_b):
        a_est = 0.5 * (warp(pa, f_ab, -t) + warp(pa, f_ba, t))
        b_est = 0.5 * (warp(pb, f_ab, 1 - t) + warp(pb, f_ba, -(1 - t)))
        out.append((1 - t) * a_est + t * b_est)
    return out


def rife_available():
    return os.path.isfile(EMBEDDED_PY) and os.path.isfile(os.path.join(INTERP, 'weights', 'rife', 'train_log', 'flownet.pkl'))


def rife_mid(pairs):
    """pairs: list of (A, B) float32 HxWx3 images. Runs RIFE 4.25 at 4x input on the CPU in the embedded Python."""
    with tempfile.TemporaryDirectory(prefix='sprite_pilot_') as tmp:
        src = os.path.join(tmp, 'in.npz')
        dst = os.path.join(tmp, 'out.npy')
        np.savez(src, A=np.stack([p[0] for p in pairs]), B=np.stack([p[1] for p in pairs]))
        cmd = [EMBEDDED_PY, '-I', os.path.join(HERE, 'rife_route.py'), src, dst, INTERP]
        env = dict(os.environ, CUDA_VISIBLE_DEVICES='-1')
        subprocess.run(cmd, check=True, env=env)
        return list(np.load(dst))


# --- Back to sprite form ----------------------------------------------------------------------------------------

def snap(rgb, alpha, team, idx_a, idx_b, pal, use_team):
    """Interpolated planes -> palette indices, using only the colours of the source pair."""
    out = np.zeros(alpha.shape, np.uint8)
    opaque = alpha >= 0.5
    used = np.unique(np.concatenate([idx_a[idx_a > 0], idx_b[idx_b > 0]]))
    if used.size == 0 or not opaque.any():
        return out
    team_ids = used[(used >= 16) & (used <= 31)] if use_team else np.array([], np.uint8)
    other_ids = used[(used < 16) | (used > 31)] if use_team else used
    if other_ids.size == 0:
        other_ids = used
    flat = rgb[opaque].reshape(-1, 3) * 255.0

    def nearest(ids):
        cols = pal[ids].astype(np.float32)
        d = ((flat[:, None, :] - cols[None, :, :]) ** 2).sum(axis=2)
        return ids[np.argmin(d, axis=1)]

    choice = nearest(other_ids)
    if use_team and team_ids.size:
        want_team = (team[opaque] >= 0.5)
        if want_team.any():
            choice[want_team] = nearest(team_ids)[want_team]
    out[opaque] = choice
    return out


def make_inbetweens(anim, routes):
    spec = ANIMS[anim]
    width, height, frames = read_shp(open(os.path.join(GFX, spec['shp']), 'rb').read())
    pal = load_palette(spec['pal'])
    result = {r: [] for r in routes}     # per sequence: list of (original idx, shadow) and in-betweens
    originals = []
    rife_jobs = []
    for seq in spec['seqs']:
        body = [canvas(frames, k, width, height) for k in seq]
        shadow = [canvas(frames, k + spec['shadow_off'], width, height) for k in seq] if spec['shadow_off'] else [None] * len(seq)
        originals.append(list(zip(body, shadow)))
        n = len(seq)
        pairs = [(i, (i + 1) % n) for i in range(n)] if spec['loop'] else [(i, i + 1) for i in range(n - 1)]
        for r in routes:
            result[r].append([None] * len(pairs))
        for p, (i, j) in enumerate(pairs):
            ra, rb = to_rgb(body[i], pal), to_rgb(body[j], pal)
            aa, ab = (body[i] > 0).astype(np.float32), (body[j] > 0).astype(np.float32)
            ta = ((body[i] >= 16) & (body[i] <= 31)).astype(np.float32)
            tb = ((body[j] >= 16) & (body[j] <= 31)).astype(np.float32)
            sh = None
            if shadow[i] is not None:
                sa = cv2.GaussianBlur((shadow[i] > 0).astype(np.float32), (5, 5), 1.0)
                sb = cv2.GaussianBlur((shadow[j] > 0).astype(np.float32), (5, 5), 1.0)
                (sh_mid,) = flow_mid([(shadow[i] > 0).astype(np.float32)], [(shadow[j] > 0).astype(np.float32)],
                                     np.repeat(sa[..., None], 3, 2), np.repeat(sb[..., None], 3, 2))
                sh = (sh_mid >= 0.5).astype(np.uint8)
            if 'flow' in routes:
                rgb, alpha, team = flow_mid([ra, aa, ta], [rb, ab, tb], ra, rb)
                result['flow'][-1][p] = (snap(rgb, alpha, team, body[i], body[j], pal, spec['team']), sh)
            if 'rife' in routes:
                rife_jobs.append((len(originals) - 1, p, ra, rb, aa, ab, ta, tb, body[i], body[j], sh))
    if rife_jobs:
        imgs = []
        for job in rife_jobs:
            _, _, ra, rb, aa, ab, ta, tb = job[:8]
            imgs += [(ra, rb), (np.repeat(aa[..., None], 3, 2), np.repeat(ab[..., None], 3, 2)),
                     (np.repeat(ta[..., None], 3, 2), np.repeat(tb[..., None], 3, 2))]
        mids = rife_mid(imgs)
        for n, job in enumerate(rife_jobs):
            s, p, *_rest, idx_a, idx_b, sh = job
            rgb, alpha, team = mids[3 * n], mids[3 * n + 1][..., 0], mids[3 * n + 2][..., 0]
            result['rife'][s][p] = (snap(rgb, alpha, team, idx_a, idx_b, pal, spec['team']), sh)
    return spec, pal, width, height, originals, result


# --- Output -----------------------------------------------------------------------------------------------------

def save_frames(anim, route, spec, pal, originals, mids):
    folder = os.path.join(OUT, anim, route, 'x2')
    os.makedirs(folder, exist_ok=True)
    flat_pal = [int(v) for v in pal.reshape(-1)]
    index = []
    n = 0
    for s, seq in enumerate(spec['seqs']):
        for p, pair in enumerate(mids[s]):
            for kind, plane in (('body', pair[0]), ('shadow', pair[1])):
                if plane is None:
                    continue
                img = Image.fromarray(plane if kind == 'body' else plane * 1, 'P')
                img.putpalette(flat_pal)
                name = 'frame_%04d%s.png' % (n, '' if kind == 'body' else '_shadow')
                img.save(os.path.join(folder, name), transparency=0)
            i = p
            j = (p + 1) % len(seq) if spec['loop'] else p + 1
            index.append(dict(file='frame_%04d.png' % n, sequence=s, after_sim_frame=seq[i], before_sim_frame=seq[j], t=0.5))
            n += 1
    json.dump(dict(anim=anim, route=route, palette=spec['pal'], note='pilot only, not installed', frames=index),
              open(os.path.join(folder, 'index.json'), 'w'), indent=1)
    return folder


def rgba(idx, shadow, pal):
    h, w = idx.shape
    img = np.zeros((h, w, 4), np.uint8)
    if shadow is not None:
        img[shadow > 0] = (0, 0, 0, 110)
    op = idx > 0
    img[op, :3] = pal[idx[op]]
    img[op, 3] = 255
    return Image.fromarray(img, 'RGBA')


def timeline(originals_seq, mids_seq, loop):
    """Original frames each held for two slots, and the 2x sequence original/in-between alternating."""
    orig, dbl = [], []
    for i, frame in enumerate(originals_seq):
        orig += [(frame, False), (frame, False)]
        dbl.append((frame, False))
        if i < len(mids_seq) and mids_seq[i] is not None:
            dbl.append((mids_seq[i], True))
    if not loop:
        orig = orig[:-1]
    return orig, dbl


def contact_sheet(anim, spec, pal, width, height, originals, result, routes):
    cell_w, cell_h = width * SCALE, height * SCALE
    label_w = 150
    rows = []
    for s in range(len(originals)):
        orig, _ = timeline(originals[s], result[routes[0]][s], spec['loop'])
        rows.append(('facing %d original' % s if len(originals) > 1 else 'original', orig))
        for r in routes:
            _, dbl = timeline(originals[s], result[r][s], spec['loop'])
            rows.append(('%s 2x' % ('flow' if r == 'flow' else 'RIFE 4.25'), dbl))
    cols = max(len(r[1]) for r in rows)
    title_h = 28
    sheet = Image.new('RGBA', (label_w + cols * cell_w, title_h + len(rows) * (cell_h + 6)), GROUND + (255,))
    draw = ImageDraw.Draw(sheet)
    draw.text((6, 6), '%s: original (each frame shown twice) vs 2x frame count; yellow bar = made in-between' % spec['label'], fill=(255, 255, 255, 255))
    for r, (label, cells) in enumerate(rows):
        y = title_h + r * (cell_h + 6)
        draw.text((6, y + cell_h // 2 - 6), label, fill=(255, 255, 255, 255))
        for c, (frame, made) in enumerate(cells):
            img = rgba(frame[0], frame[1], pal).resize((cell_w, cell_h), Image.NEAREST)
            sheet.alpha_composite(img, (label_w + c * cell_w, y))
            if made:
                draw.rectangle([label_w + c * cell_w + 4, y + cell_h + 1, label_w + (c + 1) * cell_w - 4, y + cell_h + 4], fill=(255, 210, 0, 255))
        if (r % (1 + len(routes))) == len(routes):
            draw.line([0, y + cell_h + 5, sheet.width, y + cell_h + 5], fill=(30, 30, 30, 255))
    path = os.path.join(SHOTS, 'pilot_%s_sheet.png' % anim)
    sheet.convert('RGB').save(path)
    return path


def compare_gif(anim, spec, pal, width, height, originals, result, routes, seq_index=0):
    """Side by side: original | flow | RIFE, all in step, the 2x versions twice as many frames in the same time."""
    cell_w, cell_h = width * SCALE * 2, height * SCALE * 2
    panes = ['original'] + routes
    orig, _ = timeline(originals[seq_index], result[routes[0]][seq_index], spec['loop'])
    seqs = [orig] + [timeline(originals[seq_index], result[r][seq_index], spec['loop'])[1] for r in routes]
    count = max(len(s) for s in seqs)
    frames = []
    for k in range(count):
        canvas_img = Image.new('RGBA', (len(panes) * cell_w, cell_h + 18), GROUND + (255,))
        draw = ImageDraw.Draw(canvas_img)
        for p, seq in enumerate(seqs):
            frame, _ = seq[min(k, len(seq) - 1)]
            canvas_img.alpha_composite(rgba(frame[0], frame[1], pal).resize((cell_w, cell_h), Image.NEAREST), (p * cell_w, 18))
            draw.text((p * cell_w + 4, 2), panes[p] if p == 0 else (('flow' if panes[p] == 'flow' else 'RIFE') + ' 2x'), fill=(255, 255, 255, 255))
        frames.append(canvas_img.convert('RGB'))
    path = os.path.join(SHOTS, 'pilot_%s%s.gif' % (anim, '' if len(originals) == 1 else '_facing%d' % seq_index))
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=max(spec['ms'] // 2, 20), loop=0)
    return path


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--anim', choices=sorted(ANIMS) + ['all'], default='all')
    ap.add_argument('--no-rife', action='store_true')
    args = ap.parse_args()
    routes = ['flow']
    if not args.no_rife:
        if rife_available():
            routes.append('rife')
        else:
            print('RIFE: local install not found, flow only')
    os.makedirs(SHOTS, exist_ok=True)
    for anim in (sorted(ANIMS) if args.anim == 'all' else [args.anim]):
        spec, pal, width, height, originals, result = make_inbetweens(anim, routes)
        for r in routes:
            print(anim, r, '->', save_frames(anim, r, spec, pal, originals, result[r]))
        print(anim, 'sheet ->', contact_sheet(anim, spec, pal, width, height, originals, result, routes))
        for s in ([0, 2] if len(originals) > 1 else [0]):
            print(anim, 'gif ->', compare_gif(anim, spec, pal, width, height, originals, result, routes, s))


if __name__ == '__main__':
    sys.exit(main())
