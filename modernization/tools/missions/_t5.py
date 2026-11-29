import sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=sys.argv[:1]
import mapdump as M
data,src=M.F.get('GDI1A.MAP'); ini=M.parse_ini(data.decode('latin1'))
sc=ini['091926A0']; print(dict(sc))
for k,v in ini['TEAMTYPES'].items():
    if k=='__name__': continue
    t=ini[v.upper()]
    if t.get('SCRIPT','').upper()=='091926A0': print('team',v,dict(t))
