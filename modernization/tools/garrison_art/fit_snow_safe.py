"""fit_snow_safe.py KEY RAW_PATH [THRESH]: run fit.py on s_<KEY>, snapping to exact nominal framing if fit.py drifts."""
import json, os, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, fit as F, dealias as DA


def run(key, raw_path, thresh=0.015):
    sheet = f's_{key}'
    F.fit(sheet, raw_path)
    d = os.path.join(P.OUT, 'fitted', key)
    fj = json.load(open(os.path.join(d, 'fit.json')))
    ratio = fj['reg'][0] / fj['nominal']
    if abs(ratio - 1.0) > thresh or fj['score'] < 0.72:
        meta = json.load(open(os.path.join(P.OUT, 'inputs', sheet + '.json')))
        c = meta['cells'][0]
        im = np.asarray(Image.open(raw_path).convert('RGB'))
        fx, fy = im.shape[1] / meta['size'][0], im.shape[0] / meta['size'][1]
        x, y, w, h = c['cell']
        x0, y0, x1, y1 = round(x * fx), round(y * fy), round((x + w) * fx), round((y + h) * fy)
        sub = F.key_all(im[y0:y1, x0:x1])
        box = c['box']
        W, H = box[2] - box[0], box[3] - box[1]
        s = c['scale'] * (fx + fy) / 2
        ox, oy = c['at'][0] * fx - x0, c['at'][1] * fy - y0
        m = DA.reduce_affine_premult(sub, 1 / s, (-ox / s, -oy / s), W, H, F.K)
        acc, neu = F.split_magenta(m)
        Image.fromarray(neu).save(os.path.join(d, 'master4x.png'))
        Image.fromarray(acc).save(os.path.join(d, 'accent4x.png'))
        fj['reg'] = [float(s), float(ox), float(oy)]
        fj['reg_mode'] = 'nominal_from_ref'
        json.dump(fj, open(os.path.join(d, 'fit.json'), 'w'))
        print(f'  -> SNAPPED {key} to exact nominal framing (was ratio={ratio:.4f}, score={fj["score"]:.3f})')


if __name__ == '__main__':
    run(sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 0.015)
