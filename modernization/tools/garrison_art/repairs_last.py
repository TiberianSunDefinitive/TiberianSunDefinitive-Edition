"""Repair tools and the repairs of 2026-12-15 (CITY06, CITY17, CITY18, CA0004): py -I repairs_last.py. Start from master4x_drawn.png, so repeatable."""
import os,shutil,numpy as np
from PIL import Image,ImageDraw
G='F:/SUN-DEV/modernization/graphics/garrison_art/'
def r4(*b): x0,y0,x1,y1=b; return (x0,y0,x1,y0,x1,y1,x0,y1)
class R:
    def __init__(s,k):
        s.d=G+f'trial/{k}_r_{k}/'; o=s.d+'master4x_drawn.png'
        if not os.path.exists(o): shutil.copy2(s.d+'master4x.png',o)
        s.a=np.asarray(Image.open(o).convert('RGBA')).astype(np.float32); s.o=s.a.copy(); s.h,s.w=s.a.shape[:2]; s.keep=None
    def m(s,p):
        if len(p)==4: p=r4(*p)
        i=Image.new('L',(s.w*4,s.h*4)); ImageDraw.Draw(i).polygon([v*4 for v in p],fill=255)
        return np.asarray(i.resize((s.w,s.h),Image.BOX)).astype(np.float32)/255
    def put(s,src,m):
        """src RGBA over, weighted by m: replace"""
        if s.keep is not None: m=m*(1-s.keep)
        m=m[...,None]; a1=s.a[...,3:]; a2=src[...,3:]; al=a1*(1-m)+a2*m
        rgb=(s.a[...,:3]*a1*(1-m)+src[...,:3]*a2*m)/np.maximum(al,1e-3)
        s.a=np.concatenate([np.where(al>0,rgb,0),al],-1)
    def cp(s,p,dx,dy,gain=1,frm=None):
        """fill polygon p from position +(dx,dy)"""
        f=s.a if frm is None else frm; src=np.roll(f,(-dy,-dx),(0,1)).copy(); src[...,:3]=np.clip(src[...,:3]*gain,0,255); s.put(src,s.m(p))
    def clear(s,p): s.put(np.zeros_like(s.a),s.m(p))
    def over(s,im,x,y,m=None):
        """alpha-over an RGBA array at x,y"""
        l=np.zeros_like(s.a); h,w=im.shape[:2]; l[y:y+h,x:x+w]=im; q=l[...,3:]/255
        if m is not None: q=q*m[...,None]
        if s.keep is not None: q=q*(1-s.keep[...,None])
        al=q+s.a[...,3:]/255*(1-q); s.a=np.concatenate([(l[...,:3]*q+s.a[...,:3]*s.a[...,3:]/255*(1-q))/np.maximum(al,1e-4),al*255],-1)
    def flat(s,p,col,n=3,seed=1):
        g=np.random.default_rng(seed).normal(0,n,(s.h,s.w,1)); src=np.concatenate([np.clip(np.array(col,np.float32)+g,0,255),np.full((s.h,s.w,1),255.)],-1).astype(np.float32); s.put(src,s.m(p))
    def save(s): Image.fromarray(np.clip(s.a+.5,0,255).astype(np.uint8)).save(s.d+'master4x.png')
def scaled(im,w,h):
    a=np.asarray(im).astype(np.float32); a[...,:3]*=a[...,3:]/255; c=[np.asarray(Image.fromarray(a[...,i]).resize((w,h),Image.BICUBIC)) for i in range(4)]
    a=np.stack(c,-1); al=np.clip(a[...,3:],0,255); a=np.concatenate([np.clip(a[...,:3]/np.maximum(al/255,1e-3),0,255),al],-1); return a
def drum(w,h,top=290,warm=1):
    """striped round foot of CITY09_T0: ring and drum; top 280 = with collar"""
    im=Image.open(G+'fitted/CITY09_T0/master4x.png').convert('RGBA'); i=Image.new('L',(im.width*4,im.height*4)); d=ImageDraw.Draw(i)
    P=[(253,291),(253,294),(252,297),(252,311),(256,314),(263,316),(270,314),(274,311),(274,297),(273,294),(273,291),(270,289.5),(257,289.5)]
    if top<290: P=P[:]+[]; P=[(258,top),(257.5,289.5)]+[(253,290)]+P[1:10]+[(273,290),(269.8,289.5),(269.5,top)]
    d.polygon([(x*4,y*4) for x,y in P],fill=255); m=np.asarray(i.resize(im.size,Image.BOX)); a=np.asarray(im).copy(); a[...,3]=np.minimum(a[...,3],m)
    return scaled(Image.fromarray(a).crop((251,top,275,317)),w,h)
