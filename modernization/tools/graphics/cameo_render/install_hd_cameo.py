"""install_hd_cameo -- put one accepted HD cameo picture where the v2 HUD looks for it.

    py -I install_hd_cameo.py ORCAICON C:/.../pilot_full/ORCAICON/attempt2.png

The image is fitted to the cameo's 4:3 frame without distortion (a centre crop when the aspect
differs), resampled to 256 x 192 with Lanczos, and written as <Cameos folder>/<NAME>.PNG. The
source is never touched. Each install is recorded in <Cameos folder>/manifest.json (source, date,
attempt). The folder defaults to C:/Westwood/SUN/Cameos, beside Game.exe.

Options: --attempt N (read from an 'attemptN' name when omitted), --scale N (whole multiple of
64 x 48; default 4), --folder DIR, --note TEXT. Standard library plus Pillow."""
import argparse
import datetime
import json
import os
import re
import sys

from PIL import Image

DEFAULT_FOLDER = 'C:/Westwood/SUN/Cameos'
BASE_W, BASE_H = 64, 48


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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('name', help='cameo shape base name, e.g. ORCAICON')
    ap.add_argument('source', help='source image (left untouched)')
    ap.add_argument('--attempt', help='attempt label for the manifest (default: from the path)')
    ap.add_argument('--scale', type=int, default=4, help='whole multiple of 64 x 48 (default 4 = 256 x 192)')
    ap.add_argument('--folder', default=DEFAULT_FOLDER)
    ap.add_argument('--note', default='')
    a = ap.parse_args()

    name = a.name.upper()
    if not re.fullmatch(r'[A-Z0-9_]{1,16}', name):
        sys.exit('bad cameo name: ' + a.name)
    if not 1 <= a.scale <= 8:
        sys.exit('--scale must be 1 to 8')
    if not os.path.isfile(a.source):
        sys.exit('no such source: ' + a.source)

    src = os.path.abspath(a.source)
    attempt = a.attempt
    if attempt is None:
        found = re.search(r'attempt(\d+)', src, re.I)
        attempt = found.group(1) if found else ''

    im = Image.open(src)
    if im.mode in ('RGBA', 'LA', 'P'):
        im = im.convert('RGBA')
        flat = Image.new('RGB', im.size, (0, 0, 0))
        flat.paste(im, mask=im.getchannel('A'))
        im = flat
    else:
        im = im.convert('RGB')
    out = fit_to_frame(im, BASE_W * a.scale, BASE_H * a.scale)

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
        'source_size': list(Image.open(src).size),
        'attempt': attempt,
        'installed': datetime.datetime.now().isoformat(timespec='seconds'),
        'size': list(out.size),
        'note': a.note,
    }
    with open(manifest_path, 'w', encoding='utf-8') as f:
        json.dump(dict(sorted(manifest.items())), f, indent=2)
        f.write('\n')
    print('%s: %s (%dx%d) attempt %s -> %s' % (name, src, im.width, im.height, attempt or '?', target))


if __name__ == '__main__':
    main()
