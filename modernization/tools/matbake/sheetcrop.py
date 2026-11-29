"""Review helper: crop a region of a review sheet (or stack several) into a small PNG for viewing.
usage: python sheetcrop.py out.png maxw sheet1[::x0,y0,x1,y1] [sheet2[::box] ...]   (stacked vertically)
"""
import sys
from PIL import Image

out, maxw = sys.argv[1], int(sys.argv[2])
ims = []
for spec in sys.argv[3:]:
    path, _, box = spec.partition("::")
    im = Image.open(path).convert("RGB")
    if box:
        im = im.crop(tuple(int(v) for v in box.split(",")))
    if im.width > maxw:
        im = im.resize((maxw, max(1, im.height * maxw // im.width)), Image.Resampling.LANCZOS)
    ims.append(im)
W = max(i.width for i in ims)
H = sum(i.height for i in ims)
sheet = Image.new("RGB", (W, H), (0, 0, 0))
y = 0
for i in ims:
    sheet.paste(i, (0, y))
    y += i.height
sheet.save(out)
print(out, sheet.size, [Image.open(s.partition('::')[0]).size for s in sys.argv[3:]])
