"""Picture 07 of lane lat-1306: the mask edge flags (tools/latgen/edge_report.py sheet) and what the flagged edge
of alphlat06 looks like in frames the lane already took through run_isolated.ps1 (no new run).
Run: py -I pic07.py <edge sheet.png> <out.png>"""
import sys
from PIL import Image, ImageDraw

R = 'C:/Westwood/_scratch_lat1306/results/'
CROPS = [
    ('p_tact2_off_shots/VIEWDIAG_0.BMP', (1250, 130, 1380, 180),
     'Game frame, lane build, lat_tactical test map, Blend ground tiles off: bottom row of the generated sand patch. The two thin grass lines are the upper right (north) edge of the two case 6 cells (alphlat06).'),
    ('p_tact2_shots/VIEWDIAG_0.BMP', (1250, 130, 1380, 180),
     'The same place with Blend ground tiles on: the same two lines (the blend does not touch the generated set).'),
    ('p_terr_shots/VIEWDIAG_0.BMP', (700, 196, 860, 246),
     'Game frame, lat_terrace test map, stock sand with a ring of the generated set: three case 6 cells, three lines.'),
]
S = 8
sheet = Image.open(sys.argv[1]).convert('RGB')
crops = []
for name, box, text in CROPS:
    im = Image.open(R + name).convert('RGB').crop(box)
    crops.append((im.resize((im.width * S, im.height * S), Image.NEAREST), text))
W = max([sheet.width] + [c.width + 32 for c, _ in crops])
H = sheet.height + 40 + sum(c.height + 40 for c, _ in crops) + 76
out = Image.new('RGB', (W, H), (38, 38, 38))
out.paste(sheet, (0, 0))
d = ImageDraw.Draw(out)
y = sheet.height + 8
d.text((12, y), 'In the game (frames the lane took earlier, enlarged 8 times without smoothing; each grey dot sits beside the top corner of a cell):', fill=(255, 255, 255))
y += 28
for im, text in crops:
    d.text((12, y), text, fill=(255, 220, 120))
    out.paste(im, (16, y + 18))
    y += im.height + 40
d.text((12, y), 'The test maps hold cases 0, 1, 2, 3, 4, 6, 8, 9, 11, 12 and 14 only: alphlat05, 07, 10, 13 and 15 have not been drawn by the game yet (the sheet above is made from the stock tiles).', fill=(200, 200, 200))
d.text((12, y + 18), 'The grey dot: the stock sand tile SANDY01 carries a one-pixel extra image (grey, at 21,0: one pixel left of the top row of the diamond). Stock sand shows it on the cells that draw that variant;', fill=(200, 200, 200))
d.text((12, y + 34), 'every generated tile is a copy of that tile file, so every cell of the generated set shows it.', fill=(200, 200, 200))
out.save(sys.argv[2])
print(out.size)
