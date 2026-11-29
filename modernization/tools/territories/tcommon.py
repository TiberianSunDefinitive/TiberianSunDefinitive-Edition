"""Shared loaders for the territory tools: EARTHVEC.BIN land, CAMPAIGNMAP.TXT stages, WDTMAP_V2.TXT."""
import os, struct, sys
# Optional folder holding scipy, shapely, scikit-image and pyshp when they are not installed.
SCR = os.environ.get('TERRITORY_PYLIB')
if SCR and os.path.isdir(SCR):
    sys.path.insert(0, SCR)
import numpy as np
from PIL import Image, ImageDraw

GAME = r'C:\Westwood\SUN'


def read_vec(path=None, lod=0):
    """Returns (land rings, border lines) of one level of EARTHVEC.BIN; rings are (N,2) lat/lon arrays."""
    d = open(path or os.path.join(GAME, 'Shell', 'EARTHVEC.BIN'), 'rb').read()
    assert d[:4] == b'EVEC'
    ver, n = struct.unpack_from('<II', d, 4)
    p = 12 + 4 * n
    out = []
    for li in range(n):
        layers, = struct.unpack_from('<I', d, p); p += 4
        lay = []
        for _ in range(layers):
            kind, ink, _pad = struct.unpack_from('<BBH', d, p); p += 4
            count, = struct.unpack_from('<I', d, p); p += 4
            items = []
            for i in range(count):
                m, a, b, c, e = struct.unpack_from('<I4f', d, p); p += 20
                items.append(np.frombuffer(d, '<f4', m * 2, p).reshape(m, 2).astype(float))
                p += 8 * m
            lay.append((kind, ink, items))
        out.append(lay)
    return out[lod]


def read_campaign(path=None):
    stages = {}
    cur = None
    for line in open(path or os.path.join(GAME, 'Shell', 'CAMPAIGNMAP.TXT')):
        w = line.split()
        if not w or w[0].startswith('#'):
            continue
        if w[0] == 'stage':
            cur = stages.setdefault(w[1], dict(vq=w[2], fit=None, rings=[], targets=[]))
        elif cur is None:
            continue
        elif w[0] == 'fit':
            cur['fit'] = w[1:]
        elif w[0] == 'target':
            cur['targets'].append((int(w[1]), float(w[2]), float(w[3]), w[4] if len(w) > 4 else ''))
        elif w[0] == 'ring':
            v = np.array([float(x) for x in w[2:]]).reshape(-1, 2)
            cur['rings'].append((w[1], v))
    return stages
