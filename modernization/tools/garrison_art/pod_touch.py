"""pod_touch.py: hand corrections of the approved pod pictures (wave 3800, owner-3): trial/<KEY>_pod -> trial/<KEY>_pod_final.

CA0003_T0: house colour runs unbroken along the top tube.
"""
import os, shutil, sys
import numpy as np, cv2
from PIL import Image, ImageDraw
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/trial/'


def load(k):
    d = G + k + '_pod/'; return np.asarray(Image.open(d + 'master4x.png').convert('RGBA')).copy(), np.asarray(Image.open(d + 'accent4x.png').convert('L')).copy()


def save(k, m, a):
    o = G + k + '_pod_final/'; os.makedirs(o, exist_ok=True); Image.fromarray(m).save(o + 'master4x.png'); Image.fromarray(a).save(o + 'accent4x.png'); shutil.copy(G + k + '_pod/fit.json', o)


def poly(sh, pts, org):
    im = Image.new('L', (sh[1], sh[0])); ImageDraw.Draw(im).polygon([(org[0] + x / 3, org[1] + y / 3) for x, y in pts], fill=255); return np.asarray(im) > 0


def ca03():
    m, a = load('CA0003_T0'); org = (159, 30); sh = a.shape
    a[:int(org[1] + 135 / 3)] = 0
    e = [(76, 119), (235, 10), (768, 10), (939, 119)]; w = 15
    t = poly(sh, e + [(x, y + w) for x, y in e[::-1]], org) & (m[..., 3] > 0)
    a[t] = 255; save('CA0003_T0', m, a)


ca03(); R = []
for k in ('CA0003_T0',):
    for s in ('_pod', '_pod_final'):
        d = G + k + s; M = np.asarray(Image.open(d + '/master4x.png').convert('RGBA'), np.float32); A = np.asarray(Image.open(d + '/accent4x.png').convert('L'), np.float32)[..., None] / 255
        c = M[..., :3] * (1 - A) + A * M[..., :3].mean(-1, keepdims=True) / 200 * np.array([228, 172, 44.]); al = M[..., 3:] / 255; i = Image.fromarray((c * al + np.array([70, 84, 52.]) * (1 - al)).clip(0, 255).astype(np.uint8))
        bb = Image.fromarray(M.astype(np.uint8)).getbbox(); R.append(i.crop(bb).resize(((bb[2] - bb[0]) * 3, (bb[3] - bb[1]) * 3), Image.LANCZOS))
s = Image.new('RGB', (R[0].width * 2 + 6, R[0].height)); s.paste(R[0], (0, 0)); s.paste(R[1], (R[0].width + 6, 0)); s.save(sys.argv[1])
