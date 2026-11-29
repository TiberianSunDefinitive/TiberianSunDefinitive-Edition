#!/usr/bin/env python3
"""
Builds Shell\\EARTHMAP.PNG, the Earth map behind the v2 campaign mission-selection screen.

The picture is an equirectangular (plate carree) map, 8192 x 4096, longitude -180..180 left to
right and latitude 90..-90 top to bottom. It is NOT a colour picture: it is a two-channel
grey+alpha PNG that the engine colours at run time (code/shellmapsel.cpp), so the side's
theme decides the tint and only 2 bytes per texel are held in memory.

    grey  (channel 0) = land coverage, 0 sea .. 255 land, anti-aliased at the coast
    alpha (channel 1) = line ink: 255 coastline, ~110 country borders, ~40/24 offshore
                        depth-style contour rings (purely decorative, 'readout' look)

The graticule is not baked in; the screen draws it as vectors so it stays sharp at any zoom.

Data (all offline, from pip):
  * global-land-mask  - 1 km GLOBE-derived land mask (43200 x 21600)
  * geopandas==0.14.4 - only its bundled Natural Earth 110m 'naturalearth_lowres' shapefile,
                        read with pyshp (geopandas itself is never imported)

Usage:  python make_earth_map.py [output.png] [--preview preview.png]
Requires: numpy, pillow, scipy, pyshp, global-land-mask (installed on demand).
"""

import glob
import io
import os
import subprocess
import sys
import tempfile
import zipfile

WIDTH = 8192
HEIGHT = 4096
SUPER = 2                       # Coast and borders are found at twice the size, then reduced.


def need(module, package):
    try:
        return __import__(module)
    except ImportError:
        subprocess.check_call([sys.executable, '-m', 'pip', 'install', '-q', package])
        return __import__(module)


np = need('numpy', 'numpy')
PIL = need('PIL', 'pillow')
from PIL import Image, ImageDraw  # noqa: E402
need('scipy', 'scipy')
from scipy import ndimage  # noqa: E402
shapefile = need('shapefile', 'pyshp')
glm = need('global_land_mask', 'global-land-mask')


def land_mask():
    path = os.path.join(os.path.dirname(glm.__file__), 'globe_combined_mask_compressed.npz')
    data = np.load(path)
    # The package's mask is True over water (its is_land() is the negation), so flip it.
    return ~data['mask']       # (21600, 43200) bool land, row 0 = 90N, column 0 = 180W


def natural_earth_reader():
    """Fetches geopandas 0.14.4's wheel (no install) and opens its Natural Earth shapefile."""
    work = tempfile.mkdtemp(prefix='ne110_')
    subprocess.check_call([sys.executable, '-m', 'pip', 'download', '-q', '--no-deps',
                           'geopandas==0.14.4', '-d', work])
    wheel = zipfile.ZipFile(glob.glob(os.path.join(work, '*.whl'))[0])
    files = {}
    for name in wheel.namelist():
        if 'datasets/naturalearth_lowres/naturalearth_lowres.' in name:
            files[name.rsplit('.', 1)[1]] = io.BytesIO(wheel.read(name))
    return shapefile.Reader(shp=files['shp'], shx=files['shx'], dbf=files['dbf'])


def to_px(lon, lat, w, h):
    return ((lon + 180.0) / 360.0 * w, (90.0 - lat) / 180.0 * h)


def reduce(binary, factor):
    """Area-average a 0/1 array down by an integer-ish factor to the final size."""
    img = Image.fromarray((binary.astype(np.uint8) * 255))
    return np.asarray(img.resize((WIDTH, HEIGHT), Image.BOX), dtype=np.float32) / 255.0


def main():
    out = 'EARTHMAP.PNG'
    preview = None
    args = sys.argv[1:]
    if '--preview' in args:
        i = args.index('--preview')
        preview = args[i + 1]
        del args[i:i + 2]
    if args:
        out = args[0]

    print('land mask...')
    mask = land_mask()

    # Land coverage at the final size, anti-aliased by area averaging (43200 -> 8192).
    coverage = reduce(mask, mask.shape[1] / WIDTH)

    # The coast: land/sea boundary found at SUPER x size, then reduced to a soft ~1 px line.
    sw, sh = WIDTH * SUPER, HEIGHT * SUPER
    big = np.asarray(Image.fromarray(mask.astype(np.uint8) * 255).resize((sw, sh), Image.BOX)) >= 128
    del mask
    edge = big ^ ndimage.binary_erosion(big, iterations=1, border_value=0)
    edge |= ndimage.binary_dilation(big, iterations=1) & ~big
    coast = reduce(edge, SUPER)
    coast = np.clip(coast * 1.6, 0.0, 1.0)
    del edge

    # Country borders from Natural Earth 110m, kept to well inside the land so the coarse
    # 110m outlines never fight the 1 km coastline.
    print('borders...')
    reader = natural_earth_reader()
    canvas = Image.new('L', (sw, sh), 0)
    draw = ImageDraw.Draw(canvas)
    for shape in reader.shapes():
        parts = list(shape.parts) + [len(shape.points)]
        for a, b in zip(parts[:-1], parts[1:]):
            ring = [to_px(x, y, sw, sh) for x, y in shape.points[a:b]]
            # Skip the seam segments that only exist to close a ring across the date line.
            for p, q in zip(ring[:-1], ring[1:]):
                if abs(p[0] - q[0]) < sw / 2:
                    draw.line([p, q], fill=255, width=2)
    inland = ndimage.binary_erosion(big, iterations=10)
    borders = np.asarray(canvas) >= 128
    borders &= inland
    border = reduce(borders, SUPER)
    del big, canvas, borders, inland

    # Offshore contour rings, the 'depth sounding' look of a plotting table.
    print('contours...')
    sea = coverage < 0.5
    distance = ndimage.distance_transform_edt(sea)
    rings = np.zeros_like(coverage)
    for d, ink in ((10.0, 0.16), (26.0, 0.09)):
        rings = np.maximum(rings, ink * np.clip(1.0 - np.abs(distance - d) / 0.9, 0.0, 1.0))
    rings *= sea
    del distance

    ink = np.maximum.reduce([coast, border * 0.43, rings])
    la = np.dstack([np.round(coverage * 255).astype(np.uint8), np.round(ink * 255).astype(np.uint8)])
    Image.fromarray(la, 'LA').save(out, optimize=True)
    print('wrote', out, os.path.getsize(out), 'bytes')

    if preview:
        # How the screen colours it (neutral theme), reduced for a quick look.
        ocean = np.array([6, 8, 10], np.float32)
        landc = np.array([22, 27, 32], np.float32)
        linec = np.array([110, 122, 136], np.float32)
        c = coverage[..., None]
        e = ink[..., None]
        rgb = ocean * (1 - c) + landc * c
        rgb = rgb * (1 - e) + linec * e
        Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(preview)
        print('wrote', preview)


if __name__ == '__main__':
    main()
