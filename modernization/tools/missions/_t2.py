import sys,os,collections
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=sys.argv[:1]
import mapdump as M
# find CanBeOccupied building types in rules
for src in ['rules.ini']:
    d,s=M.F.get(src); print(src,s,len(d))
rules=M.parse_ini(M.F.get('rules.ini')[0].decode('latin1'))
occ=[k for k,v in rules.items() if v.get('CANBEOCCUPIED','').lower() in ('yes','true','1')]
print('occupiable:',occ)
# FS rules
for fn in ['firestrm.ini','RULESMD.INI']:
    d,s=M.F.get(fn); print(fn,s, None if d is None else len(d))
