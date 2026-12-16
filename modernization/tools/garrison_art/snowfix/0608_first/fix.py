import sys,os,json,copy; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE); sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art/snowprep')
import base, snow_layer as SL, numpy as np, cv2, shutil
from PIL import Image
from scipy import ndimage as ndi
import sn
SL.G=HERE+'/g/'; S=4
G0='F:/SUN-DEV/modernization/graphics/garrison_art/'; OLD=G0+'superseded/snow_before_fix/'
LW=np.array([.3,.59,.11],np.float32)
def load(d): return sn.X(d)
def lay(x,adds,seed=1,H=3,rim=4,smooth=1.,torn=.8,rag=0,bump=.5,und=0,us=6,eave=None,boost=.4,clip=None,keep=None,thin=0,gain=1.,smin=1,subs=(),shadow=1.,veto=None):
    """settled snow from hand curves; thin = width (px) of the upper edge where the roofing shows through"""
    rng=np.random.default_rng(seed); h,w=x.h,x.w
    m=sn.shape2(dict(thr=None,add=adds,sub=subs,smooth=smooth,torn=torn,rag=rag,min=smin),None,w,h,rng)
    z=SL.solid(m,H,rng,eave,rim=rim,bump=bump,boost=boost); d=ndi.distance_transform_edt(m)/S
    if und: z=np.where(m,np.maximum(z+und*SL.noise(rng,m.shape,us*S)*np.clip(d/7,0,1),.1),0)
    c,cov,sh=SL.render(m,z,rng,gain=gain)
    if thin:     # distance to the upper outline, measured straight up
        yy=np.arange(h*S)[:,None]*np.ones((1,w*S)); top=np.where(cov>0,yy,np.inf); up=np.zeros_like(yy); run=np.zeros(w*S)
        for r in range(h*S): run=np.where(cov[r]>0,run+1,0); up[r]=run/S
        up+=1.6*SL.noise(rng,m.shape,3*S); L=ndi.zoom(x.L(),S,order=1); loc=ndi.gaussian_filter(L,4*S); rel=(L-loc)/12      # joints are dark: they stay longest
        cov=cov*np.clip(up/thin*1.5+.25*rel-.1,0,1)
    cov,sh,c=SL.down(cov),SL.down(sh),SL.down(c); v=np.zeros((h,w),np.float32)
    if keep: v=np.clip(ndi.gaussian_filter(SL.down(np.any([SL.poly(p,w,h,S) for p in keep],0)),.3),0,1)
    if veto is not None: v=np.maximum(v,veto)
    e=np.clip(cov*(1-v),0,1); sh=np.clip(sh*(1-v)*shadow,0,1)*(1-e)
    if clip: l=SL.down(SL.poly(clip,w,h,S)); e=e*l; sh=sh*l
    a=x.al/255; x.C[...]*=1-sh[...,None]*np.array([1,.97,.9],np.float32); na=e+a*(1-e); x.C[...]=(c*e[...,None]+x.C*(a*(1-e))[...,None])/np.maximum(na,1e-3)[...,None]; x.al[...]=na*255; x.A*=1-e
def matt(x,p):
    """glassy cyan snow -> matt snow, same outline: off-white top, blue-grey lower side"""
    cold=x.cold(); k=ndi.gaussian_filter(np.clip((cold+1)/9,0,1)*x.P(p)*(x.A<40)*(x.L()>90),.25)
    b=ndi.gaussian_filter(k,1.3); v=np.clip(-(ndi.sobel(b,0)*-.5+ndi.sobel(b,1)*-.15)*.55,-.5,.4); g=np.random.default_rng(3); n=SL.noise(g,k.shape,1.6)*.03
    c=np.stack([np.interp(v+n+.02,SL.RAMP_X,SL.RAMP_C[:,i]) for i in range(3)],-1); x.C[...]=x.C*(1-k[...,None])+c*k[...,None]
