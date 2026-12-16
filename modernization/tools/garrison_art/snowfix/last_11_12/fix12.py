"""ABAN12_A0: chimney with a solid dark top and snow on the near ledge only; icicles that hang from the snow."""
from sheet import *
from scipy import ndimage as ndi
from PIL import ImageDraw
import snow_layer as SL
K='ABAN12_A0'; s=srcs(K); W=np.asarray(s['was']).astype(float); C=W[...,:3].copy(); al=W[...,3].copy(); h,w=al.shape; rng=np.random.default_rng(12); Z=SL.S
def poly(p,z=8):
    i=Image.new('L',(w*z,h*z)); ImageDraw.Draw(i).polygon([(x*z,y*z) for x,y in p],fill=255); return np.asarray(i.resize((w,h),Image.BOX))/255.
def put(m,c): C[:]=C*(1-m[...,None])+np.broadcast_to(c,C.shape)*m[...,None]
Y,X=np.mgrid[:h,:w]; on=al>0
# --- cap. Corners of its top: left, far, right, near
L,T,R_,N=(275.2,39.6),(297,28.2),(331.6,45.2),(310.3,56.2)
def mix(a,b,t): return (a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t)
g=SL.noise(rng,(h,w),.8)*3+SL.noise(rng,(h,w),2.4)*2.5
grey=lambda v,t=(1.,1.,1.02):(v+g)[...,None]*np.array(t)
big=[(270,39.6),(297,22),(338,45.2),(338,47),(310.3,56.2)]                          # top surface, over the old outline (cover stays as drawn)
top=poly(big)*(X<333)*~((X>327.5)&(Y<43)); put(top,grey(58))
far=poly([L,(297,24),(338,45),(331,46.6),(297,30.2),(276,41.4)])*(X<331)*~((X>327)&(Y<43)); put(far*.55,grey(88,(1.,.99,.97)))   # worn far edge catches a little light
c0=mix(mix(L,R_,.5),mix(T,N,.5),.5); inn=[mix(c0,p,.74) for p in(L,T,R_,N)]
e=ndi.gaussian_filter(poly(inn),.6); dg=((Y-32)/22).clip(0,1); put(e,(30-8*dg+g*.7)[...,None]*np.array([1,1,1.03]))      # filled flue: flat soot
# stone faces of the cap below the near edges, colours of the drawn cap
fl=poly([(275.2,39.6),(310.3,56.2),(310.3,60),(275.2,43.3)]); hole=((C[...,2]-C[...,0]>6)|(C.mean(-1)>150)); hole=ndi.binary_dilation(hole,iterations=1)
put(fl*hole,grey(118,(1.,.99,.97)))
fr=poly([(310.3,56.2),(331.6,45.2),(331.6,48.6),(310.3,60)]); put(fr*hole,grey(62))
lip=poly([(310,59.6),(331.5,48.4),(331.5,50),(310,61.4)]); put(lip*hole,grey(36))
bel=poly([(310.5,61.4),(331,50),(331,60),(310.5,66)])*((C[...,2]-C[...,0]>10)&(C.mean(-1)>45)); put(bel,grey(44))
bel=poly([(276,43.3),(310,60),(310,64),(276,47)])*((C[...,2]-C[...,0]>12)&(C.mean(-1)>110)); put(bel,grey(60))
# --- snow on the near ledge
m=SL.curve((280.5,41.6,286,43.6,290,45.2,294,46.2,298,47.6,302,50.6,306,52.2,310,52.2,314,50,318,48.8,322,47.4,326,45.8,330.5,44.6,327,47,323,49.6,320,52.6,317,55.2,313.5,56.6,310,58,306.5,56.6,303,54,299,53,295.5,51.8,292,48.6,287,45.6),w,h,Z)
d=(ndi.distance_transform_edt(m)-ndi.distance_transform_edt(~m))/Z; m=ndi.gaussian_filter(d,.5*Z)+.45*SL.noise(rng,m.shape,4*Z)+.25*SL.noise(rng,m.shape,2*Z)>0
lb,_=ndi.label(m); sz=np.bincount(lb.ravel()); sz[0]=0; m=lb==sz.argmax()
z=SL.solid(m,1.9,rng,rim=3); c,cov,sh=SL.render(m,z,rng); cov,sh,c=SL.down(cov),SL.down(sh),SL.down(c)
sh=sh*(1-cov)*(al/255); C*=1-sh[...,None]*np.array([1,.97,.9]); put(cov*(al>0),c)
# --- icicles: wall back, then new ones that start inside the snow
def cp(p,dx,dy): q=poly(p)>.5; y,x=np.nonzero(q); C[y,x]=W[y+dy,x+dx,:3]
cp([(197,108),(209.2,103.2),(209.2,118),(205,126),(201,126),(200,118),(197,118)],12,-6)
snowm=(W[...,:3].mean(-1)>195)&(W[...,2]-W[...,0]>14)
lb,_=ndi.label(snowm); sz=np.bincount(lb.ravel()); sz[0]=0; snowm=sz[lb]>200          # the roof snow only, not the old icicles
q=(poly([(261.5,116.5),(266,119.5),(270.2,126),(270.2,139),(261.5,139)])>.5)&~ndi.binary_dilation(snowm,iterations=1)&(W[...,:3].mean(-1)>120); y,x=np.nonzero(q); o=np.median(W[120:145,257:261,:3],(0,1))-np.median(W[116:136,206:215,:3],(0,1)); C[y,x]=W[y-3,x-55,:3]+o
def icicle(x0,y0,n,wd):
    k=8; v,u=np.mgrid[:h*k,:w*k]/k+.5/k; y0_=y0; sl=np.s_[int(y0-2)*k:int(y0+n+3)*k,int(x0-5)*k:int(x0+6)*k]; v,u=v[sl],u[sl]
    t=(v-y0)/n; hw=wd/2*(1-t.clip(0,1))**.65*(1+.12*np.sin(t*9+x0))+.15; q=(u-x0)/hw; a=((np.abs(q)<1)&(t>=0)&(t<=1))*1.
    val=np.interp(q,[-1,-.45,.2,1],[196,240,205,148]); box=lambda f:f.reshape(f.shape[0]//k,k,f.shape[1]//k,k).mean((1,3))
    A_=box(a); V=box(a*val)/np.maximum(A_,1e-4); z=np.s_[int(y0-2):int(y0+n+3),int(x0-5):int(x0+6)]; A_=A_*.93
    C[z]=C[z]*(1-A_[...,None])+A_[...,None]*V[...,None]*np.array([.93,1.,1.08]).clip(0,1.1)
for a in((204.6,101.5,22,3.2),(208.6,99.8,10,2.3),(201.4,103.2,7,2.)): icicle(*a)
for a in((265.2,116.5,20,3.2),(268.8,121.5,9,2.2)): icicle(*a)
def save():
    b=np.zeros((h,w),bool)
    for q in((273,26,334,66),(196,98,211,127),(260,112,273,142)): b[q[1]:q[3],q[0]:q[2]]=1
    O=np.asarray(s['was']); R=O.copy(); R[...,:3]=np.where((b&on)[...,None],C.round().clip(0,255),O[...,:3]).astype('uint8')
    Image.fromarray(R).save(G+f'trial/{K}_sn/master4x.png'); d=(R!=O).any(-1); print(K,'changed',d.sum(),'outside',(d&~b).sum(),'alpha same',(R[...,3]==O[...,3]).all())
if __name__=='__main__':
    save(); sheet(K,(266,18,342,78),12,'e.png',('spr','now'),2); sheet(K,(190,85,285,145),9,'f.png',('spr','now'),2)
