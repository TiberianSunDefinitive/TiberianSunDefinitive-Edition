"""Last snow repairs on ABAN05/07/10: always starts from superseded/snow_before_last/<KEY>_sn and writes trial/<KEY>_sn/master4x.png only. master4x pixels."""
import sys,numpy as np
from PIL import Image,ImageDraw
from scipy import ndimage as ndi
T='F:/SUN-DEV/modernization/tools/garrison_art'; sys.dont_write_bytecode=True; sys.path[:0]=[T,T+'/snowprep']
import snow_layer as SL, sn
S=SL.S; G=SL.G
rd=lambda p:np.asarray(Image.open(p+'/master4x.png').convert('RGBA'),np.float32).copy()
def aa(p,w,h): return SL.down(SL.poly(p,w,h,S).astype(np.float32))
def cv(p,w,h): return SL.down(SL.curve(p,w,h,S).astype(np.float32))
def over(M,c,e):
    e=np.clip(e,0,1); a=M[...,3]/255; n=e+a*(1-e)
    M[...,:3]=(c*e[...,None]+M[...,:3]*(a*(1-e))[...,None])/np.maximum(n,1e-3)[...,None]; M[...,3]=n*255
def snow(M,pts,H,rim,seed=3,lim=None,shk=1.,jit=.25):
    h,w=M.shape[:2]; r=np.random.default_rng(seed); m=SL.curve(pts,w,h,S)
    d=(ndi.distance_transform_edt(m)-ndi.distance_transform_edt(~m))/S; m=d+jit*(SL.noise(r,m.shape,3.5*S)+.4*SL.noise(r,m.shape,1.5*S))>0
    c,cov,sh=SL.render(m,SL.solid(m,H,r,rim=rim,bump=.3),r); c,cov,sh=map(SL.down,(c,cov,sh))
    if lim is not None: cov=cov*lim; sh=sh*lim
    sh=sh*(1-cov)*shk; M[...,:3]*=1-sh[...,None]*np.array([1,.97,.9],np.float32); over(M,c,cov)
def fill(M,hole,src,seed=2,**k):
    n=SL.refill(M[...,:3].copy(),hole.copy(),src&~hole,np.random.default_rng(seed),**k); e=np.clip(ndi.gaussian_filter(hole.astype(np.float32),.5)*1.15,0,1)[...,None]
    e=np.where(hole[...,None],1,e*(M[...,3:]>250)*0); M[...,:3]=M[...,:3]*(1-e)+n*e
def a05(M,I):
    h,w=M.shape[:2]
    for y in range(109,129): M[y,122,:3]=(M[y,121,:3]+M[y,123,:3])/2          # hairline
    L=M[...,:3]@sn.Lw
    # roof top: bare shingles again, then a thin uneven run that follows the ridge down to the right
    q=SL.poly((130,24,192,24,192,33,130,33),w,h)&(np.abs(M[...,:3]-I[...,:3]).sum(-1)>0)&ndi.binary_dilation(L>90,iterations=3); M[q,:3]=I[q,:3]
    M[:23,130:192]=0; M[23,133:189,:3]=(41,42,45); M[23,134:187,3]=128; M[24,134:188,:3]=(43,44,47); M[25,134:190,:3]=M[25,134:190,:3]*.6+np.array((41,42,45))*.4
    snow(M,(151,25.6,160,24.4,170,23.6,179,22.9,188,23.6,196,27,206,32.2,199,30.8,192,29.6,186,29.3,179,27.4,171,27.6,162,26.2),1.5,3,seed=5)
    # patch above the eaves: refilled and laid again with a tapering end
    old=ndi.binary_dilation(SL.poly((111,84,159,84,159,118,140,118,111,96),w,h)&(L>84),iterations=3)&SL.poly((108,84,118,85,135,92.5,150,99,161,108,161,119.5,141,117,112,100),w,h)
    roof=SL.poly((100,60,158,78,178,100,215,116,200,119,165,116,150,119,128,108,112,98,92,96),w,h)&(L<84)&(M[...,3]>250)
    fill(M,old,roof)
    snow(M,(113.5,89,118,90.2,124,94.5,131,97.4,138,99.6,145,104,152,109.2,160,115.6,153,113.6,146,113,139,109.4,132,108.2,127,105,121,99,116,94.5),2.2,4.5,seed=8)
