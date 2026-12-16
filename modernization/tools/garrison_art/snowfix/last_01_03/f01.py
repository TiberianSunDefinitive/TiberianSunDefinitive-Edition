from lib import *
K='ABAN01_A0'; M=load('superseded/snow_before_last/',K+'_sn'); I=load('trial/',K+'_ice'); O=load('superseded/snow_before_fix/',K+'_sn'); A0=M.copy()
# icicles at the front eave: old loose ones out
for b in [(303,328,313,350),(315,341,324,356),(338,349,348,364),(354,342,361,355),(363,337,371,355),(380,327,391,342)]:
    q=np.zeros(M.shape[:2],bool); q[b[1]:b[3],b[0]:b[2]]=1
    L=lum(M); g=(M[...,0]-M[...,2]<30)&(L>48)&q; g=ndi.binary_dilation(g,iterations=1)&q&~((L>110)&(cold(M)>14)); g=ndi.binary_closing(g,np.ones((5,1)))&q|g
    colfill(M,b,(1,5),g)
# right end of the eave snow: edge of the roof from _ice, then a tapering end
N=M.copy(); q=poly((374,306,434,290,434,307,400,323.5,391,326,374,331),M); N[q]=I[q]
snow(N,(360,320.5,375,318.6,390,317,400,313,409,309,418,306,431,301.6,422,307,411,314,400,321,388,326.5,374,333,360,339.5),H=3.6,rim=4.5,torn=.25,seed=4)
r=np.clip((np.arange(M.shape[1])-378)/16,0,1)[None,:,None]*np.ones(M.shape[:2])[...,None]; r[:297]=0; r[338:]=0; r[:,434:]=0; M=M*(1-r)+N*r
L=lum(M); sn=(L>88)&(cold(M)>4)
def foot(x,lo,hi):
    ys=[y for y in range(lo,hi) if sn[y,x]]; return max(ys)+1
for x,l,w in [(308,20,2.6),(311,9,2),(321,17,2.6),(344,14,2.5),(357,8,2),(366,16,2.6),(384,11,2.3),(388,6,1.8)]:
    icicle(M,x+.5,foot(x,312,352),l,w)
# window sill
colfill(M,(505,219,521,229),(0,2),poly((505,224,521,217,521,229,505,229),M))
q=poly((503,221,505,224,521,216,526,214,526,221.4,519,221,503,228.6),M)&(cold(I)<6); M[q]=I[q]
for x,y,l in [(508,226.4,6),(511,225,4),(516.5,222.4,6)]: icicle(M,x+.5,y,l,1.9,.8)
# snow at the foot of the upper storey
q=poly((531,226,574,212,574,258,531,262),M); M[q]=O[q]
q=poly((572,219,600,203,640,186,640,210,625,228,572,236),M)
ring=poly((585,226,640,203,640,225,590,245),M)&(lum(M)<70)&(lum(I)<70); g=np.median(M[ring][:,:3],0)/np.median(I[ring][:,:3],0); print('gain',g)
T=I.copy(); wood=(T[...,0]-T[...,2]>8); T[...,:3]=np.where(wood[...,None],T[...,:3],T[...,:3]*g); q&=ndi.binary_dilation((lum(M)>90)&(cold(M)>0),iterations=3)&(np.arange(M.shape[1])[None]%625<591); M[q]=T[q]
N=M.copy()
snow(N,(480,269.5,500,260.6,516,253,531,246.6,550,240.4,567,233.4,561,239,554,243.5,549,249,541,252,534,253,526,258.5,517,261,509,266.5,502,268.5,490,272),H=3,rim=4.5,torn=.4,seed=7)
r=np.clip((np.arange(M.shape[1])-487)/7,0,1)[None,:,None]; M=M*(1-r)+N*r
# what the older drawing shows in blue beside the new run becomes plain roof / wall
z=poly((586,212,600,203,612,200,630,190,646,188,650,200,640,212,628,224,586,228),M)&(cold(M)>3); z=ndi.binary_dilation(z,iterations=1)
good=poly((600,222,650,196,668,190,668,215,600,245),M)&~z&(np.abs(cold(M))<12)&(lum(M)<75)
M[...,:3][z]=SL.refill(M[...,:3],z,good,np.random.default_rng(2),tile=(12,10),pad=4,reach=50)[z]
w=poly((584,224,592,220,600,214.5,612,208,628,200.5,640,193,640,186,600,200,584,214),M)&(M[...,0]-M[...,2]<12); w=ndi.binary_dilation(w,iterations=1)&poly((584,222,600,214,640,192,640,180,584,200),M); M[w]=np.roll(M,11,0)[w]
snow(M,(582,226.2,591,221,599,214.6,612,207.5,628,200,642,192,655,185.6,669,178.8,661,186,652,192.6,646,198,638,202,632,210,625,217,616,217,607,220,600,224.6,591,225.6),H=3,rim=4.5,torn=.5,seed=9)
Image.fromarray(M.round().clip(0,255).astype(np.uint8)).save(K+'_new.png')
