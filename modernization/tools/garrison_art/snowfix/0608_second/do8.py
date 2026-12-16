import fix as F, base, numpy as np, cv2, shutil, copy; from scipy import ndimage as ndi
CA=(62,69,80); CB=(96,107,124)
SL=F.SL; S=4; T=F.G0+'trial/'
k='ABAN08_A0'; x=F.load(F.HERE+'/start08'); u=F.load(F.HERE+'/u08'); n0=F.load(F.HERE+'/n0_'+k); ice=F.load(T+k+'_ice'); oA=x.A.copy(); w8=np.load('w08.npy'); H,W=x.h,x.w
def aa(p): return SL.down(SL.poly(p,W,H,S))
def put(o,e): e=e[...,None]; x.m[...]=x.m*(1-e)+o.m*e
_solid=SL.solid
def calm(mask,H_,rng,eave=None,**q):        # same body, but no ribs running down from every notch of the outline
    z=_solid(mask,H_,rng,eave,**q); d=ndi.distance_transform_edt(mask)/S
    for sg in (2.2,4.5):
        m=mask.astype(np.float32); b=ndi.gaussian_filter(z,sg*S)/np.maximum(ndi.gaussian_filter(m,sg*S),1e-3); e=np.clip((d-.8*sg*.6)/(sg*.9),0,1); z=z*(1-e)+b*e
    return np.where(mask,z,0)
RC=(341,28,510,106,341,191,172,111)
# 1 joint of the front left parapet, pale spot off
q=aa((207,124.5,214,126.5,214.6,130.4,211,130.6,207,128)); src=np.roll(n0.m,(8,3),(0,1)); x.C[...]=x.C*(1-q[...,None])+src[...,:3]*q[...,None]
from PIL import Image,ImageDraw
im=Image.new('L',(W*S,H*S),0); ImageDraw.Draw(im).line([v*S for v in (205.5,124.9,218,131.1,232,138.1,244,144.2,252,148)],fill=255,width=5); e=ndi.gaussian_filter(SL.down(np.asarray(im)/255.),.35)*.62*(1-aa((190,100,204.6,100,204.6,128,190,128))); snow=(x.L()>120)&(x.P((248,130,270,130,270,160,248,160))); e*=~ndi.binary_dilation(snow); x.C[...]=x.C*(1-e[...,None])+e[...,None]*np.array([27,28,32],np.float32)
# 2 rear left run: same layer, its upper end tapers
src=copy.deepcopy(SL.LAYER[k]); a=list(src['snow'][0]['add'][0]); i=a.index(290); assert a[i:i+10]==[290,48,312,36,317,46,304,57,288,65]
a[i:i+10]=[290,48,306,37,321,30,321,37.6,313,44.4,307,49.6,300,53.6,296,58.4,288,64.6]; o=dict(src['snow'][0]); o['add']=[a]+o['add'][1:]; src['snow']=[o]
G=SL.G; SL.LAYER['t8']=src; import json; SL.solid=_solid
_json=json.load; SL.build.__globals__['LAYER']['t8']=src; SL.build('t8'); SL.G=G; t=F.load(G+'trial/t8_sn')
q=aa((281,30,345,12,345,62,300,66,281,74)); t0=n0.C.copy()
im=Image.new('L',(W*S,H*S),0); ImageDraw.Draw(im).line([v*S for v in (284,57.3,309,45)],fill=255,width=9); free=ndi.gaussian_filter((np.abs(t.m-n0.m).max(-1)<14).astype(np.float32),.4); e=SL.down(np.asarray(im)/255.)*(n0.L()>62)*free; e=np.clip(ndi.gaussian_filter(e,.45)*1.5,0,1)*free; put(t,q)
SL.solid=calm
# 3 patches without flutes: same outlines as before
def relay(box,*a,**q_):
    q=aa(box); put(n0,q); F.lay(x,*a,**q_)
back=dict(seed=5,H=4.6,rim=4.5,smooth=2,torn=.5,bump=.4,clip=RC)
relay((346,28,440,70,440,79,384,79,346,56),[(354,34,385,48,415,62,427,68.5,435,74,425,73.5,417,71.5,410,73.5,402,74.5,395,73,388,70,374,62,361,53)],**back)
q=aa((248,152,262,138,278,130,306,130,312,141,330,146,346,164,370,166,392,164,392,168,341,194)); put(n0,q)
F.lay(x,[(252,152.5,258,148,267,147,273,142,281,139,289,137,296,139.5,302,144,309,147,316,151,322,157,331,161,337,167,345,171,352,173,362,173,372,171,383,167.5,374,176,360,184,349,192,341,196,334,194,322,189,308,183,296,177,284,171,270,164,260,158.5)],
    seed=12,H=5.0,rim=7.5,smooth=1.8,torn=1.2,rag=.6,bump=.45,und=.3,us=22,gain=1.25,clip=RC)
