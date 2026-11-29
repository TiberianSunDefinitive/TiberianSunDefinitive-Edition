import sys,os,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=sys.argv[:1]
import mapdump as M
txt=open(os.path.join(M.ENGINE,'code','vox.cpp'),encoding='latin1').read()
i=txt.index('char const * Speech[VOX_COUNT]')
j=txt.index('\n};',i)
body=txt[i:j]
tab=re.findall(r'^\s*"([^"]*)"',body,re.M)
print(len(tab),len(M.VOX))
bad=0
for k,f in enumerate(tab):
    if k<len(M.VOX) and M.VOX[k][0]!=f:
        bad+=1
        if bad<10: print(k,f,M.VOX[k])
print('mismatch',bad)
