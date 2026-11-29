# Verification helper (read only on game files): dump text entries of every game archive to an output dir
# (given as argv[1]) and decode every map's OverlayPack, printing overlay ids and counts per map.
import sys,os,re,base64,struct,collections,json
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import abandoned_lib as L
out=sys.argv[1]; os.makedirs(out,exist_ok=True)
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
MIXN='LOCAL CACHE CONQUER ISOSNOW ISOTEMP SNOW TEMPERAT SNO TEM SOUNDS SOUNDS01 SPEECH01 SPEECH02 SIDEC01 SIDEC02 SIDENC01 SIDENC02 ECACHE01 ELOCAL01 E01VOX01 E01VOX02 E01SC01 E01SC02 E01SNC01 E01SNC02 GMENU SCORES01 PCACHE SIDECD01 SIDECD02 E01SCD01 E01SCD02 MAPS01 MAPS02 MAPS03 MULTI SCORES MOVIES01 MOVIES02 MOVIES03 EXPAND01 TIBSUN PATCH WDT WDTVOX'.split()
known={L.tsid(n+'.MIX'):n+'.MIX' for n in MIXN}
TOPS=['TIBSUN.MIX','patch.mix','expand01.mix','sidecd01.mix','sidecd02.mix','e01scd01.mix','e01scd02.mix','MAPS01.MIX','MAPS02.MIX','maps03.mix','multi.mix','scores.mix','gmenu.mix','WDT.MIX','WDTVOX.MIX','MOVIES01.MIX','MOVIES02.MIX','MOVIES03.MIX']
conts,srcs=L.walk_archives('C:/Westwood/SUN',TOPS,known)
n=0;maps=0;cnt=collections.defaultdict(list)
for path,top,ents,kind in conts:
    src=srcs[os.path.basename(top)] if os.path.basename(top) in srcs else None
    if src is None:
        for k,v in srcs.items():
            if v.path==top: src=v
    for i,(off,sz) in ents.items():
        h=src.read(off,16)
        if not(h[:1]==b'[' or (sz>20 and all(32<=c<127 or c in(9,10,13) for c in h))): continue
        b=src.read(off,sz)
        if b.count(b'\x00')>sz//50: continue
        t=b.decode('latin-1')
        fn=path.replace('/','_')+'__%08X.txt'%i
        open(os.path.join(out,fn),'w',encoding='latin-1',newline='').write(t); n+=1
        m=re.search(r'\[OverlayPack\](.*?)(?=\n\s*\[|\Z)',t,re.S|re.I)
        if m:
            maps+=1
            try:
                kv=[l.split('=',1) for l in m.group(1).strip().splitlines() if '=' in l]
                raw=base64.b64decode(''.join(v.strip() for k,v in sorted(kv,key=lambda x:int(x[0]))))
                o=bytearray();p=0
                while p+4<=len(raw):
                    cs,us=struct.unpack_from('<HH',raw,p);p+=4;o+=lcw(raw[p:p+cs])[:us];p+=cs
                for bb,c in collections.Counter(x for x in o if x!=255).items(): cnt[bb].append(fn)
            except Exception as e: print('fail',fn,e)
print('text entries',n,'maps with overlaypack',maps)
json.dump({k:v for k,v in cnt.items()},open(os.path.join(out,'_overlays.json'),'w'))
