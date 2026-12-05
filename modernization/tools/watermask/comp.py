import sys; sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
import numpy as np
from tl import *
TILES = [('W-a-%02d' % i) for i in range(1,5)] + [('W-b-%02d' % i) for i in range(1,5)] + [('W-c-%02d' % i) for i in range(1,5)] + [('W-d-%02d' % i) for i in range(1,5)] \
      + [('WCliff%02d' % i) for i in range(1,29)] + [('WSLOPE%02d' % i) for i in range(1,5)]
def composite(name, th='sno'):
    """Composite of a tile file as the engine lays it out (gputerrain.cpp Water_Mask_Origin): returns idx (H,W) palette index (-1 none),
    part (H,W): 0 none, 1 diamond, 2 extra; sub (H,W) subtile; x0, y0; the records."""
    d = get(name + '.' + th)
    bx, by, recs = read_tmp(d)
    xs=[];ys=[]
    for r in recs:
        if r is None: continue
        top = r['y'] - 12*r['height']
        xs += [r['x'], r['x']+48]; ys += [top, top+24]
        e = r['extra']
        if e:
            xs += [r['x']+e['x'], r['x']+e['x']+e['w']]; ys += [top+e['y'], top+e['y']+e['h']]
    x0, y0 = min(xs), min(ys); W = max(xs)-x0; H = max(ys)-y0
    idx = np.full((H, W), -1, np.int32); part = np.zeros((H, W), np.uint8); sub = np.full((H, W), -1, np.int32)
    # Same painting order as the mask maker: diamonds of all subtiles first, then extras, in subtile order.
    for k, r in enumerate(recs):
        if r is None: continue
        ox = r['x']-x0; oy = r['y']-12*r['height']-y0
        pix = np.array(r['pix'], np.int32)
        for rr in range(23):
            w = 4*(rr+1) if rr < 12 else 4*(23-rr)
            c0 = 24-w//2
            idx[oy+rr, ox+c0:ox+c0+w] = pix[rr, c0:c0+w]; part[oy+rr, ox+c0:ox+c0+w] = 1; sub[oy+rr, ox+c0:ox+c0+w] = k
    for k, r in enumerate(recs):
        if r is None: continue
        e = r['extra']
        if not e: continue
        ox = r['x']-x0+e['x']; oy = r['y']-12*r['height']-y0+e['y']
        a = np.array(e['pix'], np.int32)
        m = a > 0
        idx[oy:oy+e['h'], ox:ox+e['w']][m] = a[m]; part[oy:oy+e['h'], ox:ox+e['w']][m] = 2; sub[oy:oy+e['h'], ox:ox+e['w']][m] = k
    return idx, part, sub, x0, y0, recs
