"""make_full_set -- builds the 97-cameo set (256x192) into graphics\\_cameo_study\\render_own\\full_set\\.

    py -3 -I make_full_set.py cand [CAMEO ...]    build candidates (voxel render / sprite composition / original-on-new-backdrop) into _cand\\
    py -3 -I make_full_set.py final               pick per choices.json, write <SHPNAME>.png, proof sheets, backdrops.png
    py -3 -I make_full_set.py view <name> CAMEO.. contact sheet of the candidates for choosing / checking

choices.json (next to this file) maps cameo -> method ('vox' | 'spr' | 'alt') and grade notes (see README generation in finalize()).
Nothing outside render_own\\full_set\\ and this folder is written; no engine, game data or SUN.INI is touched.
"""
import os, sys, json, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import cameolib as cl, specs, voxset as vs, sprset, themes
import fullset_vox as fv, fullset_spr as fs

OUT = cl.OUT
CAND = os.path.join(OUT, '_cand')
HERE = os.path.dirname(os.path.abspath(__file__))
CHOICES = os.path.join(HERE, 'choices.json')
W, H = 256, 192


def font(sz):
    for f in (r'C:\Windows\Fonts\segoeui.ttf', r'C:\Windows\Fonts\arial.ttf'):
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


def cand_path(cam, m):
    return os.path.join(CAND, '%s_%s.png' % (cam, m))


def build_cand(cam, ss=None):
    os.makedirs(CAND, exist_ok=True)
    info = {}
    if cam in vs.VOXCAMEOS:
        img, i = fv.render_vox(cam, **({'ss': ss} if ss else {}))
        Image.fromarray(img).save(cand_path(cam, 'vox')); info['vox'] = i['pose']
    sp = sprset.spec(cam)
    if sp is not None:
        try:
            img, i = fs.build_sprite(cam, sp)
            Image.fromarray(img).save(cand_path(cam, 'spr')); info['spr'] = {k: (v if not isinstance(v, tuple) else list(v)) for k, v in i.items()}
        except Exception as e:  # keep going, report
            print('  spr failed', cam, repr(e)); info['spr_error'] = repr(e)
    if cam == 'SBAGICON':
        img, i = fs.build_sbag(cam)
        Image.fromarray(img).save(cand_path(cam, 'proc')); info['proc'] = i
    img, i = fs.build_alt(cam)
    Image.fromarray(img).save(cand_path(cam, 'alt')); info['alt'] = i
    return info


def load_choices():
    return json.load(open(CHOICES)) if os.path.exists(CHOICES) else {}


def contact(cams, methods=('orig', 'vox', 'spr', 'alt'), scale=1, cols=2):
    cw = W * scale
    tiles = []
    for c in cams:
        row = []
        for m in methods:
            if m == 'orig':
                im = cl.orig_cameo(c).resize((W, H), Image.NEAREST)
            else:
                p = cand_path(c, m)
                if not os.path.exists(p):
                    continue
                im = Image.open(p).convert('RGB')
            if scale != 1:
                im = im.resize((cw, H * scale), Image.LANCZOS)
            d = ImageDraw.Draw(im); d.text((3, 2), '%s %s' % (c[:-4], m), fill=(255, 255, 0))
            row.append(im)
        if row:
            tiles.append(row)
    n = max(len(r) for r in tiles)
    sh = Image.new('RGB', (n * cw, len(tiles) * H * scale), (10, 10, 10))
    for ri, r in enumerate(tiles):
        for ci, im in enumerate(r):
            sh.paste(im, (ci * cw, ri * H * scale))
    return sh


def main():
    a = sys.argv[1:]
    cmd = a[0] if a else 'cand'
    if cmd == 'cand':
        cams = a[1:] or cl.CAMEOS
        infos = {}
        pj = os.path.join(CAND, 'info.json')
        if os.path.exists(pj):
            infos = json.load(open(pj))
        for c in cams:
            t = time.time(); infos[c] = build_cand(c)
            print(c, round(time.time() - t, 1), flush=True)
        os.makedirs(CAND, exist_ok=True)
        json.dump(infos, open(pj, 'w'), indent=1, default=lambda o: float(o) if isinstance(o, (np.floating,)) else str(o))
    elif cmd == 'view':
        name = a[1]; cams = a[2:]
        contact(cams).save(name)
    elif cmd == 'final':
        import finalize
        finalize.run()


if __name__ == '__main__':
    main()
