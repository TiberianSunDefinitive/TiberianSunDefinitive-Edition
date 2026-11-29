import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tcommon import *
from render_campaign import render_stage
from sheets import sheets
src = sys.argv[1]; out = sys.argv[2]; os.makedirs(os.path.dirname(out), exist_ok=True)
lay = read_vec(lod=1); land = lay[0][2]; borders = lay[1][2]
st = read_campaign(src)
labels = sorted(st)
ims = [render_stage(land, borders, st[l], W=770, H=510, title=l) for l in labels if st[l]['rings']]
print(sheets(ims, out))
