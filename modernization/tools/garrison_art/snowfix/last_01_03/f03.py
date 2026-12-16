from lib import *
K='ABAN03_A0'; M=load('superseded/snow_before_last/',K+'_sn'); I=load('trial/',K+'_ice'); rng=np.random.default_rng(5)
def clean(p,src,tile=(14,12)):
    q=poly(p,M); L=lum(M); s=q&(((L>78)&(cold(M)>6))|(cold(M)>18)); s=ndi.binary_dilation(s,iterations=2)&q
    good=poly(src,M)&~s&(M[...,3]>250)&(np.abs(cold(M))<14)&(L<75)
    M[...,:3][s]=SL.refill(M[...,:3],s,good,rng,tile=tile,pad=4,reach=60)[s]; return s
# front roof
clean((206,175,215,171,246,168,246,182,236,180.5,206,186),(206,166,290,162,290,180,206,180))
h=poly((205,181,240,181,240,195,223,212,229,213,229,220,213,220,213,209,222,203,230,195,205,194),M); L=lum(M); s=ndi.binary_dilation((L>90)&(cold(M)>6),iterations=2)&h
Id=I.copy(); b=cold(Id)>2; Id[b,:3]=(lum(Id)[b]*.28)[:,None]*np.array([1,1,1.04]); M[s]=Id[s]
bat=poly((207,187.5,228,189,250,191,251,195,238,193.5,207,190.5),M)&(I[...,0]-I[...,2]>6); M[bat]=I[bat]
clean((213,182,268,182,268,221,229,221,229,212,222,212,239,194.8,252,195,250,190,238,188),(236,194,276,192,276,222,238,220))
clean((285,160,324,166,324,184,296,181,285,172),(255,164,325,164,325,200,255,200))
clean((309,143,345,143,345,168,324,169,309,163),(318,140,350,140,350,185,318,185))
z=ndi.binary_dilation(poly((214,180,254,180,254,197,236,199,214,220),M)&(lum(M)>85)&(cold(M)>6)&~poly((200,194,226,194,213,212,200,220),M),iterations=1)
good=poly((236,194,276,192,276,222,238,220),M)&~z&(lum(M)<75)&(lum(M)>36); e=poly((205,181.5,222,181.5,222,186,205,186),M)&(lum(M)>25); M[e,:3]=I[e,:3]*np.minimum(1,18/np.maximum(lum(I)[e],1))[:,None]; M[...,:3][z]=SL.refill(M[...,:3],z,good,rng,tile=(6,6),pad=3,reach=60)[z]
M[bat]=I[bat]; kw=dict(H=2.0,rim=3.2,torn=.6,thin=.3,bump=.6,smooth=.5)
snow(M,(208,180,215,177,222,174.4,230,174.4,237,176.6,244,179,235,179.6,228,181,220,180.6),seed=3,clip=(200,160,250,160,250,180.5,200,184),**kw)
snow(M,(223,213,227,207.5,234,203,241,199.5,247,196.5,256,195.5,265,197,259,201,252,204.5,244,206,239,210,231,212.8),seed=5,**kw)
snow(M,(289,167,296,165.8,303,166.8,310,170,315,174,321,180,313,180,306,179,301,175,296,171),seed=6,**kw)
snow(M,(316,160.5,322,156.5,330,153.5,338,153,344,155.5,339,158.5,335,162,327,163.5,321,162.5),seed=8,**kw)
# rear roof
def back(p):
    q=poly(p,M); s=ndi.binary_dilation((lum(M)>72)&(cold(M)>3)&q,iterations=2)&q; J=I.copy(); bad=(cold(J)>7); 
    M[s]=J[s]; return s&bad
for p,src in [((499,67,512,67,518,88,518,92,508,90),(500,58,522,72,512,76,504,72)),((552,86,581,84,581,97,562,101,552,101),(566,86,592,84,592,100,568,100))]:
    s=back(p); s=ndi.binary_dilation(s,iterations=1); good=poly(src,M)&~s&(np.abs(cold(M))<9)&(lum(M)<75)
    M[...,:3][s]=SL.refill(M[...,:3],s,good,rng,tile=(8,8),pad=3,reach=40)[s]
snow(M,(503.8,74.5,508,77,511.5,80.5,514,84,517,89,511.5,87.5,508.5,85,506.5,81),seed=4,H=1.7,rim=3,torn=.45,thin=.3)
# side wall: scrape marks out, grey round fitting in
q=poly((338,277.5,350,269.5,372,259,372,306,338,307),M); g=q&(M[...,0]-M[...,2]<26)&(lum(M)>56); g=(ndi.binary_dilation(g,iterations=2)&q|poly((361,272,371,272,371,301,361,301),M)|poly((338,281,344,281,344,304.5,338,304.5),M)|poly((353,266,358,266,358,270,353,270),M))&~poly((330,276,339,274,339,320,330,320),M)
good=poly((340,272,388,250,388,290,340,312),M)&~g&(M[...,0]-M[...,2]>8)
M[...,:3][g]=SL.refill(M[...,:3],g,good,rng,tile=(12,20),pad=5,reach=50)[g]
h,w=M.shape[:2]; yy,xx=np.mgrid[:h*4,:w*4]/4.+.125; cx,cy=352.5,287.3
def plane(dx,dy): u=(xx-cx-dx)/.9; return np.hypot(u,(yy-cy-dy)+.46*(xx-cx-dx)),u,(yy-cy-dy)+.46*(xx-cx-dx)
r,u,v=plane(0,0); rb,_,_=plane(1.3,1.0); n=SL.noise(rng,r.shape,3)*2.2+SL.noise(rng,r.shape,14)*2.5
c=np.zeros(r.shape+(3,),np.float32); a=np.zeros(r.shape,np.float32)
def put(m,col): c[m]=col; a[m]=1
put(rb<12.7,(46,46,48))                                   # thickness of the flange, lower right
face=r<12.7; ang=(-u*.6-v*.8)/np.maximum(r,1)
put(face,(112,112,113)); c[face]+=(ang*16)[face,None]
e=face&(r>11.4); c[e]=(118+44*ang[e])[:,None]               # rounded outer edge
g1=(r<8.8)&(r>7.7); c[g1]=(92-34*ang[g1])[:,None]           # step to the inner ring
i1=r<=7.7; c[i1]=(120+10*ang[i1])[:,None]
hl=r<6.0; c[hl]=(30,30,32); t=(v+6)%4; s1=hl&(t<2.1); c[s1]=(98,98,100); s2=hl&(t<.8); c[s2]=(130,130,132)   # slats
sh=hl&((u*.6+v*.8)<-3.6); c[sh]*=.6
c+=n[...,None]*(a[...,None]); sd=np.clip(1-(plane(3,3)[0]-12)/3.5,0,1)*.45
D=SL.down(a)[...,None]; sd=SL.down(sd)[...,None]*(1-D)
M[...,:3]=M[...,:3]*(1-sd); M[...,:3]=M[...,:3]*(1-D)+SL.down(c*a[...,None])
Image.fromarray(M.round().clip(0,255).astype(np.uint8)).save(K+'_new.png')
