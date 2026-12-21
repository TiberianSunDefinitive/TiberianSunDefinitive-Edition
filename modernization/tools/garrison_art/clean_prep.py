"""clean_prep.py KEY ...: the two pictures for "take the fortifications away" (wave 3800, section clean).

inputs/c_<KEY>_small.png  Image 1: the accepted picture itself (fitted/<KEY>), house colour as neutral grey, on flat #0000FF, sheet size
inputs/c_<KEY>_ref.png    Image 2: the sprite without its pixel grid (destair.py), same framing: what stands behind the props
inputs/c_<KEY>.json       cells for fit.py, from the fitted picture's own canvas
inputs/prompts/prompt_c_<KEY>.txt  PROMPT_CLEAN.txt with the description

    py -I clean_prep.py --again KEY[:ATTEMPT]   after "NOT REMOVED" of clean_merge.py: the plates that the model kept are painted magenta in
                                               Image 1 and named so in the prompt. No words by hand.
"""
import json, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P, prep_clean as C
SMALL = (1168, 876)
BEHIND = json.load(open(os.path.join(P.OUT, 'clean_behind.json'), encoding='utf-8')) if os.path.exists(os.path.join(P.OUT, 'clean_behind.json')) else {}   # one line per building: what stands behind the props


AGAIN = ('\n\nMAGENTA: the parts of Image 1 painted magenta #FF00FF are steel barricade plates. They are NOT doors and not part of the building. Remove '
         'every one of them completely, down to its lower edge; build the plain surface that Image 2 shows at that place, and only blue where Image 2 is blue. '
         'No magenta, plate, door or frame remains there.')


def smooth_sharp(rgb, mask, w, h):
    """Image 2 of the clean versions, sharper than prep_clean.smooth (3801c, 2026-12-15 night): the blurred one gave soft clouds in glass and rust.
    Same destair, but the colour is sharpened (two radii) BEFORE it meets the blue, so no halo stands on the outline."""
    from scipy import ndimage as ndi
    m = np.asarray(Image.fromarray(C.DA.msaa16_straight_mask(mask, scale=4, sigma_1x=1.1, preserve_thin=True)).resize((w, h), Image.LANCZOS), np.float32) / 255
    c = C.D.destair(rgb, mask, w / mask.shape[1])
    c = np.asarray(Image.fromarray(c.astype(np.uint8)).resize((w, h), Image.LANCZOS), np.float32)
    for r, a in ((3.0, 1.3), (1.2, 0.9)):
        c = np.clip(c + a * (c - ndi.gaussian_filter(c, (r, r, 0))), 0, 255)
    return np.clip(c * m[..., None] + np.array(P.BLUE, np.float32) * (1 - m[..., None]), 0, 255).astype(np.uint8)


def art_rgba(d, key, att):
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA')).copy()
    if att:
        import clean_merge as M
        f = json.load(open(d + '/fit.json')); acc = np.asarray(Image.open(d + '/accent4x.png').convert('L'))
        sub, _, W, H = M.load_new(key, os.path.join(P.OUT, 'raw', 'c_%s_a%s.jpg' % (key, att)), f['box'])
        reg = json.load(open(os.path.join(P.OUT, 'clean', key, 'fit.json')))['clean']['reg']
        q = M.ndi.binary_dilation(M.left_over(m, acc, M.reduce(sub, reg, W, H)), iterations=2); print('   marked', int(q.sum()))
        k = (m[..., :3].mean(-1) / 200).clip(.55, 1)[..., None] * np.array([255, 0, 255.]); m[q, :3] = k[q]; m[q, 3] = 255
    return m


def paste(rgba, at):
    """RGBA 4x art, premultiplied resize, over blue at the sheet place."""
    x, y, w, h = at
    f = rgba.astype(np.float32); a = f[..., 3:] / 255
    pm = np.dstack([f[..., :3] * a, f[..., 3]])
    r = np.dstack([np.asarray(Image.fromarray(pm[..., i]).resize((w, h), Image.LANCZOS)) for i in range(4)])
    al = np.clip(r[..., 3:] / 255, 0, 1)
    s = np.empty((P.GH, P.GW, 3), np.float32); s[:] = P.BLUE
    s[y:y + h, x:x + w] = r[..., :3] + np.array(P.BLUE, np.float32) * (1 - al)
    return Image.fromarray(np.clip(s, 0, 255).astype(np.uint8))


def run(key, att=''):
    d = os.path.join(P.OUT, 'fitted', key); f = json.load(open(d + '/fit.json')); I = os.path.join(P.OUT, 'inputs')
    box = f['box']; bw, bh = box[2] - box[0], box[3] - box[1]
    sc = min(P.GW * .94 / bw, P.GH * .94 / bh); w, h = round(bw * sc), round(bh * sc)
    at = [(P.GW - w) // 2, (P.GH - h) // 2, w, h]
    paste(art_rgba(d, key, att), at).resize(SMALL, Image.LANCZOS).save(I + '/c_%s_small.png' % key)
    o, _ = P.body(f['name'], f['th'], f['frame']); o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), box, 0)
    s = np.empty((P.GH, P.GW, 3), np.uint8); s[:] = P.BLUE
    s[at[1]:at[1] + h, at[0]:at[0] + w] = smooth_sharp(o[..., :3], o[..., 3] > 0, w, h)
    Image.fromarray(s).resize(SMALL, Image.LANCZOS).save(I + '/c_%s_ref.png' % key)
    json.dump(dict(size=[P.GW, P.GH], cells=[dict(name=f['name'], th=f['th'], frame=f['frame'], box=box, cell=[0, 0, P.GW, P.GH], at=at, scale=sc)]),
              open(I + '/c_%s.json' % key, 'w'), indent=1)
    t = P.OUT + '/PROMPT_CLEAN.txt'
    ds = json.load(open(P.OUT + '/descriptions.json')); ds.update({k: v for k, v in json.load(open(P.OUT + '/buildings_trial.json')).items() if k not in ds})
    if os.path.exists(P.OUT + '/descriptions_pod.json'):
        ds.update({k: v for k, v in json.load(open(P.OUT + '/descriptions_pod.json', encoding='utf-8')).items() if k not in ds})
    if os.path.exists(t):
        key_t = key[:-3] + '_T0' if len(key) > 3 else key
        desc = ds.get(key) or ds.get(key_t) or ds.get(key[:-3]) or ''
        behind_default = 'the same as the wall beside them.'
        if f['th'] == 'A' and key not in BEHIND:
            behind_default = 'the same snowy/frosted wall, legs, ground snow, and icicles as Image 2; preserve the exact crisp matte settled blue-white snow, frost dusting, and icicles of Image 1.'
        open(I + '/prompts/prompt_c_%s.txt' % key, 'w', encoding='utf-8').write(open(t, encoding='utf-8').read().replace('{BUILDING}', desc).replace('{BEHIND}', BEHIND.get(key, behind_default)).replace('\n\nBEHIND', (AGAIN if att else '') + '\n\nBEHIND', 1))
    print(key, 'ok', at)


if __name__ == '__main__':
    a = sys.argv[1:]; again = a[0] == '--again'
    for k in a[again:]: k, _, n = k.partition(':'); run(k, (n or '1') if again else '')
