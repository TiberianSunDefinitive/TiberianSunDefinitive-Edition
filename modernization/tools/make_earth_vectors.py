#!/usr/bin/env python3
"""
Builds Shell\\EARTHVEC.BIN, the vector Earth behind the v2 campaign mission selection
(code/shellmapsel.cpp). The screen fills the land and draws coasts and borders from it at the
display's own resolution, so the map stays sharp at the closest zoom on a 4K display.
Shell\\EARTHMAP.PNG (make_earth_map.py) remains as the fallback when this file is missing.

Data: Natural Earth 1:10m (public domain), from github.com/nvkelso/natural-earth-vector:
    ne_10m_land, ne_10m_lakes                       land fill, lakes cut out (scalerank <= 7)
    ne_10m_admin_0_boundary_lines_land              country borders
    ne_10m_admin_1_states_provinces_lines           state lines, USA / Mexico / Canada only
The offshore 'depth sounding' rings are traced from the land at 1/8192 of the globe.
Fallback, when the 10m files cannot be fetched: Natural Earth 1:110m from the geopandas 0.14.4
wheel (as make_earth_map.py uses), for the land and the borders.

File layout (little endian):
    'EVEC' u32 version=1 u32 lod_count, f32 tolerance[lod_count] (degrees)
    per LOD: u32 layer_count
        per layer: u8 kind (0 = filled rings, also drawn as lines; 1 = lines only),
                   u8 ink (0..255), u16 pad, u32 item_count
            per item: u32 point_count, f32 lat_min, lat_max, lon_min, lon_max,
                      f32 (lat, lon) * point_count
    Filled rings fill even-odd. Natural Earth splits shapes at the antimeridian, so no ring
    crosses it.

Usage: python make_earth_vectors.py [EARTHVEC.BIN] [--data DIR]
Needs: numpy, scipy, pillow, shapely, pyshp, scikit-image (installed on demand).
"""

import io
import os
import struct
import subprocess
import sys
import urllib.request


def need(module, package):
    try:
        return __import__(module)
    except ImportError:
        subprocess.check_call([sys.executable, '-m', 'pip', 'install', '-q', package])
        return __import__(module)


np = need('numpy', 'numpy')
need('PIL', 'pillow')
from PIL import Image, ImageDraw  # noqa: E402
need('scipy', 'scipy')
from scipy import ndimage  # noqa: E402
shapefile = need('shapefile', 'pyshp')
need('shapely', 'shapely')
from shapely.geometry import shape as to_geometry, LineString, Polygon, MultiPolygon  # noqa: E402
from shapely.ops import unary_union  # noqa: E402
need('skimage', 'scikit-image')
from skimage import measure  # noqa: E402

BASE = 'https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/'
LAYERS = {
    'ne_10m_land': '10m_physical/',
    'ne_10m_lakes': '10m_physical/',
    'ne_10m_admin_0_boundary_lines_land': '10m_cultural/',
    'ne_10m_admin_1_states_provinces_lines': '10m_cultural/',
}
LODS = [0.003, 0.01, 0.03, 0.1]
STATES = {'USA', 'MEX', 'CAN'}
RING_W, RING_H = 8192, 4096


def fetch(folder):
    os.makedirs(folder, exist_ok=True)
    for name, sub in LAYERS.items():
        for ext in ('shp', 'shx', 'dbf'):
            path = os.path.join(folder, name + '.' + ext)
            if not os.path.exists(path):
                print('fetching', name + '.' + ext, flush=True)
                urllib.request.urlretrieve(BASE + sub + name + '.' + ext, path)
    return {name: shapefile.Reader(os.path.join(folder, name)) for name in LAYERS}


def fallback_110m():
    """Natural Earth 110m from the geopandas wheel: land from the countries, their outlines."""
    import glob
    import tempfile
    import zipfile
    work = tempfile.mkdtemp(prefix='ne110_')
    subprocess.check_call([sys.executable, '-m', 'pip', 'download', '-q', '--no-deps', 'geopandas==0.14.4', '-d', work])
    wheel = zipfile.ZipFile(glob.glob(os.path.join(work, '*.whl'))[0])
    files = {}
    for name in wheel.namelist():
        if 'datasets/naturalearth_lowres/naturalearth_lowres.' in name:
            files[name.rsplit('.', 1)[1]] = io.BytesIO(wheel.read(name))
    return shapefile.Reader(shp=files['shp'], shx=files['shx'], dbf=files['dbf'])


def rings_of(geometry):
    polys = [geometry] if isinstance(geometry, Polygon) else list(getattr(geometry, 'geoms', []))
    for poly in polys:
        if not isinstance(poly, Polygon) or poly.is_empty:
            continue
        yield np.asarray(poly.exterior.coords)
        for hole in poly.interiors:
            yield np.asarray(hole.coords)


def lines_of(geometry):
    if isinstance(geometry, LineString):
        yield np.asarray(geometry.coords)
    else:
        for part in getattr(geometry, 'geoms', []):
            yield from lines_of(part)


