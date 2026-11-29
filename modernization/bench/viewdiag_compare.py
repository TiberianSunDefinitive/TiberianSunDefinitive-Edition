"""Compares two runs of the same mission at different sizes: for each object in view in both shots, the mean absolute
difference of its render rectangle (frame pixels, images are half scale). Large differences are candidate vanishing sprites.
viewdiag_compare.py runA runB [threshold]"""
import re, sys, os
from PIL import Image, ImageChops
def load(d):
    out = {}
    imgs = {}
    for line in open(os.path.join(d, 'debug.log'), errors='replace'):
        if '[VIEWDIAG_OBJ]' not in line: continue
        head, _, ev = line.partition('events=')
        f = dict(re.findall(r'(\w+)=(\S+)', head.split('[VIEWDIAG_OBJ]')[1]))
        s = int(f['shot'])
        if s not in imgs: imgs[s] = Image.open(os.path.join(d, f'VIEWDIAG_{s}.BMP')).convert('RGB')
        f['img'] = imgs[s]; f['ev'] = ev
        out[(s, f['id'], f['kind'])] = f
    return out
A = load(sys.argv[1]); B = load(sys.argv[2]); thr = float(sys.argv[3]) if len(sys.argv) > 3 else 12
def crop(f):
    x, y, w, h = map(int, f['render'].split(','))
    box = (x // 2, y // 2, (x + w) // 2, (y + h) // 2)
    im = f['img']
    if box[0] < 0 or box[1] < 0 or box[2] > im.width or box[3] > im.height or box[2] - box[0] < 3 or box[3] - box[1] < 3: return None
    return im.crop(box)
n = 0; bad = 0
for k, fa in sorted(A.items()):
    fb = B.get(k)
    if not fb: continue
    if fa['in_view'] != '1' or fb['in_view'] != '1': continue
    if 'visual_hidden' in fa['ev']: continue
    ca, cb = crop(fa), crop(fb)
    if ca is None or cb is None or ca.size != cb.size: continue
    n += 1
    d = ImageChops.difference(ca, cb).convert('L')
    px = list(d.get_flattened_data()) if hasattr(d, 'get_flattened_data') else list(d.getdata())
    m = sum(px) / len(px)
    if m > thr:
        bad += 1
        print(f"shot={k[0]} {fa['kind']} {fa['type']} id={fa['id']} cell={fa['cell']} diff={m:.1f} renderA={fa['render']} renderB={fb['render']}")
print('compared', n, 'differing', bad)
