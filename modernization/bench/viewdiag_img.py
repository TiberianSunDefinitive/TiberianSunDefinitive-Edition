"""Converts a VIEWDIAG BMP to PNG, optionally cropped: viewdiag_img.py in.bmp out.png [x y w h [scale]]."""
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
if len(sys.argv) >= 7:
    x, y, w, h = map(int, sys.argv[3:7])
    im = im.crop((x, y, x + w, y + h))
if len(sys.argv) >= 8:
    s = float(sys.argv[7])
    im = im.resize((int(im.width * s), int(im.height * s)), Image.LANCZOS)
im.save(sys.argv[2])
print(im.size)