def a07(M,_):
    def ic(x,y,n,r):
        K=8; h,w=M.shape[:2]; v,u=np.mgrid[:h*K,:w*K][:, int(y-1)*K:int(y+n+3)*K, int(x-4)*K:int(x+5)*K]/K+.5/K
        t=(v-y)/n; hw=r*(1-t.clip(0,1))**.75+.12; q=(u-x-.12*np.sin(v*1.3))/hw; on=(np.abs(q)<1)&(t>=0)&(t<=1)
        k=np.interp(q,[-1,-.45,.2,1],[.75,1,.45,.1])[...,None]; c=np.array((122,140,168))*(1-k)+np.array((214,226,243))*k
        sh=(on.shape[0]//K,K,on.shape[1]//K,K); E=on.reshape(sh).mean((1,3)); C=(c*on[...,None]).reshape(*sh,3).mean((1,3))/np.maximum(E,1e-4)[...,None]
        z=np.s_[int(y-1):int(y-1)+sh[0],int(x-4):int(x-4)+sh[2]]; m=M[z].copy(); over(m,C,E*.93*np.interp(v[::K,:1],[y,y+n],[1,.8])); M[z]=m
    M[253:268,177:181][M[253:268,177:181,:,].max(-1)<0]=0
    M[255:268,177:181]=0; M[254,177:181,:3]=(58,61,68); ic(178.5,254.6,11,1.25); ic(180.6,254.8,6.5,.95)
    M[254:264,484:489]=0; M[254,484:487]=(40,42,46,255); M[253,487,:3]=(44,46,50); ic(485.,254.6,5.5,.95); ic(486.8,254.2,9.5,1.25)
def a10(M,I):
    h,w=M.shape[:2]; L=M[...,:3]@sn.Lw; cold=M[...,2]-M[...,0]; r=np.random.default_rng(6)
    # --- roof patch: right end taken off, roofing filled in, new end running out under the slab
    before=M.copy(); z=SL.poly((281,36,293.5,38.6,300,42.2,305,44.8,310.5,47.6,310.5,50,305,66,276,84,276,60),w,h); patch2=SL.poly((308.6,49,315,49,315,62,308.6,60),w,h)
    hole=ndi.binary_dilation(z&(L>78)&(cold>2),iterations=3)&z&~(patch2&(L>90))&SL.poly((279,30,320,30,320,90,279,90),w,h)
    roof=SL.poly((283,66,300,60,312,66,330,82,300,78,290,84,277,86,279,82),w,h)&(L<78)&(M[...,3]>250)
    fill(M,hole,roof,tile=(14,12),pad=4,reach=40)
    M[hole&~SL.poly((293,39,311,48.4,311,70,270,90,270,36),w,h),:3]=(30,29,28)
    e=aa((282,30,320,30,320,62,303,62,303,90,282,90),w,h); new=M.copy()
    # same outline as the old patch left of x=286, so both run into each other
    snow(new,(262,52,272,46.5,282,41.6,290,38.6,294,39.1,300,42.4,305,45.2,309.5,48.4,304.5,50.2,300,52.2,297.5,55.4,292.5,57.6,289.5,62,286,66.5,283.5,72.5,279.5,78.5,273,81.5,266,76,258,70,254,60),3.2,5,seed=9,jit=.12)
    f=np.clip((np.mgrid[:h,:w][1]-279)/8,0,1)*SL.poly((270,30,312,30,312,90,270,90),w,h); M[...]=before*(1-f[...,None])+new*f[...,None]
    # --- ground at the right
    L=M[...,:3]@sn.Lw; gs=SL.poly((322,236,404,236,404,262,366,297,322,297),w,h)&(cold>7)&(L>104)&SL.poly((322,271.5,336,264.5,346,261.5,372,253.5,396,244,406,244,406,300,322,300),w,h)
    gs=ndi.binary_opening(gs,iterations=2); gs=ndi.binary_dilation(gs,iterations=2)&SL.poly((322,236,406,236,406,300,322,300),w,h)&(cold>-6)&((L>70)|(M[...,3]<250))
    lim=ndi.gaussian_filter(gs.astype(np.float32),.45); lim=np.where(gs,np.maximum(lim,.5),0); lim=np.clip(lim*1.6,0,1)
    keep=M.copy(); body=SL.curve((318,275,327,271.5,337,266,346,262.8,360,258.8,372,254.6,385,249.8,396,245.8,404,246,404,252,398,257.2,390,260.6,381,263.4,374,267,368.5,272.5,365,279,362.5,286,359.5,291.5,352,296,330,296,318,290),w,h,S); bd=SL.down(body.astype(np.float32))
    n=ndi.gaussian_filter(r.normal(size=(h,w)),(.7,1.1)); n/=n.std(); n2=ndi.gaussian_filter(r.normal(size=(h,w)),(1.6,3.5)); n2/=n2.std()
    yy,xx=np.mgrid[:h,:w]; foot=np.interp(xx,[322,336,346,372,396,404],[272,266,263,254.6,246,246]); t=np.clip((yy-foot)/13+np.clip(1-ndi.distance_transform_edt(bd>.5)/5,0,1)*.45,0,1)+.07*n2; t=np.clip(t,0,1); d=ndi.distance_transform_edt(bd>.5)
    col=np.array((56,68,82))*(1-t[...,None])+np.array((126,144,168))*t[...,None]; col=col*(1-.35*np.exp(-np.clip(yy-foot,0,99)/1.6))[...,None]+(n*4+n2*5)[...,None]
    g=np.zeros_like(M); g[...,:3]=col; g[...,3]=255
    snow(g,(316,279,325,274.5,333,270.6,342,268.6,349,267.4,356,266.6,361,268.6,366.5,270.5,365.5,274,363.5,279,361.5,286,359,292,350,298,330,298,316,292),2.6,5.5,seed=4,shk=.5)
    snow(g,(376,266,381,262.2,387,257.2,393,253.4,399,251.6,404,250,406,254,399,259,391,262.5,383,264.6),1.5,4,seed=12,shk=.5)
    g[...,3]=255*bd; out=keep.copy(); out[gs]=0
    # wall foot: where the old sheet covered a pixel above the new line, the wall pixel over it goes on
    for x in range(322,406):
        for y in range(int(foot[0,x])+3,238,-1):
            if gs[y,x] and y<foot[0,x]+1.5:
                k=y
                while k>230 and (gs[k,x] or gs[k+1,x]): k-=1
                out[y,x]=keep[k,x]; out[y,x,:3]*=.8
    g[...,3]*=np.where(gs,1,0); a=g[...,3]/255
    over(out,g[...,:3],a); 
    sol=~gs&(keep[...,3]>250); i=ndi.distance_transform_edt(~sol,return_indices=True)[1]; u=keep[i[0],i[1]]        # soft joint with bags and column: the cover the old sheet had there
    ed=gs&ndi.binary_dilation(sol)&(yy>foot+2); k=np.clip((keep@np.array([.3,.59,.11,0])-65)/120,0,1)[...,None]; mix=out.copy(); over(mix,u[...,:3],np.where(ed,1-k[...,0],0)); out=np.where(ed[...,None],mix,out)
    M[...]=np.where(gs[...,None],out,keep)
    # --- beam: the same timber drawn bare, then uneven snow on it
    X=sn.X.__new__(sn.X); X.m=np.zeros_like(M); X.A=np.zeros((h,w),np.float32); X.h,X.w=h,w; X.C=X.m[...,:3]; X.al=X.m[...,3]; X.rng=np.random.default_rng(4); X.beam(341,324,407,276.5,w=5.5,hgt=3.6)
    q=SL.poly((349,313,396.5,279.5,396.5,300,372,312,349,328),w,h); M[q]=X.m[q]
    Y=lambda x:324-.7197*(x-341)
    up=[(347,1.9),(352,.5),(358,-.4),(364,-.3),(370,.5),(376,.4),(382,.9),(388,1.7)]; lo=[(383,3.1),(378,4.3),(373,3.5),(368,4.3),(363,6.4),(358,5.9),(353,3.9)]
    b=SL.down((X.m[...,3]>0).astype(np.float32).repeat(S,0).repeat(S,1)); 
    snow(M,[v for x,d_ in up+lo for v in (x,Y(x)+d_)],1.5,3,seed=7,jit=.15)
    snow(M,[v for x,d_ in [(392,1.6),(395,.5),(399,.3),(402.5,1.2),(399,2.6),(395.5,3.2)] for v in (x,Y(x)+d_)],1.,2.2,seed=3,jit=.1)
B={'ABAN05_A0':(a05,[(109,108,124,130),(128,18,212,40),(106,82,166,122),(122,109,123,129)]),'ABAN07_A0':(a07,[(177,253,183,268),(483,253,489,265)]),'ABAN10_A0':(a10,[(270,30,313,90),(321,236,407,300),(344,274,405,330)])}
if __name__=='__main__':
    for k in sys.argv[1:]:
        o=rd(G+'superseded/snow_before_last/'+k+'_sn'); M=o.copy(); f,bx=B[k]; import os
        ice=G+'trial/'+k+'_ice'; f(M,rd(ice) if os.path.isdir(ice) else None); M[M[...,3]<1]=0; M=M.round().clip(0,255).astype(np.uint8)
        d=(M!=o).any(-1); ok=np.zeros_like(d)
        for x0,y0,x1,y1 in bx: ok[y0:y1,x0:x1]=1
        sh=d&~ok
        if sh.any(): ys,xs=np.nonzero(sh); print(k,'OUTSIDE',sh.sum(),xs.min(),ys.min(),xs.max(),ys.max()); M[sh]=o[sh].astype(np.uint8)
        print(k,'changed',(d&ok).sum(),'of',d.size,'; outside now',((M!=o).any(-1)&~ok).sum()); Image.fromarray(M).save(G+'trial/'+k+'_sn/master4x.png')
