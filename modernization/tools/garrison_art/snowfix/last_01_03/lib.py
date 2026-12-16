import sys; sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art')
import numpy as np, snow_layer as SL
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
G='F:/SUN-DEV/modernization/graphics/garrison_art/'; S4=SL.S
def load(d,K): return np.asarray(Image.open(G+d+K+'/master4x.png').convert('RGBA'),np.float32).copy()
def poly(p,M): return SL.poly([float(v) for v in p],M.shape[1],M.shape[0])
def soft(p,M): return SL.down(SL.poly([float(v) for v in p],M.shape[1],M.shape[0],S4).astype(np.float32))
def lum(M): return M[...,:3]@np.array([.3,.59,.11],np.float32)
def cold(M): return M[...,2]-M[...,0]
def snow(M,pts,H=3,rim=4,torn=.6,seed=1,ramp=None,clip=None,thin=0,bump=.4,smooth=.5,boost=None):
    """pts: outline through smooth curve; ramp=(x0,x1,dir): fade into the existing snow; thin: cover at the very edge lets the roofing through"""
    h,w=M.shape[:2]; rng=np.random.default_rng(seed); m=SL.curve(pts,w,h,S4)
    d=(ndi.distance_transform_edt(m)-ndi.distance_transform_edt(~m))/S4
    d=ndi.gaussian_filter(np.clip(d,-9,9),smooth*S4)+torn*(.55*SL.noise(rng,m.shape,6*S4)+.35*SL.noise(rng,m.shape,2.5*S4)); m=d>0
    l,n=ndi.label(m); sz=np.bincount(l.ravel()); sz[0]=0; m=l==sz.argmax()
    z=SL.solid(m,H,rng,rim=rim,bump=bump); c,cov,sh=SL.render(m,z,rng)
    if thin: cov=cov*np.clip(1-thin+thin*ndi.distance_transform_edt(cov>0)/S4/2.2,0,1)
    c,cov,sh=SL.down(c),SL.down(cov),SL.down(sh)
    if ramp: r=np.clip((np.arange(w)-ramp[0])/(ramp[1]-ramp[0]),0,1)[None]; cov=cov*r; sh=sh*r
    if clip is not None: q=soft(clip,M); cov*=q; sh*=q
    old=(lum(M)>120)&(cold(M)>0); sh=np.where(old,0,sh*(1-cov))
    M[...,:3]*=1-sh[...,None]*np.array([1,.97,.9],np.float32); M[...,:3]=M[...,:3]*(1-cov[...,None])+c*cov[...,None]
def icicle(M,x,y,L,w=2.4,k=1.0):
    a=np.zeros(M.shape[:2],np.float32); im=Image.new('L',(M.shape[1]*8,M.shape[0]*8),0)
    ImageDraw.Draw(im).polygon([((x-w/2)*8,(y-1)*8),((x+w/2)*8,(y-1)*8),((x+w*.28)*8,(y+L*.5)*8),((x+.2)*8,(y+L)*8),((x-.25)*8,(y+L)*8),((x-w*.3)*8,(y+L*.5)*8)],fill=255)
    a=np.asarray(im.resize((M.shape[1],M.shape[0]),4),np.float32)/255
    xx=np.arange(M.shape[1])[None]; t=np.clip((xx+.5-x)/w+.5,0,1)[...,None]; yy=np.clip((np.arange(M.shape[0])[:,None]-y)/L,0,1)[...,None]
    c=(np.array([196,206,222])*(1-t)+np.array([124,138,162])*t)*(1-.18*yy)
    e=(a*.86*k)[...,None]; M[...,:3]=M[...,:3]*(1-e)+c*e
def colfill(M,box,donor,only=None,rng=np.random.default_rng(3)):
    """upright boards: each column goes on from donor rows just below"""
    x0,y0,x1,y1=box
    for x in range(x0,x1):
        ys=[y for y in range(y0,y1) if only is None or only[y,x]]
        if not ys: continue
        b=max(ys)+1; v=np.median(M[b+donor[0]:b+donor[1],x,:3],0)
        for y in ys: M[y,x,:3]=v*(1+rng.normal()*.035)
