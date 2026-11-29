# Verification helper: search a dumped text directory (argv[1]) for names (argv[2:]) as whole tokens.
import sys,os,re
d=sys.argv[1]
files=[f for f in os.listdir(d) if f.endswith('.txt') or f.endswith('.INI')]
data={f:open(os.path.join(d,f),encoding='latin-1').read().splitlines() for f in files}
for name in sys.argv[2:]:
    pat=re.compile(r'(?<![A-Za-z0-9_\-])'+re.escape(name)+r'(?![A-Za-z0-9_\-])',re.I)
    hits=[]
    for f,ls in data.items():
        for i,l in enumerate(ls,1):
            if pat.search(l): hits.append((f,i,l.strip()[:90]))
    live=[h for h in hits if not h[2].startswith(';')]
    print('==',name,len(hits),'live',len(live))
    for h in live[:5]: print('   ',h)
