"""dmg_prep.py KEY0 ...: prepare paired 4:3 inputs for damaged garrisoned building art.

For each intact key <NAME>_<T|A>0 in fitted/, writes:
  inputs/d_<NAME>_<T|A>1_small.png  Image 1: destaired 1999 damaged sprite (frame 1) on flat #0000FF
  inputs/d_<NAME>_<T|A>1_ref.png    Image 2: approved intact garrisoned art with house-colour accent in #FF00FF
  inputs/d_<NAME>_<T|A>1.json       fit.py metadata using the union of intact/damaged canvas boxes
"""
import json, os, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
import clean_prep as CP

SMALL = (1168, 876)


def union_box(name, th, base_box):
    b1 = P.box_of(name, th, 1)
    return [
        min(base_box[0], b1[0]),
        min(base_box[1], b1[1]),
        max(base_box[2], b1[2]),
        max(base_box[3], b1[3]),
    ]


def intact_magenta(d):
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA'), np.float32)
    a = np.asarray(Image.open(d + '/accent4x.png').convert('L'), np.float32) / 255.0
    # Paint house-colour plane pure magenta #FF00FF shaded gently by underlying luma
    luma = (m[..., 0] * 0.299 + m[..., 1] * 0.587 + m[..., 2] * 0.114) / 200.0
    shade = np.clip(luma, 0.55, 1.0)[..., None]
    mag = shade * np.array([255.0, 0.0, 255.0], np.float32)
    rgb = m[..., :3] * (1.0 - a[..., None]) + mag * a[..., None]
    return np.dstack([np.clip(rgb, 0, 255).astype(np.uint8), m[..., 3].astype(np.uint8)])


def pad_rgba(rgba, old_box, new_box, k=4):
    nw, nh = (new_box[2] - new_box[0]) * k, (new_box[3] - new_box[1]) * k
    out = np.zeros((nh, nw, 4), np.uint8)
    ox = (old_box[0] - new_box[0]) * k
    oy = (old_box[1] - new_box[1]) * k
    out[oy:oy + rgba.shape[0], ox:ox + rgba.shape[1]] = rgba
    return out


def run(key0):
    d0 = os.path.join(P.OUT, 'fitted', key0)
    f0 = json.load(open(d0 + '/fit.json'))
    name, th = f0['name'], f0['th']
    key1 = f'{name}_{th}1'
    box = union_box(name, th, f0['box'])
    bw, bh = box[2] - box[0], box[3] - box[1]
    sc = min(P.GW * 0.94 / bw, P.GH * 0.94 / bh)
    w, h = round(bw * sc), round(bh * sc)
    at = [(P.GW - w) // 2, (P.GH - h) // 2, w, h]

    I = os.path.join(P.OUT, 'inputs')
    # Image 1 (old layout): destaired damaged sprite (kept for reference)
    o1, _ = P.body(name, th, 1)
    o1 = P.crop(o1, (o1.shape[1] // 2, o1.shape[0] // 2), box, 0)
    # Crisp un-melted damaged sprite layout (nearest-neighbor to avoid clay/wax melting)
    s1n = np.empty((P.GH, P.GW, 3), np.uint8); s1n[:] = P.BLUE
    c1 = np.where(o1[..., 3:] > 0, o1[..., :3], np.array(P.BLUE, np.uint8)).astype(np.uint8)
    c1_up = np.asarray(Image.fromarray(c1).resize((w, h), Image.BICUBIC))
    s1n[at[1]:at[1] + h, at[0]:at[0] + w] = c1_up
    Image.fromarray(s1n).resize(SMALL, Image.LANCZOS).save(os.path.join(I, f'd_{key1}_spr.png'))
    # Image 2: approved intact garrisoned building with house-colour magenta
    ref_rgba = pad_rgba(intact_magenta(d0), f0['box'], box, k=4)
    CP.paste(ref_rgba, at).resize(SMALL, Image.LANCZOS).save(os.path.join(I, f'd_{key1}_ref.png'))

    # Metadata for fit.py
    meta = dict(
        size=[P.GW, P.GH],
        cells=[dict(name=name, th=th, frame=1, box=box, cell=[0, 0, P.GW, P.GH], at=at, scale=sc)]
    )
    json.dump(meta, open(os.path.join(I, f'd_{key1}.json'), 'w'), indent=1)
    print(f'{key1}: box={box} at={at} scale={sc:.3f}')


if __name__ == '__main__':
    for k in sys.argv[1:]:
        run(k)
