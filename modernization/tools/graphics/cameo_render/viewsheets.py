"""viewsheets -- build contact sheets of candidates for review (writes into a scratch folder given as argv[1])."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
import cameolib as cl, voxset as vs, sprset
import make_full_set as m

def sheet(cams, methods, path, cols, scale=2 / 3):
    ims = [m.contact([c], methods) for c in cams]
    w = ims[0].width; h = ims[0].height
    rows = (len(ims) + cols - 1) // cols
    sh = Image.new('RGB', (w * cols, h * rows))
    for i, im in enumerate(ims):
        sh.paste(im, ((i % cols) * w, (i // cols) * h))
    sh = sh.resize((int(sh.width * scale), int(sh.height * scale)), Image.LANCZOS); sh.save(path)

if __name__ == '__main__':
    d = sys.argv[1]; kind = sys.argv[2]
    vox = [c for c in cl.CAMEOS if c in vs.VOXCAMEOS]
    spr = [c for c in cl.CAMEOS if c not in vs.VOXCAMEOS and sprset.spec(c)]
    alt = [c for c in cl.CAMEOS if c not in vs.VOXCAMEOS and not sprset.spec(c)]
    if kind == 'vox':
        for i in range(0, len(vox), 6): sheet(vox[i:i + 6], ('orig', 'vox'), d + '/cv_%d.png' % (i // 6), 2)
    if kind == 'spr':
        for i in range(0, len(spr), 8): sheet(spr[i:i + 8], ('orig', 'spr', 'alt'), d + '/cs_%d.png' % (i // 8), 2, 0.5)
    if kind == 'alt':
        for i in range(0, len(alt), 6): sheet(alt[i:i + 6], ('orig', 'alt'), d + '/ca_%d.png' % (i // 6), 2)
