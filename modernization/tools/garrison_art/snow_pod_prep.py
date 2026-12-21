"""snow_pod_prep.py: prepare paired 4:3 inputs for snowy CA pod buildings (A0 intact and A1 damaged).

For each of the 9 CA pod types and frame in (0, 1), writes:
  inputs/s_<NAME>_A<F>_ref.png   Image 1: approved temperate fortified pod (T<F>) with house-colour in #FF00FF
  inputs/s_<NAME>_A<F>_spr.png   Image 2: un-melted bicubic 1999 snow sprite (A<F>), exact same framing
  inputs/s_<NAME>_A<F>.json      fit.py metadata using union box of T<F> and A<F>
"""
import json, os, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
import clean_prep as CP
import dmg_prep as DP

SMALL = (1168, 876)
PODS = ['CA0001', 'CA0002', 'CA0003', 'CA0004', 'CA0005', 'CA0006', 'CA0010', 'CA0015', 'CA0016']


def run(name, frame):
    kT = f'{name}_T{frame}'
    kA = f'{name}_A{frame}'
    dT = os.path.join(P.OUT, 'fitted', kT)
    fT = json.load(open(dT + '/fit.json'))
    bA = P.box_of(name, 'A', frame)
    bT = fT['box']
    box = [min(bT[0], bA[0]), min(bT[1], bA[1]), max(bT[2], bA[2]), max(bT[3], bA[3])]
    bw, bh = box[2] - box[0], box[3] - box[1]
    sc = min(P.GW * 0.94 / bw, P.GH * 0.94 / bh)
    w, h = round(bw * sc), round(bh * sc)
    at = [(P.GW - w) // 2, (P.GH - h) // 2, w, h]

    I = os.path.join(P.OUT, 'inputs')
    # Image 1: approved temperate fortified pod with #FF00FF accent
    ref_rgba = DP.pad_rgba(DP.intact_magenta(dT), bT, box, k=4)
    CP.paste(ref_rgba, at).resize(SMALL, Image.LANCZOS).save(os.path.join(I, f's_{kA}_ref.png'))

    # Image 2: bare 1999 snow sprite (A<frame>), crisp bicubic on #0000FF
    oA, _ = P.body(name, 'A', frame)
    oA = P.crop(oA, (oA.shape[1] // 2, oA.shape[0] // 2), box, 0)
    sA = np.empty((P.GH, P.GW, 3), np.uint8); sA[:] = P.BLUE
    cA = np.where(oA[..., 3:] > 0, oA[..., :3], np.array(P.BLUE, np.uint8)).astype(np.uint8)
    sA[at[1]:at[1] + h, at[0]:at[0] + w] = np.asarray(Image.fromarray(cA).resize((w, h), Image.BICUBIC))
    Image.fromarray(sA).resize(SMALL, Image.LANCZOS).save(os.path.join(I, f's_{kA}_spr.png'))

    meta = dict(
        size=[P.GW, P.GH],
        cells=[dict(name=name, th='A', frame=frame, box=box, cell=[0, 0, P.GW, P.GH], at=at, scale=sc)]
    )
    json.dump(meta, open(os.path.join(I, f's_{kA}.json'), 'w'), indent=1)
    print(f'{kA}: box={box} scale={sc:.3f}')


if __name__ == '__main__':
    for name in PODS:
        for frame in (0, 1):
            run(name, frame)
