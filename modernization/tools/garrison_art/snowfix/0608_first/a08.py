old=load(OLD+k+'_sn'); ice=load(G0+'trial/'+k+'_ice')
RC=(341,28,510,106,341,191,172,111)
# 1 back patch: tapered end, the rest of it as it was
lay(x,[(354,34,385,48,415,62,427,68.5,435,74,425,73.5,417,71.5,410,73.5,402,74.5,395,73,388,70,374,62,361,53)],seed=5,H=4.6,rim=4.5,smooth=2,torn=.5,bump=.4,clip=RC)
# 2 front patch
lay(x,[(252,152.5,258,148,267,147,273,142,281,139,289,137,296,139.5,302,144,309,147,316,151,322,157,331,161,337,167,345,171,352,173,362,173,372,171,383,167.5,374,176,360,183,349,190,341,192.5,334,188.5,322,183.5,308,176.5,296,171,284,163.5,270,159,262,154.5)],
    seed=12,H=5.2,rim=7.5,smooth=1.8,torn=1.2,rag=.6,bump=.6,und=.95,us=14,gain=1.4,clip=RC)
# 3 middle patch
lay(x,[(321,80,327,76,335,74.5,343,71,351,71,358,73,366,73.5,372,77,379,81.5,386,86.5,389.5,89.5,383,89,376,88.5,370,90.5,364,92.5,355,95,347,92.5,340,87.5,331,85)],seed=14,H=4.4,rim=7,smooth=1.3,torn=1.1,rag=.6,bump=.6,und=.9,us=11,gain=1.4)
# 4 ground: old band away, building and props back from the finished drawing, flat snow that runs out
def back(p):
    q=x.P(p); x.m[q]=ice.m[q]; x.A[q]=ice.A[q]
R=(368,366,374,362.5,407,345,447,322,449,326,449,331,400,374,380,372)
q=x.P(R)&(((x.cold()>-4)&(x.L()>80))|(x.al<250)); x.al[q]=0
back((205,312,222,318,236,312,262,328,268,335,275,337,291,344,291,372,255,372,205,350)); back((360,360,374,351,405.6,335,405.6,346.2,372.5,363.2,372.5,366,360,366))
def warm(s): return ndi.gaussian_filter((ndi.binary_opening((s.cold()<-9)&(s.al>200)&(s.L()>24)|(s.A>10))).astype(np.float32),.35)
yy,xx=np.mgrid[:x.h,:x.w]; w=np.maximum(warm(ice)*(xx<372),warm(old)*(xx>=372)); w=np.maximum(w,SL.down(SL.poly((261,346.3,275,339.6,289.6,346.8,289.6,364,275,371.5,261,364),x.w,x.h,S)))
w=np.clip(w*1.3,0,1)
lay(x,[(212,318.5,219,321.5,228,325,238,327,247,330.5,256,332,264,336.5,272,341,278,348,268,349,261,345,255,342.5,249,341.5,243,337,235,336.5,229,332.5,222,331.5,217,326.5,212,323)],seed=21,H=1.15,rim=3,smooth=.7,torn=.9,rag=1.1,bump=.45,und=.5,us=6,gain=1.4,veto=w,shadow=.3)
lay(x,[(370,363.5,382,356.5,394,350.5,406.5,343.2,418,336.4,430,329.8,441,324,446.5,321.5,446.5,325.5,441,331,435,335.5,428,338,421,342,414,345.5,409,350,402,352.5,397,357.5,390,360.5,385,366,379,369.5,374,370)],seed=22,H=1.15,rim=3,smooth=.6,torn=.45,rag=.75,bump=.35,und=.25,us=5,veto=w,shadow=.3)
z=(old.A>40)&x.P((360,360,374,351,405.6,335,409,346,374,368,360,368)); print('plate foot',z.sum(),np.abs(ice.A-old.A)[z].max()); x.C[z]=ice.C[z]; x.al[z]=ice.al[z]; x.A[z]=old.A[z]
g=ndi.binary_dilation(z,iterations=1)&~z&(old.A<20)&(x.L()>120); g2=ndi.binary_dilation(z,iterations=2)&~z&~g&(old.A<20)&(x.L()>120); x.C[g]*=.5; x.C[g2]*=.82
# 5 icicles: white clumps away (window head from the next window), thin clear ones in their place
for cx,cy,(dx,dy),pts in ((279,241,(-48,-24.5),((274.6,232.4,5),(278.3,234.2,16),(282,236.2,7))),(303,253,(-24,-12),((299.3,244.8,6),(303,246.6,15),(306.6,248.6,5)))):
    box=x.P((cx-7,cy-10,cx+7,cy-3,cx+7,cy+12,cx-7,cy+12)); L=x.L(); c=x.cold(); z=box&((c>2)&(L>105))
    z=ndi.binary_dilation(z,iterations=2)&box; best=None; ring=ndi.binary_dilation(z,iterations=5)&~ndi.binary_dilation(z,iterations=1)
    for ddx in range(int(dx)-4,int(dx)+5):
        for ddy in range(round(dy)-4,round(dy)+5):
            o=np.roll(x.C,(ddy,ddx),(0,1)); e=np.abs((o-x.C)[ring]).mean()
            if best is None or e<best[0]: best=(e,ddx,ddy)
    print('window',best,z.sum()); o=np.roll(x.C,best[2:0:-1],(0,1)); l_=o@LW; b_=np.clip((o[...,2]-o[...,0]-2)/10,0,1)[...,None]; o=o*(1-b_)+b_*l_[...,None]*np.array([1.08,1,.9]) if cx==279 else o; x.blend(z,o,.5)
    for p_ in pts: x.ice(*p_,lit=.86)
boxes=[(384,42,440,66,440,80,384,80),(248,152,262,138,278,130,306,130,312,141,330,146,346,164,388,160,392,166,341,194),(308,64,362,64,384,72,384,78,396,86,396,94,350,102,330,96,308,84),
   (205,312,216,312,222,314,236,312,262,328,268,335,275,337,291,344,291,372,255,372,205,350),(358,364,360,360,374,350,406,334,449,315,449,332,400,374,380,371.5),(270,228,290,236,290,256,270,256),(294,240,311,248,311,266,294,266)]
a_=np.abs(old.A-x.A).max(); ys,xs=np.nonzero(np.abs(old.A-x.A)>3); print('accent diff',a_,len(xs),list(zip(xs,ys))[:10])
