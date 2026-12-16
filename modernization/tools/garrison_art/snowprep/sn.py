"""sn.py KEY.. : wave 3800 owner-7 snow-prep. pre ops (table PRE) on the finished drawing -> work/<KEY>, then snow_layer.build (table LAY) -> G/trial/<KEY>_sn, then post ops (POST). master4x pixels."""
import sys,os,json,shutil
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art')
import snow_layer as SL, numpy as np, cv2
from PIL import Image,ImageDraw
from scipy import ndimage as ndi
T=SL.G+'trial/'; PRE={}; LAY={}; POST={}; BASE={}
Lw=np.array([.3,.59,.11],np.float32)
def poly(p,w,h): return SL.poly(p,w,h)
def soft(m,s=.7): return ndi.gaussian_filter(m.astype(np.float32),s)
_shape=SL.shape
def shape2(o,sp,w,h,rng):
    b=_shape(o,sp,w,h,rng)
    if not o.get('rag'): return b
    S=SL.S; r=o['rag']; d=(ndi.distance_transform_edt(b)-ndi.distance_transform_edt(~b))/S     # ragged, partly melted outline: fine bays of a pixel or two, never along a ruler
    b=d+r*(.8*SL.noise(rng,b.shape,3.0*S)+.45*SL.noise(rng,b.shape,1.2*S))-.35*r>0; lab,n=ndi.label(b); sz=np.bincount(lab.ravel()); sz[0]=0; return np.isin(lab,np.nonzero(sz>=.7*(4*S)**2)[0])
