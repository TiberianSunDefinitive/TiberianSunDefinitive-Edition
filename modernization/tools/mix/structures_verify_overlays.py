# Verification helper (read only): decode OverlayPack of every extracted map text and count overlay ids.
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os,re,base64,struct,collections,sys
d=(_SUN_DEV + '/modernization/tools/mix/ini')
def lcw(src):
    dst=bytearray();i=0;n=len(src)
    while i<n:
        c=src[i];i+=1
        if c==0x80:break
        if not c&0x80:
            cnt=(c>>4)+3;pos=len(dst)-(((c&0xF)<<8)|src[i]);i+=1
            for k in range(cnt):dst.append(dst[pos+k])
        elif not c&0x40:
            cnt=c&0x3F;dst+=src[i:i+cnt];i+=cnt
        elif c==0xFE:
            cnt=src[i]|src[i+1]<<8;v=src[i+2];i+=3;dst+=bytes([v])*cnt
        else:
            if c==0xFF:cnt=src[i]|src[i+1]<<8;pos=src[i+2]|src[i+3]<<8;i+=4
            else:cnt=(c&0x3F)+3;pos=src[i]|src[i+1]<<8;i+=2
            for k in range(cnt):dst.append(dst[pos+k])
    return bytes(dst)
tot=collections.defaultdict(list);maps=0;nopack=[]
for f in sorted(os.listdir(d)):
    t=open(os.path.join(d,f),encoding='latin-1').read()
    if '[Basic]' not in t and '[BASIC]' not in t.upper() and '[MAP]' not in t.upper(): continue
    maps+=1
    m=re.search(r'\[OverlayPack\](.*?)(?=\n\[|\Z)',t,re.S|re.I)
    if not m: nopack.append(f);continue
    kv=[l.split('=',1) for l in m.group(1).strip().splitlines() if '=' in l]
    raw=base64.b64decode(''.join(v.strip() for k,v in sorted(kv,key=lambda x:int(x[0]))))
    out=bytearray();i=0
    while i+4<=len(raw):
        cs,us=struct.unpack_from('<HH',raw,i);i+=4;out+=lcw(raw[i:i+cs])[:us];i+=cs
    for b,n in collections.Counter(x for x in out if x!=255).items(): tot[b].append((f,n))
print('maps',maps,'nopack',nopack)
for k in sorted(tot): print(k,len(tot[k]),sum(n for _,n in tot[k]))
