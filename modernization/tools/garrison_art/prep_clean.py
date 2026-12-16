"""prep_clean.py: trial sheets without the 1999 pixel grid (see destair.py).

    py -I prep_clean.py SHEET COLSxROWS NAME:TH:FRAME ...          the game's sprite, cleaned
    py -I prep_clean.py --redo SHEET COLSxROWS NAME:TH:FRAME ...   the garrison art already drawn, as input for a clean-up
Same files as prep.py, so fit.py takes the result.
"""
import json, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, destair as D
import dealias as DA


def smooth(rgb, mask, w, h):
    m = np.asarray(Image.fromarray(DA.msaa16_straight_mask(mask, scale=4, sigma_1x=1.1, preserve_thin=True)).resize((w, h), Image.LANCZOS), np.float32) / 255
    c = D.destair(rgb, mask, w / mask.shape[1])
    c = np.asarray(Image.fromarray(c.astype(np.uint8)).resize((w, h), Image.LANCZOS), np.float32)
    return np.clip(c * m[..., None] + np.array(P.BLUE, np.float32) * (1 - m[..., None]), 0, 255).astype(np.uint8)


if __name__ == '__main__':
    a = sys.argv[1:]; redo = a[0] == '--redo'; a = a[redo:]
    cols, rows = map(int, a[1].split('x'))
    P.smooth = smooth
    P.prep(a[0], a[2:], cols, rows)
    if redo:
        meta = json.load(open(os.path.join(P.OUT, 'inputs', a[0] + '.json')))
        s = np.empty((P.GH, P.GW, 3), np.uint8); s[:] = P.BLUE
        for c in meta['cells']:
            d = os.path.join(P.OUT, 'fitted', '%s_%s%d' % (c['name'], c['th'], c['frame']))
            m = np.asarray(Image.open(d + '/master4x.png'), np.float32); k = np.asarray(Image.open(d + '/accent4x.png'), np.float32)[..., None] / 255
            assert json.load(open(d + '/fit.json'))['box'] == c['box']
            rgb = m[..., :3] * (1 - k) + k * m[..., :3] / 200 * np.array([255, 0, 255.]); al = m[..., 3:] / 255
            rgb = np.clip(rgb * al + np.array(P.BLUE, np.float32) * (1 - al), 0, 255).astype(np.uint8)
            x, y, w, h = c['at']; s[y:y + h, x:x + w] = np.asarray(Image.fromarray(rgb).resize((w, h), Image.LANCZOS))
        Image.fromarray(s).save(os.path.join(P.OUT, 'inputs', a[0] + '_1_art.png'))
