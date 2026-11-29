"""posefit -- choose heading/elevation for a voxel cameo by matching its silhouette to the ORIGINAL cameo's subject silhouette.

For each (heading, elevation) the model is rendered small (alpha only used), its bounding box is scaled to the original
subject's bounding box (non-uniform, with an aspect-ratio penalty) and the overlap (IoU) is scored.  It only proposes
candidates; the final pose is checked by eye on the proof sheets."""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import vox_render as vr, voxset as vs, cameolib as cl, origmask as om, themes, specs

def bbox(m):
    ys, xs = np.nonzero(m)
    return xs.min(), ys.min(), xs.max() + 1, ys.max() + 1

def fit(cam, heads=range(0, 360, 15), elevs=(30, 36, 42, 48, 54), size=(128, 96)):
    om_ = om.subject_mask(cam)
    # restrict the target to the largest blob plus anything big (the original may have a shadow-less split subject)
    om_big = np.array(Image.fromarray((om_ * 255).astype(np.uint8)).resize(size, Image.NEAREST)) > 127
    x0, y0, x1, y1 = bbox(om_big)
    tw, th = x1 - x0, y1 - y0
    bg = np.zeros((size[1], size[0], 3), np.float32) + 20
    out = []
    for e in elevs:
        for h in heads:
            img, info = vr.render(vs.parts(cam), 'GDI', h, e, 'smooth', size, 1, 0.98, 0.98, (0.5, 0.5), bg, None, 0.0, ground_shadow=False)
            a = info['alpha'] > 0.5
            if a.sum() < 20:
                continue
            ax0, ay0, ax1, ay1 = bbox(a)
            crop = Image.fromarray((a[ay0:ay1, ax0:ax1] * 255).astype(np.uint8)).resize((tw, th), Image.BILINEAR)
            c = np.array(crop) > 127
            t = om_big[y0:y1, x0:x1]
            iou = (c & t).sum() / max(1, (c | t).sum())
            asp = np.log(((ax1 - ax0) / (ay1 - ay0)) / (tw / th))
            dh = abs(((h - 225 + 180) % 360) - 180)
            out.append((iou - 0.25 * abs(asp) - 0.12 * dh / 180.0, h, e, iou, float(np.exp(asp))))
    out.sort(reverse=True)
    return out

if __name__ == '__main__':
    cams = sys.argv[1:] or vs.VOXCAMEOS
    res = {}
    for c in cams:
        r = fit(c)
        res[c] = r[:4]
        print(c, [(round(s, 2), h, e) for s, h, e, _, _ in r[:4]], flush=True)
    json.dump(res, open(os.path.join(os.environ.get('TEMP', '.'), 'posefit.json'), 'w'))
