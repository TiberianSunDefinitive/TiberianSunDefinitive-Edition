import sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import numpy as np, json, prep as P
from PIL import Image, ImageDraw, ImageFont
F=ImageFont.truetype('arialbd.ttf',24); BG=np.array([70,84,52.]); T=P.OUT+'/trial/'; W=780
def pic(d,n='master4x.png'):
    m=np.asarray(Image.open(d+'/'+n).convert('RGBA'),np.float32); a=np.asarray(Image.open(d+'/accent4x.png').convert('L'),np.float32)[...,None]/255
    c=m[...,:3]*(1-a)+a*m[...,:3].mean(-1,keepdims=True)/200*np.array([228,172,44.]); al=m[...,3:]/255
    return np.clip(c*al+BG*(1-al),0,255).astype(np.uint8)
rows=[]
for k,old,n,(cx,cy) in [('ABAN02_A0',T+'ABAN02_A0_r_ABAN02_A0','master4x_clean.png',(.56,.40)),('CITY22_T0',P.OUT+'/fitted/CITY22_T0','master4x.png',(.5,.5)),('CITY03_T0',P.OUT+'/fitted/CITY03_T0','master4x.png',(.55,.45))]:
    d=T+k+'_s_'+k; n=n if os.path.exists(d+'/'+n) else 'master4x.png'; f=json.load(open(d+'/fit.json')); o,_=P.body(f['name'],f['th'],f['frame']); o=P.crop(o,(o.shape[1]//2,o.shape[0]//2),f['box'],0); q=o.repeat(4,0).repeat(4,1)
    org=np.where(q[...,3:]>0,q[...,:3],BG).astype(np.uint8)
    for crop in (0,1):
        r=[]
        for a,l in ((org,'1999 sprite'),(pic(old),'Before'),(pic(d,n),'New source picture')):
            H0,W0=a.shape[:2]
            if crop: x,y=int(W0*cx)-110,int(H0*cy)-70; a=a[y:y+140,x:x+220]
            i=Image.fromarray(a); i=i.resize((W,i.height*W//i.width),3); c=Image.new('RGB',(W+6,i.height+(34 if not crop else 6)),(18,18,22)); c.paste(i,(0,34 if not crop else 0))
            if not crop: ImageDraw.Draw(c).text((8,3),l,font=F,fill='white')
            r.append(c)
        w=Image.new('RGB',(sum(i.width for i in r),r[0].height)); x=0
        for i in r: w.paste(i,(x,0)); x+=i.width
        rows.append(w)
s=Image.new('RGB',(rows[0].width,sum(r.height for r in rows))); y=0
for r in rows: s.paste(r,(0,y)); y+=r.height
s.save(P.OUT+'/proof/source_fix_owner.png'); print(s.size)
