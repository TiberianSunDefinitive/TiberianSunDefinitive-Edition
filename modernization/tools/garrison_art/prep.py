"""prep.py: conditioning sheets for the garrisoned building art (held civilian structures, fortified).

    py -I prep.py SHEET NAME:TH:FRAME ...      FRAME 0 normal, 1 damaged; up to 4 cells, 2x2

Writes graphics/garrison_art/inputs/<SHEET>_1_art.png (the game's own sprite, smoothed, on #0000FF),
<SHEET>_2_guide.png (the same picture with today's overlays: where bags, plates and house colour stand; magenta is
house colour) and <SHEET>.json (cell boxes and scales for fit.py).
"""
import json, os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(TOOLS, 'garrison_accent'))
sys.path.insert(0, os.path.join(TOOLS, 'building_upscale'))
import accent as AC
import dealias as DA
from scipy import ndimage as ndi

OUT = os.path.join(os.path.dirname(TOOLS), 'graphics', 'garrison_art')
BLUE = (0, 0, 255)
GW, GH = 2336, 1752
MARGIN = 12      # 1x pixels kept free round the art for sandbags


def body(name, th, frame):
    """The art frame as RGBA on its own SHP canvas (no shadow)."""
    b = AC.TYPES[name]
    W, H, fr = AC.art(b, th)
    f = fr[frame]
    idx = np.zeros((H, W), np.uint8)
    idx[f['y']:f['y'] + f['h'], f['x']:f['x'] + f['w']] = np.frombuffer(bytes(f['pix']), np.uint8).reshape(f['h'], f['w'])
    rgba = np.zeros((H, W, 4), np.uint8)
    rgba[..., :3] = np.array(AC.art_pal(name, th), np.uint8)[idx]
    rgba[..., 3] = np.where(idx > 0, 255, 0)
    return rgba, idx


def held(name, th, frame):
    """Today's overlays alone on the art, house colour magenta, no flag; RGBA aligned with body() grown by PAD."""
    b = AC.TYPES[name]
    W, H, fr = AC.art(b, th)
    keep_foot, keep_g = AC.flag_foot, AC.THEATER[th]['ground']
    keep_sh = fr[len(fr) // 2 + frame]
    AC.flag_foot = lambda *a: None
    AC.THEATER[th]['ground'] = BLUE
    blank = dict(keep_sh, pix=bytes(len(keep_sh['pix'])))
    fr[len(fr) // 2 + frame] = blank
    try:
        cv = AC.tile(b, th, (255, 0, 255), damaged=bool(frame))
    finally:
        AC.flag_foot, AC.THEATER[th]['ground'] = keep_foot, keep_g
        fr[len(fr) // 2 + frame] = keep_sh
    a = np.array(cv.px, np.uint8)
    return a, cv.P


def box_of(name, th, frame):
    """Region of interest in draw-point coordinates: the art and the sandbags."""
    a, P = held(name, th, frame)
    ys, xs = np.nonzero((a != np.array(BLUE, np.uint8)).any(-1))
    return (int(xs.min()) - P[0] - MARGIN, int(ys.min()) - P[1] - MARGIN // 2,
            int(xs.max()) + 1 - P[0] + MARGIN, int(ys.max()) + 1 - P[1] + MARGIN)


def crop(a, origin, box, fill):
    x0, y0, x1, y1 = box
    out = np.empty((y1 - y0, x1 - x0, a.shape[2]), np.uint8)
    out[:] = fill
    ax0, ay0 = x0 + origin[0], y0 + origin[1]
    sx, sy = max(0, ax0), max(0, ay0)
    ex, ey = min(a.shape[1], ax0 + x1 - x0), min(a.shape[0], ay0 + y1 - y0)
    out[sy - ay0:ey - ay0, sx - ax0:ex - ax0] = a[sy:ey, sx:ex]
    return out


def smooth(rgb, mask, w, h):
    m = np.asarray(Image.fromarray(DA.msaa16_straight_mask(mask, scale=4, sigma_1x=0.8, preserve_thin=True)).resize((w, h), Image.LANCZOS), np.float32) / 255
    inds = ndi.distance_transform_edt(~mask, return_indices=True)[1]
    c = np.asarray(Image.fromarray(rgb[inds[0], inds[1]]).resize((w, h), Image.BICUBIC), np.float32)
    return np.clip(c * m[..., None] + np.array(BLUE, np.float32) * (1 - m[..., None]), 0, 255).astype(np.uint8)


def prep(sheet, cells, cols=2, rows=2):
    s1 = np.empty((GH, GW, 3), np.uint8); s1[:] = BLUE
    s2 = s1.copy()
    cw, ch = GW // cols, GH // rows
    meta = []
    for k, spec in enumerate(cells):
        name, th, frame = spec.split(':'); frame = int(frame)
        box = box_of(name, th, frame)
        bw, bh = box[2] - box[0], box[3] - box[1]
        sc = min(cw * 0.94 / bw, ch * 0.94 / bh)
        w, h = round(bw * sc), round(bh * sc)
        r, c = divmod(k, cols)
        ox, oy = c * cw + (cw - w) // 2, r * ch + (ch - h) // 2
        a, _ = body(name, th, frame)
        a = crop(a, (a.shape[1] // 2, a.shape[0] // 2), box, 0)
        s1[oy:oy + h, ox:ox + w] = smooth(a[..., :3], a[..., 3] > 0, w, h)
        g, P = held(name, th, frame)
        g = crop(g, P, box, BLUE)
        s2[oy:oy + h, ox:ox + w] = smooth(g, (g != np.array(BLUE, np.uint8)).any(-1), w, h)
        meta.append(dict(name=name, th=th, frame=frame, box=box, cell=[c * cw, r * ch, cw, ch], at=[ox, oy, w, h], scale=sc))
    d = os.path.join(OUT, 'inputs')
    Image.fromarray(s1).save(os.path.join(d, sheet + '_1_art.png'))
    Image.fromarray(s2).save(os.path.join(d, sheet + '_2_guide.png'))
    json.dump(dict(size=[GW, GH], cells=meta), open(os.path.join(d, sheet + '.json'), 'w'), indent=1)
    print(sheet, cells)


if __name__ == '__main__':
    prep(sys.argv[1], sys.argv[2:])
