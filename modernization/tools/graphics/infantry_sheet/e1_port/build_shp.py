"""Port of modernization/assets/gdi_light_infantry/integrated/build_shp.py.

usage: py -I build_shp.py --sheet <5d3c7599-image.jpg> --rig <out_e1 folder with manifest.json> [--out <folder>]

The original ran on another machine (/mnt/user-data, /home/claude/work) and used scipy.ndimage.
Changes: paths are arguments, scipy's binary_closing / binary_fill_holes / label come from
infantry_lib (numpy), output goes to --out (default infantry_sheet/out/_e1_port/build_shp).
The cutting and quantising logic is unchanged.

Inputs that are not on this machine (searched 2026-11-16 on C:, D: and E:): the reference sheet
5d3c7599-image.jpg and the rig frames folder out_e1/manifest.json. Without them the script stops.
Its product was the 8-bit E1_new.SHP; the true-colour keys that complete_e1_frames.py starts from
(integrated/truecolour/unzipped) came from a separate delivery (e1_truecolour_frames.zip).
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import argparse
import json
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import infantry_lib as L  # noqa: E402
from tslib import read_shp, load_pal, write_shp  # noqa: E402


class _Ndi:
    @staticmethod
    def binary_closing(m, iterations=1):
        return L.closing(m, iterations)

    @staticmethod
    def binary_fill_holes(m):
        return L.fill_holes(m)

    @staticmethod
    def label(m):
        return L.label(m)


ndi = _Ndi()

ap = argparse.ArgumentParser()
ap.add_argument("--sheet", required=True)
ap.add_argument("--rig", required=True, help="folder holding manifest.json and the rig frames (out_e1)")
ap.add_argument("--e1", default=(_SUN_DEV + '/modernization/assets/gdi_light_infantry/E1.SHP'))
ap.add_argument("--pal", default=(_SUN_DEV + '/modernization/graphics/palettes/UNITTEM.PAL'))
ap.add_argument("--out", default=(_SUN_DEV + '/modernization/tools/graphics/infantry_sheet/out/_e1_port/build_shp'))
args = ap.parse_args()
for p in (args.sheet, args.rig + "/manifest.json"):
    if not os.path.exists(p):
        raise SystemExit("missing input: %s (not on this machine; see the module docstring)" % p)
os.makedirs(args.out, exist_ok=True)

W = H = 61; SC = 2172 / 8 / 61.0
_, _, fr = read_shp(args.e1); half = len(fr) // 2
pal = [tuple(p) for p in load_pal(args.pal)]
def lum(c): return 0.30*c[0]+0.59*c[1]+0.11*c[2]
def foot(i):
    f=fr[i]; w,h=f['w'],f['h']; p=f['pix']
    ys=[y for y in range(h) for x in range(w) if p[y*w+x]]; y1=max(ys)
    low=[x for y in range(h) for x in range(w) if p[y*w+x] and y>=y1-1]
    return sum(low)/len(low)+f['x'], y1+f['y']
# ---------- palette
ALLOWED=[i for i in range(1,240) if not 16<=i<=31]
PA=np.array([pal[i] for i in ALLOWED],float)
RAMP=list(range(16,32)); RL=np.array([lum(pal[i]) for i in RAMP])
def snap(rgb): return ALLOWED[int(((PA-np.array(rgb,float))**2).sum(1).argmin())]
# ---------- Gemini sheet extraction
sheet=Image.open(args.sheet).convert('RGB')
S=np.array(sheet).astype(int)
ROWS=[('ready',0,1,35,235),('walk',8,6,310,512),('fireup',164,6,545,800),('fireprone',212,6,875,1105),
      ('crawl',86,6,1160,1362),('die1',134,1,1435,1636),('die2',149,1,1715,1923)]
def is_accent(r,g,b): return r>115 and r>g+40 and b>g+20
def extract(rowy0,rowy1,col):
    x0=int(col*271.5)-30; x1=int((col+1)*271.5)+30; x0=max(0,x0); x1=min(S.shape[1],x1)
    reg=S[rowy0:rowy1,x0:x1]; bg=np.array([62,60,71]); d=np.abs(reg-bg).sum(2)
    lm=0.3*reg[...,0]+0.59*reg[...,1]+0.11*reg[...,2]
    core=((lm<17)|((lm>46)&(d>30)))
    core=ndi.binary_closing(core,iterations=1); filled=ndi.binary_fill_holes(core)
    lab,n=ndi.label(filled); keep=np.zeros_like(filled)
    cx0=col*271.5; cx1=(col+1)*271.5
    for k in range(1,n+1):
        ys,xs=np.nonzero(lab==k)
        if len(ys)<18: continue
        cxm=xs.mean()+x0
        if cx0-10<=cxm<=cx1+10: keep|=(lab==k)
    return reg,keep,x0
def to_1x(reg,mask,x0,rowy0,fx,fy):
    ys,xs=np.nonzero(mask); y1=ys.max(); low=xs[ys>=y1-int(SC*1.5)]
    fxs=low.mean(); fys=y1+1.0
    bx0=fxs-(fx+0.5)*SC; by0=fys-(fy+1)*SC
    pad=400; rgba=np.zeros((reg.shape[0]+2*pad,reg.shape[1]+2*pad,4),np.uint8)
    rgba[pad:pad+reg.shape[0],pad:pad+reg.shape[1],:3]=reg.clip(0,255); rgba[pad:pad+reg.shape[0],pad:pad+reg.shape[1],3]=np.where(mask,255,0)
    im=Image.fromarray(rgba,'RGBA')
    out=im.resize((W,H),Image.BOX,box=(bx0+pad,by0+pad,bx0+pad+W*SC,by0+pad+H*SC))
    return np.array(out)
def quant(rgba,acc=None):
    a=rgba[...,3]>=128; idx=np.zeros((H,W),np.uint8)
    am=np.zeros((H,W),bool)
    for y in range(H):
        for x in range(W):
            if a[y,x]:
                r,g,b=[int(v) for v in rgba[y,x,:3]]
                am[y,x]=acc[y,x] if acc is not None else is_accent(r,g,b)
    lums=[lum(rgba[y,x,:3]) for y in range(H) for x in range(W) if am[y,x]]
    lo,hi=(min(lums),max(lums)) if lums else (0,1)
    for y in range(H):
        for x in range(W):
            if not a[y,x]: continue
            c=rgba[y,x,:3]
            if am[y,x]:
                t=(lum(c)-lo)/max(1,hi-lo); target=RL.min()+t*(RL.max()-RL.min())
                idx[y,x]=RAMP[int(np.abs(RL-target).argmin())]
            else: idx[y,x]=snap(c)
    return idx
S_,K_,DX_,DY_=0.4,0.4,1,-1
FLASH=np.array([ (lambda c: c[0]>170 and c[1]>100 and c[2]<130 and c[0]>c[2]+80)(pal[i]) if i<256 else False for i in range(256)])
def shadow_of(idx,fx,fy):
    ys,xs=np.nonzero((idx>0)&~FLASH[idx]); h=fy-ys; fyb=fy
    sx=np.round(xs+S_*h+DX_).astype(int); sy=np.round(fyb+K_*h+DY_).astype(int)
    m=np.zeros((H,W),bool); ok=(sx>=0)&(sx<W)&(sy>=0)&(sy<H); m[sy[ok],sx[ok]]=True
    m=ndi.binary_closing(m,iterations=1)|m
    sh=np.where(m&(idx==0),1,0).astype(np.uint8); return sh
# ---------- gather slots
slots={}; src={}
for name,start,jump,y0,y1 in ROWS:
    for c in range(8):
        i=start+c*jump if name not in('die1','die2') else start+c
        reg,mask,x0=extract(y0,y1,c)
        if mask.sum()==0: print('EMPTY',name,c); continue
        fx,fy=foot(i)
        rgba=to_1x(reg,mask,x0,y0,fx,fy); slots[i]=rgba; src[i]='gemini:'+name+str(c)
print('gemini slots',len(slots))
man=json.load(open(args.rig+'/manifest.json'))['slots']
OUTD=args.rig+'/'
for s in man:
    i=s['e1_frame']
    if i in slots: continue
    fim=Image.open(OUTD+s['files']['frame']).convert('RGBA'); am=Image.open(OUTD+s['files']['accent']).convert('L')
    a1=np.array(fim.resize((W,H),Image.BOX)); acc=np.array(am.resize((W,H),Image.BOX))>96
    slots[i]=(a1,acc); src[i]='rig:'+s['name']
for base,cnt in((56,15),(71,14)):
    for k in range(cnt):
        slots[base+k]=slots[4]; src[base+k]='ready4'
slots.setdefault(85,slots[4]); src.setdefault(85,"ready4")
json.dump({str(k):v for k,v in src.items()},open(args.out+'/src_map.json','w'),indent=0)
# ---------- build frames
frames=[None]*len(fr)
def crop_frame(idx,orig):
    ys,xs=np.nonzero(idx)
    if len(ys)==0: return dict(x=0,y=0,w=0,h=0,flags=0,color=orig['color'],res=0,pix=bytearray())
    x0,x1,y0,y1=xs.min(),xs.max()+1,ys.min(),ys.max()+1
    sub=idx[y0:y1,x0:x1]; return dict(x=int(x0),y=int(y0),w=int(x1-x0),h=int(y1-y0),flags=3,color=orig['color'],res=0,pix=bytearray(sub.flatten().tolist()))
for i in range(half):
    v=slots.get(i)
    if v is None: print('MISSING',i); v=(np.array(Image.new('RGBA',(W,H))),None)
    if isinstance(v,tuple): rgba,acc=v
    elif isinstance(v,np.ndarray): rgba,acc=v,None
    idx=quant(rgba,acc)
    fx,fy=foot(i)
    ys=np.nonzero(idx)[0]
    sh=shadow_of(idx,int(round(fx)),int(ys.max()) if len(ys) else int(fy))
    frames[i]=crop_frame(idx,fr[i]); frames[i+half]=crop_frame(sh,fr[i+half])
write_shp(args.out+'/E1_new.SHP',W,H,frames)
W2,H2,chk=read_shp(args.out+'/E1_new.SHP'); print('written',len(chk),'frames',W2,H2)