def crack(r,pts,seed,w=1.0,col=(112,108,100),a=.85,jit=.22,hi=True):
    """one thin broken line through pts, with a pale lower lip; drawn 8x oversampled"""
    g=np.random.default_rng(seed); P=[np.array(p,float) for p in pts]
    for _ in range(4):
        Q=[P[0]]
        for p,q in zip(P,P[1:]):
            d=q-p; L=np.hypot(*d); n=np.array([-d[1],d[0]])/max(L,1e-6); Q+=[(p+q)/2+n*g.normal(0,jit*min(L,9)*.5),q] if L>2 else [q]
        P=Q
    def lay(off,ww,c,al):
        i=Image.new('L',(r.w*8,r.h*8)); d=ImageDraw.Draw(i); n=len(P)
        for j in range(n-1):
            t=j/n; k=max(1,int(8*ww*(1-.65*t)*g.uniform(.75,1.2))); d.line([tuple((P[j]+off)*8),tuple((P[j+1]+off)*8)],fill=255,width=k)
        m=np.asarray(i.resize((r.w,r.h),Image.BOX)).astype(np.float32)/255*al; s=r.a.copy(); s[...,:3]=c; s[...,3]=r.a[...,3]; r.put(s,m)
    if hi: lay(np.array([.9,.5]),w*.8,(246,246,244),.35)
    lay(np.array([0,0]),w,col,a)
