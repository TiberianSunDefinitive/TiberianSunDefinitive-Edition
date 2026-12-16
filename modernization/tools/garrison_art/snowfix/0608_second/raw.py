import sys; sys.path.insert(0,'.')
import numpy as np, os
from PIL import Image
# v with raw master (no accent tint): pass raw:DIR ; acc:DIR
import v
g=v.get
def get(d):
    if d.startswith('raw:'): return Image.open(d[4:]+'/master4x.png').convert('RGBA')
    if d.startswith('acc:'): return Image.open(d[4:]+'/accent4x.png').convert('RGBA')
    return g(d)
v.get=get
a=sys.argv; v.main(a[1],float(a[2]),tuple(map(int,a[3].split(','))),[d for d in a[4:] if d!='col'],'col' in a)
