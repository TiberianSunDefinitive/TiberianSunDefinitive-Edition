"""For every logged object that was submitted (recs>0) and lies in view, reports the share of dark pixels in its render rect
on the shot image: viewdiag_dark.py run_dir. A submitted sprite sitting in black is a candidate vanishing sprite."""
import re, sys, os
from PIL import Image
d = sys.argv[1]
thr = float(sys.argv[2]) if len(sys.argv) > 2 else 0.9
log = open(os.path.join(d, 'debug.log'), errors='replace').read().splitlines()
imgs = {}
for line in log:
    if '[VIEWDIAG_OBJ]' not in line: continue
    head, _, ev = line.partition('events=')
    f = dict(re.findall(r'(\w+)=(\S+)', head.split('[VIEWDIAG_OBJ]')[1]))
    shot = int(f['shot'])
    if shot not in imgs:
        imgs[shot] = Image.open(os.path.join(d, f'VIEWDIAG_{shot}.BMP')).convert('L')
    if f['in_view'] != '1': continue
    recs = [int(m) for m in re.findall(r'recs=(\d+)', ev)]
    if not recs or max(recs) == 0: continue
    x, y, w, h = map(int, f['render'].split(','))
    im = imgs[shot]
    box = (max(0, x // 2), max(0, y // 2), min(im.width, (x + w) // 2), min(im.height, (y + h) // 2))
    if box[2] <= box[0] or box[3] <= box[1]: continue
    px = list(im.crop(box).getdata())
    dark = sum(1 for p in px if p < 14) / len(px)
    if dark >= thr:
        print(f"shot={shot} {f['kind']} {f['type']} cell={f['cell']} local={f['local_true']}/{f['local_false']} mapped={f['mapped']} render={f['render']} dark={dark:.2f} recs={max(recs)}")
