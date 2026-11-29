"""make_demo -- builds the 'render own' cameo demo.

    python -I make_demo.py            # everything -> graphics\\_cameo_study\\render_own\\
    python -I make_demo.py HMECICON   # only the named cameos (sheet is then partial)
    python -I make_demo.py --ss 3     # faster, rougher (default supersampling 4)

Voxel subjects are rendered from the .vxl/.hva (vox_render.py) twice: mode 'plain' (hard cubes) and 'smooth' (mitigation).
Sprite subjects are composed on the same backdrop and upscaled by three non-generative filters (sprite_up.py).
Nothing in the game tree, the engine or SUN.INI is touched; output goes only to render_own\\.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, time, json
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vox_render as vr          # noqa: E402
import sprite_up as su           # noqa: E402
import backdrop as bd            # noqa: E402
import voxcore as vc             # noqa: E402  (via vox_render's sys.path)

ROOT = (_SUN_DEV.replace("/", "\\") + '\\modernization')
GFX = ROOT + r'\graphics'
OUT = GFX + r'\_cameo_study\render_own'
W, H = 256, 192
P = vr.Part

# ---------------------------------------------------------------- voxel subjects (heading in degrees, 225 = front toward lower-left)
VOX = [
    dict(cameo='HMECICON', title='Mammoth Mk II (HMEC)', parts=[P('HMEC')], side='GDI', heading=225, elev=42, fit=(0.94, 0.78), center=(0.5, 0.60)),
    dict(cameo='HOVRICON', title='Hover MLRS (HVR)', parts=[P('HVR'), P('HVRTUR', offset=(-8, 0, 0))], side='GDI', heading=225, elev=42, fit=(0.94, 0.78), center=(0.5, 0.60)),
    dict(cameo='MCVICON', title='MCV', parts=[P('MCV')], side='GDI', heading=225, elev=42, fit=(0.96, 0.80), center=(0.5, 0.60)),
    dict(cameo='ORCAICON', title='Orca fighter (ORCA)', parts=[P('ORCA')], side='GDI', heading=225, elev=36, fit=(0.92, 0.74), center=(0.48, 0.55), kind='sky', shadow=False),
    dict(cameo='STNKICON', title='Stealth Tank (STNK)', parts=[P('STNK')], side='Nod', heading=190, elev=42, fit=(0.94, 0.76), center=(0.5, 0.60)),
    dict(cameo='SUBTICON', title="Devil's Tongue (SUBTANK)", parts=[P('SUBTANK')], side='Nod', heading=225, elev=42, fit=(0.96, 0.78), center=(0.5, 0.60)),
]

# ---------------------------------------------------------------- sprite subjects
SPR = [
    dict(cameo='WEAPICON', title='GDI War Factory (GAWEAP)', path=GFX + r'\buildings\GAWEAP\GAWEAP.SHP', frame=0, side='GDI', mode='fit', fit=(0.94, 0.82), shadow_frames=None),
    dict(cameo='TMPLICON', title='Temple of Nod (NATMPL)', path=GFX + r'\buildings\NATMPL\NATMPL.SHP', frame=0, side='Nod', mode='fit', fit=(0.94, 0.86), shadow_frames=None),
    dict(cameo='E1ICON', title='Light Infantry (E1)', path=GFX + r'\infantry\E1\E1.SHP', frame=9, side='GDI', mode='x4', shadow_frames=292),
    dict(cameo='SMCHICON', title='Wolverine (SMECH)', path=GFX + r'\units\SMECH\SMECH.SHP', frame=12, side='GDI', mode='x4', shadow_frames=136),
]


def font(sz):
    for f in (r'C:\Windows\Fonts\segoeui.ttf', r'C:\Windows\Fonts\arial.ttf'):
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


def orig_cameo(name):
    p = os.path.join(GFX, 'cameos', name, name + '.SHP', 'frame_0000.png')
    return Image.open(p).convert('RGB')


def save(arr, name):
    Image.fromarray(arr).save(os.path.join(OUT, name))


# ---------------------------------------------------------------- sprite handling
def load_sprite(s):
    base = os.path.join(s['path'], 'frame_%04d' % s['frame'])
    im = np.array(Image.open(base + '.png').convert('RGBA')).astype(np.float32)
    rgb = im[..., :3].copy(); a = im[..., 3] / 255.0
    mp = base + '_mask.png'
    pal = vc.house_palette(vc.load_palette('UNITTEM.PAL'), vc.HOUSES[s['side']])
    if os.path.exists(mp):
        m = np.array(Image.open(mp).convert('L')).astype(np.float32)
        idx = np.clip(np.rint(m / 16.0) + 15, 16, 31).astype(int)
        rgb = np.where((m > 0)[..., None], pal[idx], rgb)
    # shadow frame (units/infantry): semi-transparent black, saved by the extractor
    sh = None
    if s.get('shadow_frames'):
        sp = os.path.join(s['path'], 'shadow', 'frame_%04d.png' % (s['frame'] + s['shadow_frames']))
        if os.path.exists(sp):
            sh = np.array(Image.open(sp).convert('RGBA')).astype(np.float32)[..., 3] / 255.0
    return rgb / 255.0, a.astype(np.float32), sh


def compose_sprite(s, kind, bg):
    """kind: 'sharp' | 'lanczos' | 'scale2x'. returns uint8 256x192."""
    rgb, a, sh = load_sprite(s)
    h0, w0 = a.shape
    if s['mode'] == 'fit':
        sc = min(s['fit'][0] * W / w0, s['fit'][1] * H / h0)
    else:
        sc = 4.0
    tw, th = int(round(w0 * sc)), int(round(h0 * sc))
    prem = np.concatenate([rgb * a[..., None], a[..., None]], 2).astype(np.float32)
    if kind == 'sharp':
        up = su.sharp_bilinear(prem, tw, th, 0.30)
    elif kind == 'lanczos':
        up = su.lanczos(prem, tw, th)
    elif kind == 'scale2x':
        t = su.scale2x(prem)
        if sc >= 3.99:
            t = su.scale2x(t)
        up = su.lanczos(t, tw, th) if t.shape[:2] != (th, tw) else t
    else:
        raise ValueError(kind)
    up[..., 3] = np.clip(up[..., 3], 0, 1)
    up[..., :3] = np.minimum(up[..., :3], up[..., 3:4])
    # placement: centre on x, bottom at 0.90 of height (structures) / 0.88 (units)
    bottom = int(round(0.92 * H)) if s['mode'] == 'fit' else int(round(0.90 * H))
    x0 = (W - tw) // 2; y0 = bottom - th
    canvas = bg.astype(np.float32) / 255.0
    # soft ground shadow: from the sprite's own shadow frame if present else a blurred, flattened, offset alpha
    A = np.zeros((H, W), np.float32)
    ys0, xs0 = max(0, y0), max(0, x0)
    ye, xe = min(H, y0 + th), min(W, x0 + tw)
    A[ys0:ye, xs0:xe] = up[ys0 - y0:ye - y0, xs0 - x0:xe - x0, 3]
    if sh is not None:
        shu = su.lanczos(sh[..., None].astype(np.float32), tw, th)[..., 0]
        SA = np.zeros((H, W), np.float32); SA[ys0:ye, xs0:xe] = shu[ys0 - y0:ye - y0, xs0 - x0:xe - x0]
        SA = vr.blur(SA, 2.0) * 1.0
    else:
        flat = np.zeros_like(A)
        foot = np.zeros_like(A)
        rows = max(1, int(th * 0.22))
        foot[max(0, bottom - rows):bottom] = A[max(0, bottom - rows):bottom]
        foot = np.roll(foot, int(0.05 * W), 1)
        SA = vr.blur(foot, 0.035 * W) * 0.9
        SA = np.clip(SA, 0, 1)
    canvas = canvas * (1 - 0.55 * np.clip(SA, 0, 1))[..., None]
    sub = np.zeros((H, W, 4), np.float32); sub[ys0:ye, xs0:xe] = up[ys0 - y0:ye - y0, xs0 - x0:xe - x0]
    out = sub[..., :3] + canvas * (1 - sub[..., 3:4])
    return np.clip(out * 255 + 0.5, 0, 255).astype(np.uint8)


# ---------------------------------------------------------------- sheet
COLS = 5


def cell(canvas, x, y, img, label, sub=None, f=None):
    canvas.paste(img, (x, y + 20))
    d = ImageDraw.Draw(canvas)
    d.text((x, y), label, fill=(235, 235, 235), font=f)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    ss = 4
    if '--ss' in sys.argv:
        ss = int(sys.argv[sys.argv.index('--ss') + 1]); args = [a for a in args if a != str(ss)]
    os.makedirs(OUT, exist_ok=True)
    f = font(14); fb = font(17)
    rows = []            # list of (title, note, [(label, PIL image)])
    timing = {}
    for sub in VOX:
        if args and sub['cameo'] not in args:
            continue
        bg, hz = bd.make(W, H, sub.get('kind', 'studio'))
        res = {}
        for mode in ('plain', 'smooth'):
            t = time.time()
            img, info = vr.render(sub['parts'], sub['side'], sub['heading'], sub['elev'], mode, (W, H), ss,
                                  sub['fit'][0], sub['fit'][1], sub['center'], bg, hz, 0.0,
                                  ground_shadow=sub.get('shadow', True))
            res[mode] = img; timing[sub['cameo'] + ':' + mode] = time.time() - t
        save(res['smooth'], sub['cameo'] + '.png')
        save(res['plain'], sub['cameo'] + '_plain.png')
        o = orig_cameo(sub['cameo'])
        zc = np.concatenate([np.kron(res['plain'][48:144, 64:128], np.ones((2, 2, 1), np.uint8)),
                             np.kron(res['smooth'][48:144, 128:192], np.ones((2, 2, 1), np.uint8))], 1)
        small = Image.fromarray(zc)
        rows.append((sub['title'] + '   [voxel render, %d voxels, %.1f px per voxel at 256 wide]' % (info['voxels'], info['vox_px_final']),
                     [('original 64x48 (1x)', o), ('original 4x nearest (HUD today)', o.resize((W, H), Image.NEAREST)),
                      ('new: plain hard cubes', Image.fromarray(res['plain'])), ('new: smoothed = %s.png' % sub['cameo'], Image.fromarray(res['smooth'])),
                      ('zoom 2x: plain | smoothed', small)]))
        print(sub['cameo'], 'done', {k: round(v, 1) for k, v in timing.items() if k.startswith(sub['cameo'])}, flush=True)
    for s in SPR:
        if args and s['cameo'] not in args:
            continue
        bg, hz = bd.make(W, H, 'studio')
        t = time.time()
        outs = {k: compose_sprite(s, k, bg) for k in ('sharp', 'lanczos', 'scale2x')}
        timing[s['cameo']] = time.time() - t
        # the shipped file for sprite subjects: sharp-bilinear (keeps pixel-art crispness, no ringing)
        save(outs['sharp'], s['cameo'] + '.png')
        for k in outs:
            save(outs[k], '%s_%s.png' % (s['cameo'], k))
        o = orig_cameo(s['cameo'])
        base = Image.open(os.path.join(s['path'], 'frame_%04d.png' % s['frame'])).convert('RGBA')
        note = {'fit': 'fit-to-frame scale', 'x4': 'exactly 4x'}[s['mode']]
        rows.append((s['title'] + '   [game sprite %dx%d px, %s; no voxel model exists]' % (base.width, base.height, note),
                     [('original 64x48 (1x)', o), ('original 4x nearest (HUD today)', o.resize((W, H), Image.NEAREST)),
                      ('sharp-bilinear (shipped)', Image.fromarray(outs['sharp'])),
                      ('Lanczos3', Image.fromarray(outs['lanczos'])),
                      ('Scale2x (pixel-art)', Image.fromarray(outs['scale2x']))]))
        print(s['cameo'], 'done', round(timing[s['cameo']], 2), flush=True)
    # ---- sheet
    gap = 10; left = 12; rh = H + 20 + 14
    head = 74
    sheet = Image.new('RGB', (left + COLS * (W + gap), head + sum(rh + 28 for _ in rows) + 10), (22, 24, 28))
    d = ImageDraw.Draw(sheet)
    d.text((left, 8), 'Render-own cameo demo: 64x48 originals vs 256x192 new versions', fill=(255, 255, 255), font=fb)
    d.text((left, 32), 'Top block: voxel units rendered from their .vxl/.hva (real new detail is limited to what the model has). '
                        'Bottom block: sprite-only subjects (framing consistency only, no new detail).', fill=(200, 200, 200), font=f)
    d.text((left, 52), 'Same-size cells: original 1x is shown at its real 64x48 size, centred on a 256x192 cell.', fill=(160, 160, 160), font=f)
    y = head
    for title, cells in rows:
        d.text((left, y), title, fill=(255, 215, 90), font=f)
        for i, (lab, im) in enumerate(cells):
            x = left + i * (W + gap)
            if im.size == (64, 48):
                tile = Image.new('RGB', (W, H), (40, 42, 48)); tile.paste(im, ((W - 64) // 2, (H - 48) // 2)); im = tile
            sheet.paste(im, (x, y + 20 + 20))
            d.text((x, y + 20), lab, fill=(215, 215, 215), font=f)
        y += rh + 28
    sheet.save(os.path.join(OUT, 'render_own_demo.png'))
    json.dump(timing, open(os.path.join(OUT, 'timing.json'), 'w'), indent=1)
    print('sheet', sheet.size)


if __name__ == '__main__':
    main()
