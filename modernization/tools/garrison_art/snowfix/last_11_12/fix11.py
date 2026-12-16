"""ABAN11_A0: porch, small dormer and upper left main roof get whole shingle rows, from one clean stretch of the main roof in _ice."""
from sheet import *
from scipy import ndimage as ndi
from PIL import ImageDraw
K='ABAN11_A0'; gf=ndi.gaussian_filter
s=srcs(K); W=np.asarray(s['was']).astype(float); I=np.asarray(s['ice']).astype(float)[...,:3]; C=W[...,:3].copy(); al=W[...,3]; h,w=al.shape
lum=lambda a:a@np.array([.3,.59,.11])
def nf3(a,m,sg): return np.dstack([nf(a[...,i],m,sg) for i in range(3)])
def poly(p):
    i=Image.new('L',(w*4,h*4)); ImageDraw.Draw(i).polygon([(x*4,y*4) for x,y in p],fill=255); return np.asarray(i.resize((w,h),Image.BOX))/255.
# shingle structure of the old drawing: brightness against its surroundings, stains and frost taken out
def nf(a,m,sg): return gf(a*m,sg)/np.maximum(gf(m,sg),1e-3)
roof=(poly([(252,36),(267,38),(330,68),(372,82),(331,90),(328,118),(336,124),(326,150),(284,128),(283,99),(238,108),(198,92)])>.99)*1.
Li=lum(I); lo=nf(Li,roof,3.2); hi=Li/np.maximum(lo,20); sd=np.sqrt(nf((hi-1)**2,roof,7)); S=1+(hi-1)*np.clip(.235/np.maximum(sd,.05),.8,1.7); S=S.clip(.4,1.45)
Lw=lum(C); grain=60*np.array([.955,1.,1.085])
def lay(m,S_,tone,tint=grain):
    L=(tone*S_)[...,None]*tint/ np.maximum(tint@np.array([.3,.59,.11]),1)[...,None]; C[:]=C*(1-m[...,None])+L*m[...,None]
Y,X=np.mgrid[:h,:w]
def snow(core=150,edge=100,r=1):
    b=ndi.binary_opening((Lw>core)&(al>200)); return b|(ndi.binary_dilation(b,iterations=r)&(Lw>edge))
# 1 main roof, upper left: the drawn rows back; where old stains hide them, the clean stretch 49 px further right (its joints fit: r .71)
def shift(dx,dy): return S[np.clip(Y+dy,0,h-1),np.clip(X+dx,0,w-1)]
a=poly([(250,39),(266,39),(266,62),(268,84),(262,101),(241,109),(226,101),(194,92),(194,84),(214,66),(233,46)]); a=gf(a,1.6)*a
st=poly([(190,94),(196,80),(214,64),(226,60),(238,66),(250,80),(262,94),(262,102),(240,112)])>.5
T=np.where(st,shift(49,-6),S); T=np.where(poly([(224,108),(230,97),(241,91),(249,90),(250,97),(242,110)])>.5,shift(43,-15),T)
tone=nf(Lw,roof*(Lw<110),6); m=a*~snow()*(al>250); lay(m,T,tone*.99,nf3(C,roof*(Lw<110),9))
# 2 porch: the whole plane from the clean stretch of the main roof, two whole-pixel shifts fitted to the porch's own rows (r .76)
P=poly([(200,114.5),(238,133),(241,134.5),(241,147.5),(269,161.5),(277,152),(331,178),(314,195),(187,132.6)])
wood=ndi.binary_opening((C[...,0]-C[...,2]>14)&(Lw>28))
v=Y-115-.49*(X-200)
Sa,Sb=shift(80,-55),shift(-9,-93); seam=np.zeros((h,w)); v=Y-115-.5*(X-200)+.3
for n in range(-1,7):                          # each course changes over where the two stretches agree best, along the joint direction
    q=np.floor(v/6)==n; r=[]
    for c in range(244,268):
        z=q&(np.abs(X+.65*(v%6)-c)<2.5); r.append((np.abs(Sa-Sb)[z].mean(),c))
    seam[q]=min(r)[1]; print('course',n,min(r))
T=np.where(X+.65*(v%6)<seam,Sa,Sb)
thin=ndi.binary_dilation(Lw>128)&(Lw>92)&(Y-163>.49*(X-246)-3)   # the thin run along the gutter stays
m=P*~snow(150,98,1)*~thin*~wood*(al>250); good=(P>.9)&(Lw<95)&~wood
t3=C[good].mean(0); m*=1-.0*m; porch=m
lay(m,T,np.full((h,w),lum(t3)*1.04)+.35*(nf(Lw,good*1.,9)-lum(t3)),t3)
# 3 small dormer: the same shingles mirrored, rows along its own ridge, joints along its rake; one step darker than the porch (shade side)
Q=poly([(248,111.5),(276.5,102),(278.5,102),(277.4,132),(275.2,131),(266.5,120.5),(258.5,111.8)])
xs=548-X; ys=np.round(Y+.33*(X-260)+.5*(xs-288)-38).astype(int)
T=S[ys.clip(0,h-1),xs.clip(0,w-1)]
m=Q*~snow(150,98,1); lay(m,T,np.full((h,w),lum(t3)*.86),t3*np.array([.98,1,1.03])); dorm=m
def save():
    box=np.zeros((h,w),bool)
    for q in((190,36,270,113),(184,112,334,198),(244,98,281,135)): box[q[1]:q[3],q[0]:q[2]]=1
    R=np.asarray(s['was']).copy(); R[...,:3]=np.where(box[...,None],C.round().clip(0,255),R[...,:3]).astype('uint8')
    Image.fromarray(R).save(G+f'trial/{K}_sn/master4x.png')
    d=(R!=np.asarray(s['was'])).any(-1); print(K,'changed',d.sum(),'outside',(d&~box).sum(),'alpha same',(R[...,3]==al).all())
if __name__=='__main__': save()