q=aa((308,64,362,64,384,72,384,78,392,86,392,92,386,94,350,102,330,96,308,84)); put(n0,q)
F.lay(x,[(321,80,327,76,335,74.5,343,71,351,71,358,73,366,73.5,372,77,379,81.5,386,86.5,389.5,89.5,383,89,376,88.5,370,90.5,364,92.5,355,95,347,92.5,340,87.5,331,85)],seed=14,H=3.8,rim=7,smooth=1.6,torn=.9,rag=.3,bump=.35,und=.2,us=18,gain=1.25)
SL.solid=_solid
# 4 ground: flat, runs out
def flat(adds,seed,fade,up,rag=.9,torn=.6,smooth=.5,veto=0,dark=0):
    """flat cover: no body, no shaded side; `up` = direction (dx,dy) to the building, where it thins out over `fade` pixels"""
    rng=np.random.default_rng(seed); m=F.sn.shape2(dict(thr=None,add=adds,smooth=smooth,torn=torn,rag=rag,min=.05),None,W,H,rng); n=lambda s:SL.noise(rng,m.shape,s*S)
    acc=np.zeros(m.shape,np.float32); 
    N=int(fade*S)
    for i in range(1,N+1,2): acc+=np.roll(m,(round(-up[1]*i),round(-up[0]*i)),(0,1))
    thick=np.clip(acc/max(N/2,1)+.3*n(2.2)*(acc<N/2-.5)+.12*n(.9),0,1) if fade else m.astype(np.float32)
    cv=m*np.clip(thick*1.25,0,1); tone=n(5)*2.6+n(1.5)*1.6; c=np.stack([np.full(m.shape,v,np.float32) for v in (214,223,237)],-1)+tone[...,None]-(1-np.clip(thick,0,1))[...,None]*np.array([26,22,14])
    e=SL.down(cv); C=SL.down(c*cv[...,None])/np.maximum(e,1e-3)[...,None]; e=e*(1-veto); al=x.al/255; na=e+al*(1-e); x.C[...]=(C*e[...,None]+x.C*(al*(1-e))[...,None])/np.maximum(na,1e-3)[...,None]; x.al[...]=na*255; return e
