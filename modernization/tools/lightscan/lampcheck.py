import struct, zlib, sys, os, json
def rd(p):
    d=open(p,'rb').read(); i=8; idat=b''
    while i<len(d):
        n,t=struct.unpack('>I4s',d[i:i+8]); c=d[i+8:i+8+n]
        if t==b'IHDR': w,h=struct.unpack('>II',c[:8])
        if t==b'IDAT': idat+=c
        i+=12+n
    raw=zlib.decompress(idat); bpp=4; st=w*bpp; rows=[]; prev=bytearray(st); o=0
    for y in range(h):
        f=raw[o]; o+=1; line=bytearray(raw[o:o+st]); o+=st
        for x in range(st):
            a=line[x-bpp] if x>=bpp else 0; b=prev[x]; c=prev[x-bpp] if x>=bpp else 0
            if f==1: line[x]=(line[x]+a)&255
            elif f==2: line[x]=(line[x]+b)&255
            elif f==3: line[x]=(line[x]+((a+b)>>1))&255
            elif f==4:
                pp=a+b-c; pa,pb,pc=abs(pp-a),abs(pp-b),abs(pp-c)
                line[x]=(line[x]+(a if pa<=pb and pa<=pc else (b if pb<=pc else c)))&255
        rows.append(line); prev=line
    return w,h,rows
def lit(R,G,B):
    hi=max(R,G,B); lo=min(R,G,B); luma=(R*299+G*587+B*114)//1000
    return (hi>=235 and lo>=200) or (hi>=240 and hi-lo>=120)
root=sys.argv[1]
for name in sys.argv[2:]:
    d=os.path.join(root,name)
    shp=[s for s in os.listdir(d) if s.upper().endswith('.SHP') and not s.upper().endswith('_B.SHP')] or os.listdir(d)
    p=os.path.join(d,shp[0],'frame_0000.png'); mk=os.path.join(d,shp[0],'frame_0000_mask.png')
    if not os.path.exists(p): print(name,'no frame'); continue
    w,h,rows=rd(p)
    mask=None
    if os.path.exists(mk):
        try: mw,mh,mrows=rd(mk)
        except Exception: mrows=None
    L=set()
    for y in range(h):
        for x in range(w):
            R,G,B,A=rows[y][x*4:x*4+4]
            if A and lit(R,G,B): L.add((x,y))
    seen=set(); patches=[]
    for s in L:
        if s in seen: continue
        st=[s]; seen.add(s); n=0; pts=[]
        while st:
            x,y=st.pop(); n+=1; pts.append((x,y))
            for q in ((x+1,y),(x-1,y),(x,y+1),(x,y-1)):
                if q in L and q not in seen: seen.add(q); st.append(q)
        P=set(pts); pl=0; rl=0; rc=0
        for (x,y) in pts:
            R,G,B,A=rows[y][x*4:x*4+4]; pl+=max(R,G,B)
            for q in ((x+1,y),(x-1,y),(x,y+1),(x,y-1),(x+1,y+1),(x-1,y-1),(x+1,y-1),(x-1,y+1)):
                if q in P or not(0<=q[0]<w and 0<=q[1]<h): continue
                R2,G2,B2,A2=rows[q[1]][q[0]*4:q[0]*4+4]
                if A2: rl+=max(R2,G2,B2); rc+=1
        pl/=n; ring=(rl/rc) if rc else 0
        if n>=2 and ring<=0.62*pl: patches.append(n)
    small=[n for n in patches if n<=48]; big=[n for n in patches if n>48]
    print(f'{name:10s} {shp[0]:14s} {w}x{h} lit px {len(L):4d}  lamp patches {len(small):3d}  big(ignored) {big}')

