import sys, os, math, colorsys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *

def read_wdt(path):
    names = {}
    ter = {}
    for ln in open(path):
        w = ln.split()
        if not w or w[0].startswith('#'): continue
        if w[0] == 'territory':
            ter[(w[1], int(w[2]))] = dict(lat=float(w[3]), lon=float(w[4]), rings=[])
        elif w[0] == 'ring':
            ter[(w[1], int(w[2]))]['rings'].append(np.array([float(x) for x in w[3:]]).reshape(-1, 2))
    return ter

def render(land, borders, ter, cont, W=1500, H=1000, labels=True):
    pts = np.vstack([r for (c, i), t in ter.items() if c == cont for r in t['rings']])
    la0, la1 = pts[:, 0].min() - 1, pts[:, 0].max() + 1
    lo0, lo1 = pts[:, 1].min() - 1, pts[:, 1].max() + 1
    cl = math.cos(math.radians((la0 + la1) / 2))
    s = min(W / ((lo1 - lo0) * cl), H / (la1 - la0))
    w, h = int((lo1 - lo0) * cl * s) + 1, int((la1 - la0) * s) + 1
    proj = lambda v: [((lo - lo0) * cl * s, (la1 - la) * s) for la, lo in v]
    img = Image.new('RGB', (w, h), (6, 12, 18))
    d = ImageDraw.Draw(img, 'RGBA')
    for r in land:
        if r[:, 0].max() < la0 or r[:, 0].min() > la1 or r[:, 1].max() < lo0 or r[:, 1].min() > lo1: continue
        d.polygon(proj(r), fill=(38, 46, 52))
    for r in borders:
        if r[:, 0].max() < la0 or r[:, 0].min() > la1 or r[:, 1].max() < lo0 or r[:, 1].min() > lo1: continue
        d.line(proj(r), fill=(90, 98, 106), width=1)
    for (c, i), t in sorted(ter.items()):
        if c != cont: continue
        rgb = tuple(int(255 * x) for x in colorsys.hsv_to_rgb((i * 0.137) % 1, 0.6, 0.95))
        for r in t['rings']:
            d.polygon(proj(r), fill=rgb + (90,), outline=rgb + (255,))
        x, y = proj([(t['lat'], t['lon'])])[0]
        if labels: d.text((x - 4, y - 5), str(i), fill=(255, 255, 255))
    return img

if __name__ == '__main__':
    src, out = sys.argv[1], sys.argv[2]
    lay = read_vec(lod=1)
    ter = read_wdt(src)
    for cont in ('NorthAmerica', 'Europe'):
        render(lay[0][2], lay[1][2], ter, cont).save(out + '_' + cont + '.png')
