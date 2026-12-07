"""install_hd_cameo -- put one accepted HD cameo picture where the v2 HUD looks for it.

    py -I install_hd_cameo.py ORCAICON C:/.../pilot_full/ORCAICON/attempt2.png

By default (--scale omitted), the image is centre-cropped cleanly to 4:3 without shrinking,
clamped proportionally only if it exceeds 2048 x 1536, and written as a lossless 24-bit RGB PNG
at <Cameos folder>/<NAME>.PNG. When --scale N is passed, it is resampled to 64*N x 48*N with
Lanczos. The source is never touched. Each install is recorded in <Cameos folder>/manifest.json
(source, date, attempt). The folder defaults to C:/Westwood/SUN/Cameos, beside Game.exe.

Options: --attempt N (read from an 'attemptN' name when omitted), --scale N (optional explicit
multiple of 64 x 48; default preserves source 4:3 up to 2048 x 1536), --folder DIR, --note TEXT.
Standard library plus Pillow."""
import argparse
import datetime
import json
import os
import re
import sys

from PIL import Image

DEFAULT_FOLDER = 'C:/Westwood/SUN/Cameos'
BASE_W, BASE_H = 64, 48
MAX_W, MAX_H = 2048, 1536


def fit_to_frame(im, width, height):
    """Centre-crop to the frame's aspect, then resample to width x height."""
    sw, sh = im.size
    if sw * height > sh * width:
        cw = round(sh * width / height)
        left = (sw - cw) // 2
        box = (left, 0, left + cw, sh)
    else:
        ch = round(sw * height / width)
        top = (sh - ch) // 2
        box = (0, top, sw, top + ch)
    return im.resize((width, height), Image.Resampling.LANCZOS, box=box)


def crop_to_4_3(im, max_w=MAX_W, max_h=MAX_H):
    """Centre-crop to exact 4:3 preserving native pixels, clamping only above max_w x max_h."""
    sw, sh = im.size
    k = min(sw // 4, sh // 3)
    if k < 1:
        return fit_to_frame(im, BASE_W, BASE_H)
    cw, ch = 4 * k, 3 * k
    left = (sw - cw) // 2
    top = (sh - ch) // 2
    cropped = im.crop((left, top, left + cw, top + ch))
    if cw > max_w or ch > max_h:
        return cropped.resize((max_w, max_h), Image.Resampling.LANCZOS)
    return cropped


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('name', help='cameo shape base name, e.g. ORCAICON')
    ap.add_argument('source', help='source image (left untouched)')
    ap.add_argument('--attempt', help='attempt label for the manifest (default: from the path)')
    ap.add_argument('--scale', type=int, default=None, help='optional whole multiple of 64 x 48 (omit to preserve source 4:3 up to 2048 x 1536)')
    ap.add_argument('--folder', default=DEFAULT_FOLDER)
    ap.add_argument('--note', default='')
    a = ap.parse_args()

    name = a.name.upper()
    if not re.fullmatch(r'[A-Z0-9_]{1,16}', name):
        sys.exit('bad cameo name: ' + a.name)
    if a.scale is not None and not 1 <= a.scale <= 32:
        sys.exit('--scale must be 1 to 32')
    if not os.path.isfile(a.source):
        sys.exit('no such source: ' + a.source)

    src = os.path.abspath(a.source)
    attempt = a.attempt
    if attempt is None:
        found = re.search(r'attempt(\d+)', src, re.I)
        attempt = found.group(1) if found else ''

    im = Image.open(src)
    src_size = list(im.size)
    if im.mode in ('RGBA', 'LA', 'P'):
        im = im.convert('RGBA')
        flat = Image.new('RGB', im.size, (0, 0, 0))
        flat.paste(im, mask=im.getchannel('A'))
        im = flat
    else:
        im = im.convert('RGB')
    out = fit_to_frame(im, BASE_W * a.scale, BASE_H * a.scale) if a.scale is not None else crop_to_4_3(im)

    os.makedirs(a.folder, exist_ok=True)
    target = os.path.join(a.folder, name + '.PNG')
    out.save(target, optimize=True)

    manifest_path = os.path.join(a.folder, 'manifest.json')
    manifest = {}
    if os.path.isfile(manifest_path):
        with open(manifest_path, encoding='utf-8') as f:
            manifest = json.load(f)
    manifest[name] = {
        'source': src.replace('\\', '/'),
        'source_size': src_size,
        'attempt': attempt,
        'installed': datetime.datetime.now().isoformat(timespec='seconds'),
        'size': list(out.size),
        'note': a.note,
    }
    with open(manifest_path, 'w', encoding='utf-8') as f:
        json.dump(dict(sorted(manifest.items())), f, indent=2)
        f.write('\n')
    print('%s: %s (%dx%d) attempt %s -> %s (%dx%d)' % (name, src, im.width, im.height, attempt or '?', target, out.width, out.height))


if __name__ == '__main__':
    main()