from scipy import ndimage as ndi
def heal(r,lines,width,region,grain,sig=5,exclude=None,lo=0):
    """take lines (or polygons when width is None) off a plain wall: tone from the wall round them, grain from a clean patch (x0,y0,x1,y1)"""
    i=Image.new('L',(r.w*4,r.h*4)); d=ImageDraw.Draw(i)
    for p in lines:
        q=[v*4 for v in p]
        if width is None: d.polygon(q,fill=255)
        else: d.line(q,fill=255,width=int(width*4))
    M=np.asarray(i.resize((r.w,r.h),Image.BOX)).astype(np.float32)/255; reg=r.m(region)>.5
    if exclude is not None: reg&=~exclude
    ok=(reg&(M<=0)&~getattr(r,"no",np.zeros((r.h,r.w),bool))&(r.a[...,:3].mean(-1)>lo)).astype(np.float32); f=lambda v:ndi.gaussian_filter(v,(sig,sig)); w=f(ok)+1e-6
    base=np.stack([f(r.a[...,c]*ok)/w for c in range(3)],-1)
    x0,y0,x1,y1=grain; t=r.a[y0:y1,x0:x1,:3]; t=t-np.stack([ndi.gaussian_filter(t[...,c],4) for c in range(3)],-1); t=np.concatenate([t,t[:,::-1]],1); t=np.concatenate([t,t[::-1]],0)
    t=np.tile(t,(r.h//t.shape[0]+1,r.w//t.shape[1]+1,1))[:r.h,:r.w]; src=np.concatenate([np.clip(base+t,0,255),np.full((r.h,r.w,1),255.)],-1); r.put(src,M*reg)
def smooth(pts,n=12):
    P=[np.array(p,float) for p in pts]; P=[2*P[0]-P[1]]+P+[2*P[-1]-P[-2]]; o=[]
    for a,b,c,d in zip(P,P[1:],P[2:],P[3:]):
        for t in np.arange(n)/n: o.append(.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    return o+[P[-2]]
def line_m(r,P,w,off=(0,0)):
    i=Image.new('L',(r.w*8,r.h*8)); d=ImageDraw.Draw(i); q=[((p[0]+off[0])*8,(p[1]+off[1])*8) for p in P]
    for a in q: d.ellipse((a[0]-w*4,a[1]-w*4,a[0]+w*4,a[1]+w*4),fill=255)
    d.line(q,fill=255,width=max(1,int(w*8))); return np.asarray(i.resize((r.w,r.h),Image.BOX)).astype(np.float32)/255
def cable(r,pts,w,seed=1,cols=((56,43,20),(132,102,38),(176,140,62))):
    P=smooth(pts); g=np.random.default_rng(seed).normal(0,5,(r.h,r.w,1))
    for c,ww,of in ((cols[0],w,(0,0)),(cols[1],w*.6,(0,-.35)),(cols[2],w*.26,(.1,-.85))):
        m=line_m(r,P,ww,of); r.over(np.concatenate([np.clip(np.array(c,np.float32)+g,0,255),m[...,None]*255],-1).astype(np.float32),0,0)

# ---- a04
r=R('CA0004_T0')
G0=(281,99,298,110)
L=r.a[...,:3]; yel=(L[...,0]-L[...,2]>45); yel=ndi.binary_dilation(yel,iterations=1)
r.no=yel|(L.mean(-1)>105)
def bay(dx,dy):
    s=lambda p:tuple(v+(dx if i%2==0 else dy) for i,v in enumerate(p)); ex=None
    heal(r,[s((260,146.4,270.3,141,270.3,163,268.6,162.2,261,149.5))],None,s((252.5,143,269.4,134.5,269.4,164.5,266,166)),G0,4,ex)
    heal(r,[s((273.2,141,282.4,136.4,294.4,151,273.2,161.8))],None,s((274.4,132,279,131,299.5,157.5,274.4,168)),G0,4,ex)
bay(0,0); bay(31.4,-14.6); bay(60.9,-29.8)
m=line_m(r,[(381,146.2),(401.5,146.2)],6.6); r.put(np.zeros_like(r.a),m)
m=line_m(r,smooth([(423.5,151.5),(427,158),(431,161.5),(438,163),(446.2,163)]),6.4); m[:,447:]=0; r.put(np.zeros_like(r.a),m)
cable(r,[(307,102),(312,107.2),(317,113.6),(322,119.8),(328,125.8),(334,130.6),(340,134.2),(350,139),(360,142.8),(369,145.2),(379,146.2),(391,146.2),(403,145)],4.4,1)
cable(r,[(418,141),(420.4,147.5),(424,154.5),(429,159.6),(435,162.2),(441,163),(448.5,163)],3.6,2)
r.save()

# ---- c06
r=R('CITY06_T0'); o=r.a.copy()
# 1 tower: straight left edge
r.cp((104,70,119,77,119,268,104,261),10,5,frm=o)
r.flat((107,266.5,114.5,270,114.5,290.5,107,287),(38,40,46),2.5); r.clear((100,60,108.6,60,108.6,292,100,292))
# 2 band with bars
top=lambda x:226.8+(x-193)*.497; bot=lambda x:258.6+(x-193)*.49
band=(191.8,top(191.8),273.2,top(273.2),273.2,bot(273.2),191.8,bot(191.8))
for k in range(5):
    y=lambda x,j:top(x)+j*8.0
    r.cp((191.8,y(191.8,k),273.2,y(273.2,k),273.2,min(y(273.2,k+1)+1,bot(273.2)),191.8,min(y(191.8,k+1)+1,bot(191.8))),0,-(round(226.8+8*k-274.5)),frm=o)
for i,(x,w,c) in enumerate(((208.5,3.2,(98,72,52)),(224.5,3.4,(104,76,56)),(240.5,3.2,(92,70,48)),(256.5,3.4,(102,74,54)),(268.5,2.6,(92,66,50)))):
    r.flat((x,top(x)+1.5,x+w,top(x+w)+1.5,x+w,bot(x+w)-1,x,bot(x)-1),c,6,i); r.flat((x+w-1,top(x+w)+1.5,x+w,top(x+w)+1.5,x+w,bot(x+w)-1,x+w-1,bot(x+w)-1),tuple(v*.55 for v in c),4,i+9)
# 3 pale torn rim over the boards
r.cp((206,377,213,371,238,378,238,389,231,386,231,392.5),32,-41,frm=o); r.cp((236,379,250,377,269.8,388,269.8,403,236,388.5),-2,-52,frm=o)
r.cp((268.5,441,274,443,274,472,268.5,470),0,0,.80)
# 4 white wall: cracks, seams, torn rim
W=o
ac=np.asarray(Image.open(r.d+'accent4x.png').convert('L'))>20; ac=ndi.binary_dilation(ac,iterations=2); ac[:,300:396]=ac[:,300:396]
old=[(334,255,358,272),(393.5,251,401.5,270,401.8,294),(399,294,414,277,434,266.5),(399,300.5,420,308,439,325),(398.5,311,406.5,335,403,367)]
seam=[(321,346,345,351),(399,355.5,427,357.5)]
G0=(346,244,374,260)
for reg in ((304,236,330,440),(330,240,339.2,388),(342.2,243,421.5,392),(422,250,442.5,372)): heal(r,old,4.2,reg,G0,5,ac,190); heal(r,seam,3,reg,G0,4,ac,190)
W=r.a.copy()
def wall(p,dx,dy): r.cp(p,dx,dy,frm=W)
wall((376,372.6,400,372.6,389,395,376,395),-24,0)
heal(r,[(393,371.4,405,366,406,384,389,395)],None,(380,371.6,421,411),G0,6)
wall((384.2,393.5,400,380,405,384,405,411,384.2,408),17,-15); wall((403,392,416.5,398,416.5,412.2,403,410.5),3,-16)
r.cp((366,408,372,408,372,413.5,366,413.5),-8,0)
r.cp((338.6,256,342.6,256,342.6,262,338.6,262),0,7)
# slits: solid dark openings
for y in (285.5,311.5,339,366.2,394,421): r.flat((304,y,321.2,y+3.8,321.2,y+11.2,304,y+7.2),(212,212,208),2.5,int(y)); r.flat((304,y+.8,319.5,y+4.3,319.5,y+9.6,304,y+6.2),(24,24,24),2,int(y))
for y in (302.5,328.8,353.8): r.flat((426.6,y,443,y+7,443,y+15,426.6,y+8),(196,196,194),2.5,int(y)); r.flat((427,y+1.2,443,y+8,443,y+13.3,427,y+6.6),(26,26,26),2,int(y))
# 5 thin cracks from the star behind the cloth
wmask=r.m((322,236,443,246,443,480,322,470)); cloth=np.asarray(Image.open(r.d+'accent4x.png').convert('L')).astype(np.float32)/255; from scipy import ndimage as ndi
r.keep=np.clip(ndi.maximum_filter(cloth,3)*2,0,1)
g=(120,117,110)
crack(r,((398,272),(393,262),(385,254)),1,1.2,g); crack(r,((399,277),(404,266),(407,256)),2,1,g)
crack(r,((399,290),(408,281),(415,273),(424,265),(430,262)),3,1.3,g); crack(r,((415,273),(416,265)),13,.8,g)
crack(r,((399,299),(409,298),(419,303),(425,302)),4,1.1,g); crack(r,((399,312),(407,318),(412,326),(419,330)),5,1,g)
crack(r,((399,335),(403,348),(402,358),(405,367),(413,377)),6,1.3,g); crack(r,((402,360),(396,372),(389,381),(381,390),(372,395)),7,1.2,g)
crack(r,((359,276),(352,268),(346,261)),8,1.1,g)
r.keep=None
# 6 lamp feet
r.cp((450,455.5,461,457,461,468,449.5,468),-10,0); h=r.a.copy()
r.clear((430,482,470,482,470,506,430,506)) if 0 else None
y0=476
r.clear((431,477,438.8,477,438.8,500.5,431,500.5)); r.clear((438,486,462,486,466,490,466,505,446,505,438,500.5)); r.cp((454.5,473,460.5,473,460.5,483,454.5,483),-8,-4); h=r.a.copy()
r.over(drum(30,28),434,y0); r.put(h,r.m((438.5,456,462,456,460,477,454,481,448,481.8,442.5,480.6,441.5,477,438.5,476.5)))
r.cp((83,340.5,95,340.5,95,351.5,83,349),10,0); h=r.a.copy()
r.clear((100,361,110,361,110,370.5,107,370.8,103,368))
r.over(drum(30,28),84,359,r.m((100,359,116,359,116,373.4,109.5,371.6,105,369.3,100,365)))
r.put(h,r.m((84,341,105.5,341,105,361,101,363.4,90,362)))
r.cp((91.5,339.5,95,339.5,95,351,91.5,351),-4,0); r.cp((82.5,345.5,86,345.5,86,349.5,82.5,349.5),4,0); r.cp((441,478.5,445,478.5,445,482,441,481),3,-1.0.__int__()); r.cp((458.8,461,463,461,463,467.5,458.8,467.5),-3,0)
r.save()

# ---- c17
r=R('CITY17_T0'); o=r.a.copy()
# left block: plain ochre edge over plate and boards, one unbroken sill at the foot
r.cp((283.5,484,327.6,505.3,327.6,510.6,283.5,488.2),-49,-24,frm=o)
r.cp((339,503.2,377,484.8,377,492,372,494,341,508.8,339,509),0,-30,.85,frm=o)
S=(206,200,190); D=(120,114,106)
for p in ((216,502.2,255.5,521.6,255.5,526.2,216,506.6),(271,530,297,542.6,293,545,287,543.6,271,535.6),(311,547.6,328,556,328,560,320,556.2,311,551.6)): r.flat(p,S,4,int(p[0]))
r.flat((216,505.6,255.5,525,255.5,526.2,216,506.8),D,4,3); r.flat((271,534.6,287,542.6,287,543.8,271,535.8),D,4,4)
# pole on the roof: 24 px lower, tip below the back edge
dy=26
r.cp((650,4,658,4,658,56,650,56),8,0,frm=o); r.cp((648,48,662,48,662,88,648,88),-22,0,frm=o)
r.cp((656,72,682,67,682,79,656,88),-30,0,frm=o); r.cp((680,63.5,692,63.5,692,72,680,72),0,8,frm=r.a.copy()); r.cp((679,71,684.6,71,684.6,80,679,80),0,11,frm=o)
r.cp((651.5,104,657,104,659.5,105,659.5,110,655,112.5,650,111,650,105.5),0,-26,frm=o)
r.cp((651.5,57,656.8,57,656.8,78,651.5,78),0,0,frm=o); r.cp((651.5,78,656.8,78,656.8,98,651.5,98),0,-20,frm=o); r.cp((651.5,98,656.8,98,656.8,104.5,651.5,104.5),0,-38,frm=o)
# lamp feet
def ft(cx,y,im=None):
    h=r.a.copy(); r.clear((cx-18,y+.5,cx+18,y+.5,cx+18,y+30,cx-18,y+30)); r.over(drum(28,25),cx-14,y-2)
    r.put(h,r.m((cx-9,y-14,cx+9,y-14,cx+8.2,y+1.2,cx+4,y+3.2,cx-3,y+3.2,cx-5.5,y+1.6,cx-5.5,y-3,cx-9,y-4)))
ft(565,639); ft(756,543.5.__int__())
r.cp((558.5,637.5,562,637.5,562,642,558.5,642),4,0); r.cp((749.5,541.5,753,541.5,753,546,749.5,546),4,0)
r.save()

# ---- c18
r=R('CITY18_T0')
# spots and beam round lamp 1
r.cp((447.5,480,462,486,462,501,447.5,494),0,-36)
r.cp((447.5,511,462.5,517,462.5,526.5,447.5,520.5),0,-36)
r.cp((420,554,434,558,434,574,428,574),-34,14)
r.cp((433,553,439.5,553,439.5,569.5,433,568.5),-28,-28)
# lamp 2: bites beside the post, loose pieces between the bars
r.cp((639,404,645,401,645,424,639,426),7,-4)
for b in ((650.5,470,662,481),(680.5,457.5,687,465)): r.cp(b,0,-18 if b[0]<660 else -12)
r.cp((649,447,661,444,661,472,649,472),27,6) if 0 else None
r.flat((650,452,660.5,449,660.5,480,656,484,652,486,652,470,650,470),(3,3,3),1.2)
r.flat((651,446.5,661,442.5,661,449.5,650.5,452),(3,3,3),1.2)
r.flat((682,457.5,687.5,456.5,687.5,462,680,465.5,681,459),(3,3,3),1.2)
# white pieces at the ground floor
r.cp((311,578,319.5,581,319.5,590,311,587),0,-13)
r.flat((273.6,561,278,561,278,571.5,274,571),(4,4,4),1.5)
r.cp((462.5,577,470,577,470,583,462.5,583),0,-7); r.clear((460,579.5,463,579.5,464,584,460,584))
# feet
def jar(clear,x,y,keepsand=None,h=27):
    full=r.a.copy(); r.clear(clear); r.keep=keepsand; r.over(drum(30,h),x,y); r.keep=None
d=r.a.copy()
hd=lambda p: r.m(p)
def lampfoot(cx,ytop,clear,vis=None,h=28):
    before=r.a.copy(); r.clear(clear); im=drum(30,h); m=r.m(vis) if vis else None
    r.over(im,cx-15,ytop,m)
lampfoot(445,588,(427,593.5,434,592,458,592,463,594,463,618,427,618))
# the head stands in front of the ring
hm=r.m((430,570,461,570,458,590.5,445,593,432,590.5)); r.put(d,hm)
r2v=(618,480,656,480,656,522,634,522,631,515,626,512,621.5,506,618,503)
lampfoot(636,492,(623,497.5,627,496,649,496,652,498.5,652,521,631.5,521,629.5,518,626.5,512.5,621.5,506,620.5,503,620.5,498),r2v)
r.put(d,r.m((620,470,652,470,649.5,494.5,637,497,623.5,494.5)))
r3v=(813,395,845,395,845,426,831,426,831,420,826.5,418,827,414.5,822,411,817,407,813,401.5)
lampfoot(828,396,(812,400,820,399.5,840,399.5,844,402,844,425,831,425,830,420.5,826.5,418,827,414.5,822,411,812,404),r3v)
r.clear((811,398,817.5,398.5,817.5,404.5,811,401))
r.put(d,r.m((811,370,845,370,841,398.5,829,401,817,398.5)))
r.clear((810,383,815.3,383,815.3,399,810,399)); r.clear((841.2,384,846,384,846,398,841.2,398))
r.save()
