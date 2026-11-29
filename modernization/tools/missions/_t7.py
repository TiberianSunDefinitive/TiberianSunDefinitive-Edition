import sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=sys.argv[:1]
import mapdump as M
big=[]
for (pn,n),nm in M.F.nest.items():
    if 'SPEECH' in n or 'VOX' in n:
        mx=max(sz for off,sz in nm.entries.values())
        print(pn,n,nm.count,'max size',mx)