def finish(k,new,boxes):
    old=load(OLD+k+'_sn'); q=np.zeros((old.h,old.w),bool)
    for p in boxes: q|=SL.poly(p,old.w,old.h)
    dd=np.abs(new.m-old.m).max(-1)>1.5; print(k,'changed px inside',(dd&q).sum(),'; dropped outside',(dd&~q).sum())
    edge=q&~ndi.binary_erosion(q); ys,xs=np.nonzero(edge&(np.abs(new.m-old.m).max(-1)>12)); print(' box-edge differences',list(zip(xs.tolist(),ys.tolist()))[:40])
    r=np.where(q[...,None],new.m,old.m).round().clip(0,255).astype(np.uint8); r[r[...,3]==0]=0; o=old.m.round().astype(np.uint8); r[~q]=o[~q]
    d=HERE+'/out/'+k+'_sn'; os.makedirs(d,exist_ok=True); Image.fromarray(r).save(d+'/master4x.png'); [shutil.copy(OLD+k+'_sn/'+n,d+'/'+n) for n in ('accent4x.png','fit.json')]
def a06():
    k='ABAN06_A0'; x=load(HERE+'/n0_'+k); rng=np.random.default_rng(7)
    for p in ((197,141,208,141,230,159,230,163,196,148),(247,164,252,164,262,175,262,180,247,172),(262,174,270,176,282,186,282,190,262,181)): matt(x,p)
    L=x.L(); ln=x.P((317,163,317,160,331,148,334,150,334,153,322,164))&(L>ndi.median_filter(L,7)+9)&(L>52)&(x.C[...,0]-x.C[...,2]<14); ln&=~x.P((300,140,319,155,320,157,319,161,300,161)); print('line px',ln.sum())
    e=np.clip(ndi.gaussian_filter(ndi.binary_dilation(ln).astype(np.float32),.45)*1.1,0,1)[...,None]; x.C[...]=x.C*(1-e)+e*np.stack([ndi.median_filter(x.C[...,c],7) for c in range(3)],-1)*.72
    ev=lambda X:211-(X-309)*.489
    up=[(466,7),(456,12),(444,13),(432,9),(418,6),(406,9),(394,13),(382,17),(370,15),(358,12),(346,10),(334,13),(322,19),(312,21)]
    lo=[(320,.8),(334,1.5),(350,.2),(366,1.4),(384,1),(400,-.6),(416,.6),(432,1.2),(448,.2),(462,.4)]
    p=[476,129]+[v for X,h_ in up for v in (X,ev(X)-h_)]+[302,184,294,176,288,169,283,163.5,285.5,172,291,185,300,199,308,210.5]+[v for X,o_ in lo for v in (X,ev(X)+o_)]
    lay(x,[p],seed=3,H=3.1,rim=4.5,smooth=1.1,torn=1.1,rag=.7,bump=.7,und=.5,eave=(309,211,476,129),boost=.35,thin=6)
    lay(x,[(379,64,386,59,393,56.5,399,55,404,51,409,47,416,44.5,414,49,409,52.5,404,56,397,58.5,391,61,385,62)],seed=5,H=1.9,rim=3,smooth=.6,torn=.5,rag=.5)
    lay(x,[(248,122,252,117.5,256,116.5,260,113,265,113.5,272,109.5,270,114,266,115.5,262,119.5,256,119.5)],seed=6,H=1.9,rim=3,smooth=.6,torn=.5,rag=.5,thin=0)
    lay(x,[(271,75.5,278,74.8,284,75.2,292,75.8,299,76.8,306,78.4,299,78.8,292,78.6,286,80.4,280,79.6,271,80)],seed=7,clip=(274.9,60,320,60,320,95,274.9,95),H=1.1,rim=2,smooth=.4,torn=.3,rag=.4,keep=[(250,60,277.2,60,277.2,74.6,275.2,76,275.2,92,250,92)])
    finish(k,x,[(262,141,272,139,310,168,352,164,380,148,440,118,470,108,492,108,492,136,400,178,350,204,308,216,303,212,262,146),(371,68.5,371,40,420,40,420,66,386,68.5),
        (246,107,274.6,106,274.6,121,262,126,246,126),(271,70,310,70,310,90,271,90),(196,140,230,140,230,164,196,164),(246,162,283,162,283,192,262,182,246,174),(315,166,315,158,328,147,336,147,336,154,322,167)])
def a08():
    k='ABAN08_A0'; from snow_layer import LAYER
    n=load(HERE+"/n0_"+k); g=dict(globals(),x=n,k=k,LAYER=LAYER); exec(open(HERE+"/a08.py").read(),g)
    finish(k,n,g["boxes"])
if __name__=='__main__': [globals()[a]() for a in sys.argv[1:]]
