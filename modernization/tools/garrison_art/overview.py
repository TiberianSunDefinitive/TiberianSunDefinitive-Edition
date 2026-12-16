"""overview.py: review sheets, original beside the new garrisoned art, and one colour sheet."""
import os, sys
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import proof as R
P, AC = R.P, R.AC
Z = 2
font = ImageFont.truetype('arialbd.ttf', 15)

def pair(key, rgbs=(R.RED,), orig=True):
    j = R.paint(key, rgbs[0])[1]; box = j['box']; g = AC.THEATER[j['th']]['ground']
    W, H = box[2] - box[0], box[3] - box[1]
    cs = []
    if orig:
        a, _ = P.body(j['name'], j['th'], j['frame'])
        cs.append(R.over(P.crop(a, (a.shape[1] // 2, a.shape[0] // 2), box, 0), g).resize((W * Z, H * Z), Image.NEAREST))
    for c in rgbs:
        cs.append(R.over(R.paint(key, c)[0], g).resize((W * Z, H * Z), Image.LANCZOS))
    o = Image.new('RGB', (sum(c.width for c in cs), H * Z + 22), (20, 20, 24)); x = 0
    for c in cs: o.paste(c, (x, 22)); x += c.width
    ImageDraw.Draw(o).text((6, 2), j['name'], font=font, fill=(235, 235, 235))
    return o

def flow(cells, width, out):
    cells.sort(key=lambda c: -c.height); x = y = h = 0; pos = []
    for c in cells:
        if x + c.width > width: x = 0; y += h + 8; h = 0
        pos.append((x, y)); x += c.width + 8; h = max(h, c.height)
    s = Image.new('RGB', (width, y + h), (0, 0, 0))
    for c, p in zip(cells, pos): s.paste(c, p)
    s.save(out); print(out, s.size)

keys = sorted(os.listdir(os.path.join(P.OUT, 'fitted')))
d = os.path.join(P.OUT, 'proof') + '/'
for tag, pre in (('1_city', 'CITY'), ('2_abandoned', 'ABAN'), ('3_settlement', 'CA0')):
    flow([pair(k) for k in keys if k.startswith(pre)], 2000, d + 'review_%s.png' % tag)
C = (R.RED, R.GOLD, R.BLUEH, (56, 168, 60))
flow([pair(k, C, False) for k in ('CITY01_T0', 'ABAN02_A0', 'CITY10_T0')], 2100, d + 'review_4_colours.png')
