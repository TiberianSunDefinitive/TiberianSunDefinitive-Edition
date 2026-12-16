"""Side-by-side sheet of game shots for lane halfcliff-3200: full cliff against half cliff.

Run:  py -I sheet.py <out.png> <caption>=<left shot>,<right shot> [<caption>=<left>,<right> ...]

Each row is two shots of the same view size (the interface strip on the right and at the bottom is cut off:
the world view is the left 1700/1920 and the top 1032/1080 of a frame). Left column FULL (stock cliff set),
right column HALF (derived set). Shots are pasted at their own pixel size, not rescaled.
"""
import sys
from PIL import Image, ImageDraw


def world(path):
    im = Image.open(path).convert('RGB')
    w, h = im.size
    return im.crop((0, 0, int(w * 1700 / 1920), int(h * 1032 / 1080)))


def main():
    out = sys.argv[1]
    rows = []
    for arg in sys.argv[2:]:
        cap, files = arg.split('=', 1)
        a, b = files.split(',')
        rows.append((cap, world(a), world(b)))
    bar = 28
    W = max(r[1].size[0] + r[2].size[0] for r in rows) + 12
    H = sum(max(r[1].size[1], r[2].size[1]) + bar for r in rows)
    sheet = Image.new('RGB', (W, H), (24, 24, 24))
    d = ImageDraw.Draw(sheet)
    y = 0
    for cap, a, b in rows:
        d.text((8, y + 8), 'FULL (stock cliff set, 4 levels)   |   ' + cap, fill=(255, 255, 255))
        d.text((a.size[0] + 20, y + 8), 'HALF (derived set, 2 levels)   |   ' + cap, fill=(255, 255, 255))
        sheet.paste(a, (0, y + bar))
        sheet.paste(b, (a.size[0] + 12, y + bar))
        y += max(a.size[1], b.size[1]) + bar
    sheet.save(out)
    print('wrote', out, sheet.size)
    return 0


if __name__ == '__main__':
    sys.exit(main())
