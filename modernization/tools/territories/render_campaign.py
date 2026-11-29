"""Renders every stage of CAMPAIGNMAP.TXT over the EARTHVEC land mask: contact sheets under evidence/territories."""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *

def render_stage(land, borders, st, W=900, H=600, title='', focus=None):
    pts = np.vstack([v for k, v in st['rings'] if focus is None or k[0] == focus])
    la0, la1 = pts[:, 0].min(), pts[:, 0].max()
    lo0, lo1 = pts[:, 1].min(), pts[:, 1].max()
    pad = 1.0
    la0 -= pad; la1 += pad; lo0 -= pad; lo1 += pad
    cl = math.cos(math.radians((la0 + la1) / 2))
    wdeg = (lo1 - lo0) * cl; hdeg = la1 - la0
    s = min(W / wdeg, H / hdeg)
    w, h = int(wdeg * s) + 1, int(hdeg * s) + 1
    proj = lambda v: [((lo - lo0) * cl * s, (la1 - la) * s) for la, lo in v]
    img = Image.new('RGB', (w, h), (6, 12, 18))
    d = ImageDraw.Draw(img, 'RGBA')
    for r in land:
        if r[:, 0].max() < la0 or r[:, 0].min() > la1 or r[:, 1].max() < lo0 or r[:, 1].min() > lo1:
            continue
        d.polygon(proj(r), fill=(38, 46, 52))
    for r in borders:
        if r[:, 0].max() < la0 or r[:, 0].min() > la1 or r[:, 1].max() < lo0 or r[:, 1].min() > lo1:
            continue
        d.line(proj(r), fill=(90, 98, 106), width=1)
    cols = {'G': (232, 163, 61), 'N': (224, 64, 58), 'T': (80, 220, 90)}
    for lay in 'NGT':
        for k, v in st['rings']:
            if k[0] == lay:
                p = proj(v)
                d.polygon(p, fill=cols[lay] + (90,), outline=cols[lay] + (255,))
    for key, la, lo, lead in st['targets']:
        x, y = proj([(la, lo)])[0]
        d.ellipse([x - 4, y - 4, x + 4, y + 4], outline=(255, 255, 255))
        d.text((x + 6, y - 6), '%d>%s' % (key, lead), fill=(255, 255, 255))
    d.text((4, 4), title, fill=(255, 255, 255))
    return img

if __name__ == '__main__':
    out = sys.argv[1]
    src = sys.argv[2]
    only = sys.argv[3:]
    lay = read_vec(lod=1)
    land = lay[0][2]; borders = lay[1][2]
    st = read_campaign(src)
    os.makedirs(out, exist_ok=True)
    for label in (only or sorted(st)):
        img = render_stage(land, borders, st[label], title=label)
        img.save(os.path.join(out, label + '.png'))