def pack_items(items):
    """items: arrays of (lon, lat). Returns bytes of the item list (lat, lon order)."""
    out = [struct.pack('<I', len(items))]
    for xy in items:
        lat = xy[:, 1].astype(np.float32)
        lon = xy[:, 0].astype(np.float32)
        out.append(struct.pack('<I4f', len(xy), lat.min(), lat.max(), lon.min(), lon.max()))
        out.append(np.stack([lat, lon], 1).astype('<f4').tobytes())
    return b''.join(out)


def chunks(xy, size=400):
    for start in range(0, len(xy) - 1, size - 1):
        part = xy[start:start + size]
        if len(part) >= 2:
            yield part


def offshore_rings(land_geometry):
    """The contour rings off every coast, at about 50 and 125 km, as lat/lon lines."""
    img = Image.new('L', (RING_W, RING_H), 0)
    draw = ImageDraw.Draw(img)
    px = lambda xy: [((x + 180) / 360 * RING_W, (90 - y) / 180 * RING_H) for x, y in xy]
    polys = [land_geometry] if isinstance(land_geometry, Polygon) else list(land_geometry.geoms)
    for poly in polys:
        if len(poly.exterior.coords) > 2:
            draw.polygon(px(poly.exterior.coords), fill=255)
    for poly in polys:
        for hole in poly.interiors:
            if len(hole.coords) > 2:
                draw.polygon(px(hole.coords), fill=0)
    sea = np.asarray(img) < 128
    distance = ndimage.distance_transform_edt(sea)
    out = []
    for d in (10.0, 26.0):
        lines = []
        for c in measure.find_contours(distance, d):
            lat = 90 - (c[:, 0] + 0.5) / RING_H * 180
            lon = (c[:, 1] + 0.5) / RING_W * 360 - 180
            # Break where a contour runs off the edge of the world.
            xy = np.stack([lon, lat], 1)
            jumps = np.nonzero(np.abs(np.diff(xy[:, 0])) > 90)[0]
            for part in np.split(xy, jumps + 1):
                if len(part) >= 3:
                    lines.append(part)
        out.append(lines)
    return out


def main():
    out = 'EARTHVEC.BIN'
    folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'naturalearth10m')
    args = sys.argv[1:]
    if '--data' in args:
        i = args.index('--data')
        folder = args[i + 1]
        del args[i:i + 2]
    if args:
        out = args[0]

    try:
        readers = fetch(folder)
        print('land...', flush=True)
        land = unary_union([to_geometry(s.__geo_interface__) for s in readers['ne_10m_land'].shapes()])
        lr = readers['ne_10m_lakes']
        fields = [f[0] for f in lr.fields[1:]]
        rank = fields.index('scalerank')
        lakes = [to_geometry(s.__geo_interface__) for s, rec in zip(lr.shapes(), lr.records()) if rec[rank] <= 7]
        print('cutting', len(lakes), 'lakes...', flush=True)
        land = land.difference(unary_union(lakes).buffer(0))
        borders = [to_geometry(s.__geo_interface__) for s in readers['ne_10m_admin_0_boundary_lines_land'].shapes()]
        sr = readers['ne_10m_admin_1_states_provinces_lines']
        sf = [f[0] for f in sr.fields[1:]]
        a3 = sf.index('ADM0_A3')
        states = [to_geometry(s.__geo_interface__) for s, rec in zip(sr.shapes(), sr.records()) if rec[a3] in STATES]
    except Exception as error:   # noqa: BLE001
        print('Natural Earth 10m unavailable (%s); using 110m' % error, flush=True)
        reader = fallback_110m()
        countries = [to_geometry(s.__geo_interface__) for s in reader.shapes()]
        land = unary_union(countries)
        borders = [c.boundary for c in countries]
        states = []

    print('rings...', flush=True)
    near, far = offshore_rings(land)

    blob = [b'EVEC', struct.pack('<II', 1, len(LODS)), struct.pack('<%df' % len(LODS), *LODS)]
    for tol in LODS:
        layers = []
        fill = []
        for ring in rings_of(land.simplify(tol, preserve_topology=False)):
            if len(ring) >= 4 and Polygon(ring).area > tol * tol * 4:
                fill.append(ring[:-1])
        layers.append((0, 255, fill))
        for ink, geoms in ((112, borders), (58, states)):
            items = []
            for geom in geoms:
                for line in lines_of(geom.simplify(tol, preserve_topology=False)):
                    items.extend(chunks(line))
            layers.append((1, ink, items))
        for ink, lines in ((41, near), (23, far)):
            items = []
            for line in lines:
                simple = np.asarray(LineString(line).simplify(max(tol, 0.01)).coords)
                items.extend(chunks(simple))
            layers.append((1, ink, items))
        blob.append(struct.pack('<I', len(layers)))
        for kind, ink, items in layers:
            blob.append(struct.pack('<BBH', kind, ink, 0))
            blob.append(pack_items(items))
        print('LOD %.3f: %s points' % (tol, [sum(len(i) for i in items) for _, _, items in layers]), flush=True)

    data = b''.join(blob)
    open(out, 'wb').write(data)
    print('wrote', out, len(data), 'bytes')


if __name__ == '__main__':
    main()
