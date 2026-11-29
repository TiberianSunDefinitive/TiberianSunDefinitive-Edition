"""hd_proof_sheet -- build pilot_api/proof_sheet.png: per subject the original cameo, the references actually sent,
the backdrop and the chosen result (or a FAILED cell when no acceptable image exists). Chosen results come from
pilot_api/chosen.json ({"CAM": "CAM/attemptN.png"}); a subject missing from it is shown as FAILED.
Standard library plus Pillow. No API calls."""
import os, sys, json
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hd_api_run as H

TW, TH = 256, 192
MAXREF = 4
cols = 1 + MAXREF + 1 + 1
LBL = 150
sheet = Image.new('RGB', (LBL + cols * TW, 28 + len(H.ORDER) * TH), (24, 24, 28))
d = ImageDraw.Draw(sheet)
heads = ['subject', 'Image 1 original', 'ref a', 'ref b', 'ref c', 'ref d', 'backdrop', 'chosen result']
d.text((4, 8), heads[0], fill=(220, 220, 220))
for i, h in enumerate(heads[1:]):
    d.text((LBL + i * TW + 4, 8), h, fill=(220, 220, 220))
chosen = {}
cp = os.path.join(H.OUT, 'chosen.json')
if os.path.exists(cp):
    chosen = json.load(open(cp))


def put(im, col, row):
    im = im.convert('RGB')
    im.thumbnail((TW - 4, TH - 4))
    sheet.paste(im, (LBL + col * TW + 2 + (TW - 4 - im.width) // 2, 28 + row * TH + 2 + (TH - 4 - im.height) // 2))


for r, cam in enumerate(H.ORDER):
    y = 28 + r * TH
    d.text((4, y + 6), cam, fill=(255, 255, 255))
    d.text((4, y + 22), H.SUBJECTS[cam]['label'][:22], fill=(190, 190, 190))
    files = H.build_inputs(cam)
    put(Image.open(files[0][0]), 0, r)
    for k, (p, _) in enumerate(files[1:-1][:MAXREF]):
        put(Image.open(p), 1 + k, r)
    put(Image.open(files[-1][0]), 1 + MAXREF, r)
    c = chosen.get(cam)
    x = LBL + (2 + MAXREF) * TW
    if c and os.path.exists(os.path.join(H.OUT, c)):
        put(Image.open(os.path.join(H.OUT, c)), 2 + MAXREF, r)
    else:
        d.rectangle([x + 2, y + 2, x + TW - 3, y + TH - 3], outline=(170, 50, 50), width=2)
        d.text((x + 10, y + 70), 'FAILED: no image', fill=(235, 90, 90))
        d.text((x + 10, y + 88), 'API HTTP 402 (credits)', fill=(235, 90, 90))
out = os.path.join(H.OUT, 'proof_sheet.png')
sheet.save(out)
print('wrote', out, sheet.size)
