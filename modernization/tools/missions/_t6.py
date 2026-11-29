import sys,os,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=sys.argv[:1]
import mapdump as M
src=open(os.path.join(M.ENGINE,'code','taction.cpp'),encoding='latin1').read()
inv=set(re.findall(r'INVOKE\((\w+)\)',src))
direct=set(re.findall(r'case TACTION_(\w+):',src))
miss=[a for a in M.ACTIONS if a[8:] not in inv and a[8:] not in direct and a!='TACTION_NONE']
print('actions with no INVOKE/case in operator():',miss)
# bodies that are trivial stubs
for a in M.ACTIONS:
    n=a[8:]
    m=re.search(r'bool TActionClass::TAction_%s\(.*?\)\s*\{(.*?)\n\}'%re.escape(n),src,re.S)
    if m:
        b=m.group(1).strip()
        if len(b)<40: print('SHORT',n,repr(b))
    elif n in inv: print('NO BODY',n)
