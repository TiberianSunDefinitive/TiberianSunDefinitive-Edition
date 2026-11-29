import sys
sys.path.insert(0,'.')
from tcommon import *
from render_campaign import render_stage
from sheets import sheets
lay=read_vec(lod=1); land=lay[0][2]; b=lay[1][2]
st=read_campaign(sys.argv[1])
labs=[l for l in sorted(st) if l.startswith('FS')]
ims=[render_stage(land,b,st[l],W=770,H=510,title=l,focus='T') for l in labs]
print(sheets(ims, sys.argv[2]))