# left
put(u,x.P((205,312,216,312,222,314,236,312,262,328,268,335,275,337,291,344,291,372,255,372,205,350)).astype(np.float32))
crate=SL.down(SL.poly((261,346.3,275,339.6,289.6,346.8,289.6,364,275,371.5,261,364),W,H,S)); vl=np.clip(np.maximum(w8*(np.arange(W)[None]<300),crate),0,1)
flat([(213,320,217,320,221,322,226,323.6,231,325,236,325.6,241,327.2,246,330.4,250,330.4,255,332.4,259,333,263,337.6,268,341,267,346,262,342.6,257.6,339.4,252,338.6,246,337.4,241,335.4,236.4,334.4,232,333,227,331.2,222,329.4,217.4,326.6)],61,4.5,(.35,-.94),rag=.9,veto=vl)
flat([(229,333.2,233,333.6,237,335.4,234,335.6)],62,0,(0,-1),rag=.4,veto=vl); flat([(247,338.4,251,339.2,255,341.4,250.6,340.8)],63,0,(0,-1),rag=.4,veto=vl)
# right
D=(360,360,374,351,405.6,335,409,346,374,368,360,368); R=x.P((368,366,374,362.5,400,349,407,340,447,318,449,331,400,374,380,372))&~((x.P((440,300,480,300,480,345,440,328)))&(x.cold()<-6)); 
keepC=x.m.copy(); x.m[R]=u.m[R]
ac=oA/255.; dr=x.P(D); full=(oA>245); ii=ndi.distance_transform_edt(~full,return_indices=True)[1]; door=ice.C[ii[0],ii[1]]
near=dr&~full&(ndi.binary_dilation(full,iterations=2)); x.al[near&(x.al<250)]=0
bag=np.clip(ndi.gaussian_filter((((ice.cold()<-9)&(ice.L()>24)&(ice.al>200)|x.P((366,366,374,366,378,372,366,372))&(ice.al>200))&(np.arange(W)[None]<372+14)&(np.mgrid[:H,:W][0]>361)).astype(np.float32),.35)*1.3,0,1)
old=F.load(F.OLD+k+'_sn'); bg2=np.clip(ndi.gaussian_filter(ndi.binary_opening((old.cold()<-9)&(old.al>200)&(old.L()>24)&(np.arange(W)[None]>436)).astype(np.float32),.35)*1.3,0,1)
e=flat([(371,361,377,358,384,354.4,392,350,400,346,406,342,411,340,415,336.4,420,335.2,425,332.2,429,328.6,434,328.2,438,325.8,442,323.4,447,322,448,325.4,444,327.6,439.6,331.6,435.4,332.4,431,336.8,427,338,422.6,342.8,416.4,344.2,411.4,349.2,406.4,353.4,401,356,396,357.4,391,360.8,386,362.6,382.4,366.4,378,369.6,371,368)],71,2.4,(.1,-1),rag=.9,smooth=.6,torn=.7,veto=np.maximum(bag,bg2))
flat([(383,367.6,387,365.6,391,364.4,387.4,367)],72,0,(0,-1),rag=.35); flat([(411.4,352.6,415,350.2,419,348.4,415.6,351.4)],73,0,(0,-1),rag=.35)
fb=ndi.gaussian_filter(SL.down(SL.poly((374,350,406.5,335,447,314.6,447,322.4,429,331,406.5,342.6,374,360),W,H,S)),1.8); q=aa((370,340,447,310,449,331,400,374,370,374))*(x.cold()>5)*(x.L()>120)*(1-np.maximum(bag,bg2)); x.C[...]=x.C*(1-(np.clip(fb*1.1,0,.5)*q)[...,None]*np.array([.62,.55,.42]))
# door foot: plate ends along its own edge, thin dark joint, snow below
b=ac*dr; z=dr&(ndi.binary_dilation(full,iterations=3))&(np.mgrid[:H,:W][0]>342); js=np.clip(ndi.gaussian_filter(np.roll((ac>.5).astype(np.float32),1,0),.5),0,1)*.5*(1-b)*z; x.C*=(1-js)[...,None]
low=z&~full|z&(np.abs(x.C-ice.C).max(-1)>0)&full; col=np.where(full[...,None],ice.C,door); bb=(b*low)[...,None]; x.C[...]=x.C*(1-bb)+col*bb; x.al[...]=np.maximum(x.al,bb[...,0]*255)
# 5 wire rest at the bag end: the bag's own shade, outline closed
q=x.P((456.6,329.8,460.6,328.4,461.6,333.2,458.6,337.6,456.2,336.4))&((x.cold()>-6)); out=x.P((457.4,335.4,470,329.6,470,345,452,345,455.6,336.6)); gd=(x.al>240)&~ndi.binary_dilation(q)&x.P((448,326,470,326,470,336,448,338)); i2=ndi.distance_transform_edt(~gd,return_indices=True)[1]; fill=ndi.gaussian_filter(x.C[i2[0],i2[1]],(.7,.7,0))@F.LW; fill=(fill*.75)[...,None]*np.array([1.2,1.,.62]); x.C[q]=fill[q]
green=x.P((455.5,332,464,330,464,342,455.5,342))&((x.C[...,1]>x.C[...,0]+1)|(x.al<200)&(out)); x.al[green]=0
# 6 doubled icicle: lower part anew
p=(423.8,299.5,434.5,299.5,434.5,317,423.8,317); q=x.P(p)&(x.L()>0); yy,xx=np.mgrid[:H,:W]; L=x.L(); s1=np.roll(x.C,(-3,6),(0,1)); lf=x.C[yy,np.full_like(xx,424)]; rt=x.C[yy,np.full_like(xx,434)]; t_=np.clip((xx-424)/10.,0,1)[...,None]; bgc=lf*(1-t_)+rt*t_
# shutter rows slope up to the right: take both sides along the slope
def samp(Y,X_): return np.stack([ndi.map_coordinates(x.C[...,c],[Y,X_],order=1,mode='nearest') for c in range(3)],-1)
l2=samp(yy+.5*(xx-423.5),np.full(xx.shape,423.5)); r2=samp(yy-.5*(434.8-xx),np.full(xx.shape,434.8)); bgc=l2*(1-t_)+r2*t_; m=np.clip(ndi.gaussian_filter(q.astype(np.float32),.4),0,1)*q; x.C[...]=x.C*(1-m[...,None])+bgc*m[...,None]
v,uu=np.mgrid[299*6:314*6,422*6:437*6]/6+1/12; tt=(v-299)/13.2; cx=429.35+.25*np.sin(tt*2.5); hw=1.75*(1-tt.clip(0,1))**.75+.2; r=(uu-cx)/hw; f=(np.abs(r)<1)*(tt<=1)*(.72+.2*np.abs(r)); val=104+62*np.exp(-((r+.5)/.32)**2)-26*np.exp(-((r-.2)/.35)**2)+12*np.exp(-((r-.75)/.2)**2); sh=(15,6,15,6)
E=f.reshape(sh).mean((1,3)); V=(f*val).reshape(sh).mean((1,3))/np.maximum(E,1e-4); zz=np.s_[299:314,422:437]; x.C[zz]=x.C[zz]*(1-E[...,None])+(E*V)[...,None]*np.array([.94,1.,1.07])
# 7 blue scribble on the snow inside the opening
e=ndi.gaussian_filter(aa((462,299.5,466,292,474,285.5,482,281.2,490,281.6,498,282.4,501,287,486,296,466,303)),.5)*np.clip((x.cold()+9)/7,0,1)
t_=np.clip((xx-464)/34.,0,1)[...,None]; n=SL.noise(np.random.default_rng(3),(H,W),3)[...,None]*1.5+SL.noise(np.random.default_rng(4),(H,W),.8)[...,None]*1.; sc_=np.clip((xx-462)/7.,0,1); e=(ndi.gaussian_filter(e,.4)*sc_)[...,None]
x.C[...]=x.C*(1-e)+e*(np.array(CA,np.float32)*(1-t_)+np.array(CB,np.float32)*t_+n)
x.A[...]=oA; x.save('out08')