SL.shape=shape2
class X:
    def __init__(s,d):
        s.d=d; s.m=np.asarray(Image.open(d+'/master4x.png').convert('RGBA'),np.float32).copy(); s.A=np.asarray(Image.open(d+'/accent4x.png').convert('L'),np.float32).copy(); s.h,s.w=s.A.shape; s.C=s.m[...,:3]; s.al=s.m[...,3]; s.rng=np.random.default_rng(4); s.src=s.m.copy(); s.sA=s.A.copy()
    def P(s,p): return poly(p,s.w,s.h)
    def L(s): return s.C@Lw
    def cold(s): return s.C[...,2]-s.C[...,0]
    def save(s,d):
        os.makedirs(d,exist_ok=True); s.C[s.al<1]=0
        Image.fromarray(s.m.round().clip(0,255).astype(np.uint8)).save(d+'/master4x.png'); Image.fromarray(s.A.round().clip(0,255).astype(np.uint8)).save(d+'/accent4x.png')
        if not os.path.exists(d+'/fit.json') : shutil.copy(s.d+'/fit.json',d+'/fit.json')
    # ---- ops
    def blend(s,mask,new,sg=.6):
        e=np.clip(soft(mask,sg),0,1)[...,None]; s.C[...]=s.C*(1-e)+new*e
    def mirror(s,p,dirs=('d','u'),th=-4,sl=0,all=False,grow=2,src=None,lmin=62,near=False):
        """snow/haze pixels in p -> the same wall, mirrored along the boards (d = material taken from below, u above, r/l sideways along slope sl)."""
        q=s.P(p); bad=(s.cold()>th)&(s.L()>lmin)
        z=q&(s.A<30)&(np.ones_like(q) if all else ndi.binary_dilation(ndi.binary_opening(bad)|(bad&(s.L()>90)),iterations=grow))&~ndi.binary_dilation(s.A>8,iterations=2); 
        ok=(s.P(src) if src else q)&~z&(s.al>250)&(s.A<30)&~ndi.binary_dilation(s.A>30,iterations=2); yy,xx=np.mgrid[:s.h,:s.w]; new=s.C.copy(); todo=z.copy()
        for d in dirs:
            dy,dx={'d':(1,0),'u':(-1,0),'r':(sl,1),'l':(-sl,-1)}[d]
            best=np.zeros_like(yy); hit=np.zeros_like(todo)
            for n in range(1,90):
                Y,X_=np.round(yy+dy*n).astype(int),xx+round(dx*n); i=(Y>=0)&(Y<s.h)&(X_>=0)&(X_<s.w); Y=Y.clip(0,s.h-1);X_=X_.clip(0,s.w-1)
                g=todo&~hit&i&ok[Y,X_]; best[g]=n; hit|=g
            for k,mul in ((('e',1),) if near else (('m',2),('e',1))):
                n=best*mul+ (0 if mul==2 else 0); Y,X_=np.round(yy+dy*n).astype(int).clip(0,s.h-1),np.round(xx+dx*n).astype(int).clip(0,s.w-1)
                g=todo&hit&ok[Y,X_]; new[g]=s.C[Y[g],X_[g]]; todo&=~g
        if todo.any(): new=np.where(todo[...,None],cv2.inpaint(new.clip(0,255).astype(np.uint8),todo.astype(np.uint8),3,cv2.INPAINT_TELEA),new)
        s.blend(z&(s.al>0),new)
    def fleck(s,p,amt=.5,seed=1,sl=0,dens=None,hue=None):
        """red airbrush haze -> bare wood with hard flecks that follow single boards"""
        q=s.P(p)&(s.A<30)&(s.al>200); C=s.C; L=s.L(); r=C[...,0]/np.maximum(C[...,1],4); red=np.clip((r-1.28)/.5,0,1)*q*(L>14)
        hz=soft(red,5); wood=q&(r<1.3)&(r>1.02)&(L>25)&(L<120)
        W=C[wood].mean(0) if hue is None else np.array(hue,np.float32); W=W/(W@Lw)
        e=np.clip(soft((r>1.26)&q&(L>10)&(hz>.04),.8)*1.2,0,1)[...,None]; n=L*1.02; C[...]=C*(1-e)+e*n[...,None]*W
        g=np.random.default_rng(seed); yy,xx=np.mgrid[:s.h,:s.w]; bd=np.floor(xx/6.); per=g.normal(size=400)[(bd.astype(int))%400]
        f=ndi.gaussian_filter(g.normal(size=(s.h,s.w)),(3.4,1.1)); f/=f.std(); f2=ndi.gaussian_filter(g.normal(size=(s.h,s.w)),(1.1,.6)); f2/=f2.std()
        v=f+.5*per+.45*f2; k=q&(v>np.interp(np.clip(hz/.6,0,1),[0,.12,1],[9,2.2,1.15-amt]))&(L>26)
        k=ndi.binary_opening(k,structure=np.ones((2,1))); a=(soft(k,.35)*.8)[...,None]; C[...]=C*(1-a)+a*(np.clip(L*.62,14,70)[...,None]*np.array([2.05,.72,.5]))
    def cut(s,p,only=False):
        q=s.P(p)
        if only: q&=(s.cold()>-2)
        s.al[q]=0; s.A[q]=0
    def desat(s,p,tint=(1.0,1.,1.02),k=1.,th=6,lmax=255,dim=1.):
        """blue/lilac haze -> the neutral tone of the material"""
        q=s.P(p)&(s.A<30); L=s.L(); e=(np.clip((s.cold()-th)/10,0,1)*q*(L<lmax)*k); e=soft(e,.6)[...,None]; s.C[...]=s.C*(1-e)+e*(L*dim)[...,None]*np.array(tint,np.float32)
    def haze(s,p,tone=50,gain=1.,th=5,sg=3.2,tint=(1.02,1.,.98),keepL=255,hard=False,excl=None,grain=1.8):
        """frost cloud / airbrushed snow on roofing -> the plain material: tone + its own fine structure"""
        q=s.P(p)&(s.A<30)&(s.al>0); 
        if excl: q&=~s.P(excl)
        L=s.L(); c=ndi.gaussian_filter(L,sg); e=np.clip((s.cold()-th)/8,0,1)*q; e=np.maximum(e,ndi.binary_dilation((e>.5)&(L>110),iterations=2)*q); 
        if hard: e=q.astype(np.float32)
        e=np.clip(soft(e,.9),0,1)[...,None]; g=np.clip(tone+(L-c)*gain,10,tone*1.7)[...,None]; n=soft(s.rng.normal(size=L.shape),.6); n=n/n.std()*grain; n2=soft(s.rng.normal(size=L.shape),2.2); n=n+n2/n2.std()*grain*.5
        s.C[...]=s.C*(1-e)+e*(g*np.array(tint,np.float32)+n[...,None])
    def away(s,line,r,lo,hi):
        """crumbs along a pole: everything farther than r from its line, between rows lo and hi, goes"""
        x0,y0,x1,y1=line; yy,xx=np.mgrid[:s.h,:s.w]; d=np.hypot(x1-x0,y1-y0); D=np.abs((x1-x0)*(yy-y0)-(y1-y0)*(xx-x0))/d; q=(yy>=lo)&(yy<=hi)&(D<22)
        s.al[q]*=np.clip(r+.5-D[q],0,1)
    def back(s,p,d=None,only=None):
        """props taken back from the finished drawing"""
        k=os.path.basename(s.d)[:-3]; o=X(d or BASE.get(k,T+k+'_ice')); q=s.P(p)
        if only=='warm': q&=(o.cold()<only_lim)
        e=np.clip(soft(q,.4),0,1)[...,None]; s.C[...]=s.C*(1-e)+o.C*e; s.al[q]=o.al[q]; s.A[q]=o.A[q]
    def worn(s,cx,cy,rx,ry,col=(128,122,108),a=.6,seed=3,sl=-.5):
        """ragged patch of bare grey wood, broken by the boards"""
        g=np.random.default_rng(seed); yy,xx=np.mgrid[:s.h,:s.w]; v=yy-cy-sl*(xx-cx); d=1-np.hypot((xx-cx)/rx,v/ry); per=g.normal(size=400)[np.floor(xx/6.).astype(int)%400]
        f=ndi.gaussian_filter(g.normal(size=d.shape),(2.6,.9)); f/=f.std(); k=(d*2.2+f*.75+per*.35>.75)&(s.A<30); L=s.L(); e=(soft(k,.4)*a)[...,None]; s.C[...]=s.C*(1-e)+e*np.array(col,np.float32)*np.clip(L/62,.45,1.15)[...,None]
    def wallN(s,p,f=1.,tint=(1,1,1.02),k=.85,lim=150):
        """plaster or stone in neutral light: haze and rust cloud out, whole plane darker by f; snow on sills stays"""
        L=s.L(); q=s.P(p)&(s.A<30)&(s.al>200)&~ndi.binary_dilation((L>lim)&(s.cold()>14),iterations=1); e=np.clip(soft(q,.6),0,1)[...,None]; n=(L[...,None]*np.array(tint,np.float32))*k+s.C*(1-k); s.C[...]=s.C*(1-e)+e*n*f
    def beam(s,x0,y0,x1,y1,w=4.5,hgt=3.,top=(186,180,166),side=(98,90,78),seed=1):
        """a straight weathered timber lying on the ground"""
        d=np.hypot(x1-x0,y1-y0); ux,uy=(x1-x0)/d,(y1-y0)/d; nx,ny=(0,1)
        s.quad(side,(x0,y0,x1,y1,x1,y1+w*.8+hgt,x0,y0+w*.8+hgt),3); s.quad(top,(x0,y0,x1,y1,x1,y1+w*.8,x0,y0+w*.8),5)
        g=np.random.default_rng(seed)
        for i in range(5):
            a,b=sorted(g.uniform(0,1,2)); v=g.uniform(.15,.75)*w; s.quad([c*.72 for c in top],(x0+ux*d*a,y0+uy*d*a+v,x0+ux*d*b,y0+uy*d*b+v,x0+ux*d*b,y0+uy*d*b+v+.7,x0+ux*d*a,y0+uy*d*a+v+.5),2,a=.7)
        s.quad([c*.75 for c in side],(x0,y0,x0+1.3,y0+.4,x0+1.3,y0+w*.8+hgt,x0,y0+w*.8+hgt-.6),2)
    def fit(s,p,src,tone=.7,pad=7):
        """p gets the piece of `src` whose surroundings fit best (rows of shingles run on)"""
        q=s.P(p); g=s.P(src)&~q&(s.al>250)&(s.A<20); ys,xs=np.nonzero(q); y0,y1,x0,x1=ys.min()-pad,ys.max()+pad+1,xs.min()-pad,xs.max()+pad+1; ring=ndi.binary_dilation(q,iterations=pad)[y0:y1,x0:x1]&(~q&(s.al>250)&(s.L()<135))[y0:y1,x0:x1]; need=ndi.binary_dilation(q,iterations=2)[y0:y1,x0:x1].astype(np.float32)
        I=s.C.astype(np.float32); sc=sum(cv2.matchTemplate(I[...,c],I[y0:y1,x0:x1,c],cv2.TM_SQDIFF,mask=ring.astype(np.float32)) for c in range(3)); miss=cv2.matchTemplate((~g).astype(np.float32),need,cv2.TM_CCORR); sc[miss>.5]=1e12
        j=np.unravel_index(np.argmin(sc),sc.shape); 
        if sc[j]>1e11: print('fit: no piece',p); return
        new=s.C.copy(); pc=s.C[j[0]:j[0]+y1-y0,j[1]:j[1]+x1-x0]; off=(np.median(I[y0:y1,x0:x1][ring],0)-np.median(pc[ring],0))*tone; new[y0:y1,x0:x1]=pc+off; s.blend(q,new,.8)
    def planks(s,p,col,sl,pitch,grain=4.,vert=False):
        """plain boards along slope sl (or upright), with joints and grain"""
        S=4; yy,xx=np.mgrid[:s.h*S,:s.w*S].astype(np.float32)/S; u=(xx if vert else yy-sl*xx)/pitch; f=u-np.floor(u); per=s.rng.normal(size=900)[(np.floor(u).astype(int)+300)%900]
        v=1+.06*per-np.where(f<1./pitch,.36,0)+np.where((f>1./pitch)&(f<2./pitch),.10,0); v=v.reshape(s.h,S,s.w,S).mean((1,3)); g=s.rng.normal(size=v.shape); g=ndi.gaussian_filter(g,(2.4,.7) if vert else (.7,2.4)); g=g/g.std()*grain; q=s.P(p)&~ndi.binary_dilation(s.A>12,iterations=1); s.blend(q,np.array(col,np.float32)*v[...,None]+g[...,None],.5); s.al[q]=255
    def courses(s,p,sl,ch,ln,lean,k=1.,excl=None):
        """rows of shingles on a plain roof: straight rows, staggered joints, no two quite alike"""
        S=4; yy,xx=np.mgrid[:s.h*S,:s.w*S].astype(np.float32)/S; u=yy-sl*xx; row=np.floor(u/ch); fr=u-row*ch; r=(xx-lean*u)/ln+(row%2)*.5; col=np.floor(r); e=(r-col)*ln
        v=.88+.24*((np.sin(row*12.9898+col*78.233)*43758.5453)%1); v[fr>ch-1.1]*=.5; v[fr<.8]*=1.18; v[e<.7]*=.66; v=v.reshape(s.h,S,s.w,S).mean((1,3)); q=s.P(p)&(s.A<30)&(s.al>0)
        if excl: q&=~s.P(excl)
        e=soft(q,.5)[...,None]; s.C[...]=s.C*(1-e)+e*s.C*(1+k*(v[...,None]-1))
    def acc(s,p,grey):
        """whole plate surface in the house colour plane"""
        S=6; im=Image.new('L',(s.w*S,s.h*S),0); ImageDraw.Draw(im).polygon([v*S for v in p],fill=255); e=np.asarray(im,np.float32).reshape(s.h,S,s.w,S).mean((1,3))/255; g=soft(s.rng.normal(size=e.shape),.7); g=g/g.std()*4; s.C[...]=s.C*(1-e[...,None])+e[...,None]*(np.array([grey]*3)+g[...,None]); s.A[...]=s.A*(1-e)+255*e
    def win(s,x,y,w,h,sl=.5,fr=(88,76,52),snow=True):
        """small dark window in a wall of slope sl: frame, black pane, light edge; x,y = upper left corner"""
        P=lambda a,b,c,d:(a,y+b+sl*(a-x),c,y+b+sl*(c-x),c,y+d+sl*(c-x),a,y+d+sl*(a-x))
        s.quad(fr,P(x-1.4,-1.4,x+w+1.4,h+1.4),3); s.quad([c*.55 for c in fr],P(x-.2,-.2,x+w+.2,h+.2),2); s.quad((13,14,17),P(x+.6,.8,x+w-.2,h),1.5); s.quad([c*.8 for c in fr],P(x+w/2-.5,.6,x+w/2+.5,h),2)
        if snow: s.quad((206,216,230),P(x-1,h+.2,x+w*.8,h+1.5),2)
    def mend(s,p,r=3):
        q=s.P(p); i=ndi.distance_transform_edt(s.al<200,return_indices=True)[1]; b=s.C[i[0],i[1]].clip(0,255).astype(np.uint8); s.C[q]=cv2.inpaint(b,q.astype(np.uint8),r,cv2.INPAINT_TELEA)[q]
    def copy(s,p,dx,dy,f=1.,flip=None,alpha=False,noA=False):
        """the picture from (x-dx,y-dy) into p; flip = x axis for a mirrored copy"""
        q=s.P(p)
        if noA: u=ndi.binary_dilation(s.A>10,iterations=1); q&=~u&~np.roll(u,(dy,dx),(0,1))
        o=s.m.copy(); a=s.A.copy()
        if flip is not None: xx=np.arange(s.w); X_=(2*flip-xx).clip(0,s.w-1); o=o[:,X_]; a=a[:,X_]
        o=np.roll(o,(dy,dx),(0,1)); a=np.roll(a,(dy,dx),(0,1)); e=np.clip(soft(q,.5),0,1)[...,None]
        s.C[...]=s.C*(1-e)+o[...,:3]*f*e; s.A=s.A*(1-e[...,0])+a*e[...,0]
        if alpha: s.al[q]=o[...,3][q]
    def quad(s,col,p,grain=2.,over=False,a=1.):
        S=6; im=Image.new('L',(s.w*S,s.h*S),0); ImageDraw.Draw(im).polygon([v*S for v in p],fill=255); e=(np.asarray(im,np.float32).reshape(s.h,S,s.w,S).mean((1,3))/255*a)[...,None]
        n=soft(s.rng.normal(size=(s.h,s.w)),.7); n=n/n.std()*grain; na_=np.maximum(s.al[...,None]/255,e); cm=np.where(na_>0,np.clip(e/np.maximum(na_,1e-3),0,1),0); s.C[...]=s.C*(1-cm)+cm*(np.array(col,np.float32)+n[...,None]); na=np.maximum(s.al,e[...,0]*255); s.al[...]=na; s.A*=1-e[...,0]
    def ice(s,x,y,n,lit=1.):
        v,u=np.mgrid[int(y)*6:int(y+n+2)*6,int(x-6)*6:int(x+7)*6]/6+1/12
        t=(v-y)/n; hw=np.clip(1.7+n*.075,1.9,4)/2*(1-t.clip(0,1))**.72*(1+.1*np.sin(t*n*.75+x))+.22; q=(u-x-.25*np.sin(t*2.2+x))/hw
        val=150+90*np.exp(-((q+.5)/.3)**2)-38*np.exp(-((q-.15)/.35)**2)+26*np.exp(-((q-.72)/.2)**2)+30*(t>.86)
        f_=(.5+.38*np.abs(q)**1.5+.2*np.exp(-((q+.5)/.3)**2)).clip(0,.95)*((np.abs(q)<1)&(t>=0)&(t<=1)); sh=(f_.shape[0]//6,6,f_.shape[1]//6,6)
        E=f_.reshape(sh).mean((1,3)); V=(f_*val).reshape(sh).mean((1,3))/np.maximum(E,1e-4)*lit; y0,x0=int(y),int(x-6); z=np.s_[y0:y0+E.shape[0],x0:x0+E.shape[1]]
        s.C[z]=s.C[z]*(1-E[...,None])+(E*V)[...,None]*np.array([.94,1.,1.06]); s.al[z]=np.maximum(s.al[z],E*255)
    def dim(s,p,f): e=soft(s.P(p),.7)[...,None]; s.C[...]=s.C*(1-e*(1-f))
def run(o,ops):
    for op in ops: getattr(o,op[0])(*op[1], **(op[2] if len(op)>2 else {}))
def main(k):
    b=BASE.get(k,T+k+'_ice'); w=HERE+'/work/'+k; o=X(b); run(o,PRE.get(k,[])); o.save(w)
    SL.LAYER[k]=dict(dict(base=w,ice=b),**LAY[k]); SL.build(k); d=T+k+'_sn'; o=X(d); run(o,POST.get(k,[])); o.save(d); f=json.load(open(d+'/fit.json')); f['snow_layer']=dict(base=b); json.dump(f,open(d+'/fit.json','w'))
for f in sorted(os.listdir(HERE)):
    if f.startswith('k') and f.endswith('.py'): exec(open(HERE+'/'+f,encoding='utf8').read())
if __name__=='__main__': [main(k) for k in sys.argv[1:]]
