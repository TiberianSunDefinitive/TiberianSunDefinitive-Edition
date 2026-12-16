import sys
import fix as F, numpy as np, cv2; from scipy import ndimage as ndi
SL=F.SL; S=4; T=F.G0+'trial/'; lay=F.lay
k='ABAN06_A0'; x=F.load(F.HERE+'/start06'); n0=F.load(F.HERE+'/n0_'+k); ice=F.load(T+k+'_ice'); old=x.m.copy(); oA=x.A.copy()
def aa(p,o=x): return SL.down(SL.poly(p,o.w,o.h,S))
def take(o,p):
    q=x.P(p); x.m[q]=o.m[q]
# --- upper hole: bare roof back, three irregular pieces
for p in ((364,66,388,66,386.5,76,400,96,400,104,364,104),(371,40,420,40,420,53,411,57,397,57.5,389,62,386,68.5,371,68.5),(413.2,69,430,69,430,90,413.2,90)): take(n0,p)
R=dict(H=1.6,rim=2.6,smooth=.45,torn=.5,rag=.75,bump=.4)
lay(x,[(374.2,74.5,377,75.2,378.6,78,381.8,80.2,382.4,83,380,83.4,377.6,81,376.2,78)],seed=31,smin=.3,thin=1.6,**R)
lay(x,[(381.5,83.6,384.4,82.6,387.4,84.6,388.2,88,391.2,90.4,393.6,95.5,390,93.6,386.8,92.6,384.6,89.4,382.4,87.2)],seed=32,smin=.3,thin=1.8,**R)
lay(x,[(371,66.6,376.5,62.6,381,61.2,384.4,58,389,56,393,53.4,397.6,52.2,401.4,49.6,404.8,47.8,409,45.6,412,43.2,417.6,41.4,414.4,45.6,412.6,49.2,409,51.6,406.4,54.8,402,56.8,397.4,58.8,392,60.2,388.4,62.2,383,62.4,378.4,64.4)],seed=int(sys.argv[1]) if len(sys.argv)>1 else 33,smin=.3,thin=1.6,**dict(R,H=1.8,rim=3,rag=.5,torn=.15))
lay(x,[(413.6,72,416.8,73.8,418.6,76.2,421.2,77,423.4,80,428.4,84,423,82,420.2,81,418,78.6,415.8,76.6)],seed=34,smin=.2,thin=1.2,**dict(R,H=1.4,rag=.6))
# --- rear ridge: broken, uneven
take(n0,(271,70,310,70,310,90,271,90)); cl=(274.9,60,320,60,320,95,274.9,95); kp=[(250,60,277.2,60,277.2,74.6,275.2,76,275.2,92,250,92)]
lay(x,[(270,74.6,277,74.6,281.5,75.4,285,75.2,289.5,76.6,295,77.6,290,78.4,286.4,78,284,79.8,280.5,79,277,80.6,270,80.6)],seed=41,clip=cl,keep=kp,H=.8,rim=2,smooth=.35,torn=.25,rag=.5,smin=.2,thin=0)
lay(x,[(297,77.2,300,76.6,304.5,78,301,79.2,298.4,79)],seed=42,clip=cl,H=.8,rim=1.6,smooth=.3,torn=.2,rag=.35,smin=.05)
# --- left hole: lower end of the long beam back
e=aa((278.6,137.6,283,135,287,133.2,300,127.2,300,135.4,294,138,288,140,282,141.8,280,141))[...,None]; sh=np.clip(ndi.gaussian_filter(np.roll(e[...,0],(2,1),(0,1)),.8)*.55,0,1)[...,None]*(1-e)*aa((270,134,300,134,296,150,270,150))[...,None]
x.C[...]=x.C*(1-sh); x.C[...]=x.C*(1-e)+ice.C*e
# --- smudge: shingles from the same roof, rows run on
hole=x.P((298.5,148,304,147.5,309,152,313,157,317,161.5,321.5,160.5,323,157.5,320,152,315.6,146.4,316,143.8,322,141.8,326,141.2,330,143.4,334.4,145,338,146,341,152,338,163,330,170,312,172,301,166))
clean=x.P((341,100,372,104,400,110,440,110,462,112,400,140,345,160,341,160))|x.P((262,150,276,140,296,146,297,170,290,172,284,172)); wood=((x.C[...,0]-x.C[...,2]>14)|(x.L()>125)); dark=x.P((324.6,143.2,329,143.6,334.6,144.4,336,146.4,333.6,148.6,328.6,147.8,325.6,146)); wood=ndi.binary_opening(wood)&x.P((290,120,340,120,340,150,324,163,312,163,290,150)); w2=ndi.binary_dilation(wood)
pad=12; ys,xs=np.nonzero(hole); y0,y1,x0,x1=ys.min()-pad,ys.max()+pad,xs.min()-pad,xs.max()+pad; ring=ndi.binary_dilation(hole,iterations=11)&~hole&~ndi.binary_dilation(wood,iterations=3)&x.P((262,150,276,142,297,148,298,164,312,174,341,172,343,160,341,146,345,120,372,104,372,150,330,185,305,200)); 
I=n0.C.astype(np.float32); Tm=x.C.astype(np.float32)[y0:y1,x0:x1]; mk=ring[y0:y1,x0:x1].astype(np.float32); g=n0.P((341,95,372,82,384,100,420,84,440,76,478,122,312,206,296,180,341,165)); nd=ndi.binary_dilation(hole,iterations=2)[y0:y1,x0:x1].astype(np.float32)
sc=sum(cv2.matchTemplate(I[...,c],Tm[...,c],cv2.TM_SQDIFF,mask=mk) for c in range(3)); ms=cv2.matchTemplate((~g).astype(np.float32),nd,cv2.TM_CCORR); sc[ms>.5]=1e15; j=np.unravel_index(np.argmin(sc),sc.shape); print('shingles from',j[1]-x0,j[0]-y0,(sc[j]/mk.sum()/3)**.5,(ms<.5).sum())
pc=I[j[0]:j[0]+y1-y0,j[1]:j[1]+x1-x0]; off=(np.median(Tm[mk>0],0)-np.median(pc[mk>0],0))*.6; new=x.C.copy(); new[y0:y1,x0:x1]=pc+off
m=np.clip(ndi.gaussian_filter((hole&~w2&~dark).astype(np.float32),.45),0,1)*(~wood); cs=ndi.gaussian_filter(np.roll(wood.astype(np.float32),(2,1),(0,1)),.9)*.6*m; x.C[...]=x.C*(1-m[...,None])+new*m[...,None]; x.C*=(1-cs)[...,None]
# --- window sills: rods off, wall back, thin broken snow
for p in ((363.5,241.5,364.5,235.8,382.5,228.2,382.5,236,366,243.6),(401.6,223,402.8,216.8,419.6,208.8,420.2,215.6,404,224),(445.8,200,447,194.8,463.4,187,464,193,448,201)):
    q=x.P(p); z=q&((x.cold()>-3)&(x.L()>72)); z=ndi.binary_dilation(z,iterations=2)&q; new=x.C.copy(); o=x.C.copy()
    for X_ in np.unique(np.nonzero(z)[1]):
        c=np.nonzero(z[:,X_])[0]; b=c.max()+1; n=len(c)
        for i,y in enumerate(range(c.max(),c.min()-1,-1)): new[y,X_]=o[min(b+i,x.h-1),X_]
    x.blend(z,new,.45); d=z&~np.roll(z,2,0); dd=np.clip(ndi.gaussian_filter(d.astype(np.float32),.6),0,1)[...,None]; x.C[...]*=1-.35*dd
Q=dict(H=.9,rim=1.8,smooth=.25,torn=.1,rag=.4,bump=.3,smin=.02)
lay(x,[(364.6,241.4,367.4,237.8,370.4,236.8,373,234.8,376.4,234.2,378.4,232.6,376,235.8,372.6,236.8,370.4,238.8,367.4,239.4)],seed=51,**Q)
lay(x,[(378.6,233.8,380,231.6,382.6,230.4,381.8,232.6,380.2,233.4)],seed=52,**Q)
lay(x,[(403,220.8,406.4,218,409.4,217.2,412,214.8,415,214,417,212.2,420,210.8,418.6,213.2,415.6,215.6,412.4,216.2,409.6,218.6,406.4,219.4)],seed=53,**Q)
lay(x,[(447.8,198,449.8,194.4,452.6,193.6,455.4,193.2,459,191.2,457.4,193.4,453.4,195.8,450.4,197.6)],seed=54,**Q)
x.A[...]=oA; x.save('out06' if len(sys.argv)<2 else 'v%s'%sys.argv[1])
