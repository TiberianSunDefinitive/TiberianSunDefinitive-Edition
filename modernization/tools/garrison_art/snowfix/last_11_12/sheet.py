import sys,json,os
import numpy as np
from PIL import Image
sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art'); import prep as P
G='F:/SUN-DEV/modernization/graphics/garrison_art/'; H=os.path.dirname(os.path.abspath(__file__))
def im(p): return Image.open(p).convert('RGBA')
def sprite(k):
    f=json.load(open(G+f'trial/{k}_sn/fit.json')); o,_=P.body(f['name'],f['th'],0)
    o=P.crop(o,(o.shape[1]//2,o.shape[0]//2),f['box'],0); a=np.asarray(o)
    if a.dtype!=np.uint8: a=(a*255 if a.max()<=1.01 else a).clip(0,255).astype('uint8')
    i=Image.fromarray(a).convert('RGBA'); return i.resize((i.width*4,i.height*4),0)
def srcs(k): return dict(spr=sprite(k),ice=im(G+f'trial/{k}_ice/master4x.png'),old=im(G+f'superseded/snow_before_fix/{k}_sn/master4x.png'),was=im(G+f'superseded/snow_before_last/{k}_sn/master4x.png'),now=im(G+f'trial/{k}_sn/master4x.png'))
def sheet(k,box,z,out,names=('spr','ice','was','now'),cols=2):
    s=srcs(k); w,h=(box[2]-box[0])*z,(box[3]-box[1])*z; rows=-(-len(names)//cols)
    c=Image.new('RGBA',(w*cols+6*(cols-1),h*rows+6*(rows-1)),(20,60,20,255))
    for n,a in enumerate(names):
        t=s[a].crop(box).resize((w,h),0); c.alpha_composite(t,((n%cols)*(w+6),(n//cols)*(h+6)))
    c.convert('RGB').save(H+'/'+out)
if __name__=='__main__':
    sheet('ABAN11_A0',(190,90,320,195),7,'a.png'); sheet('ABAN11_A0',(215,30,300,125),8,'b.png'); sheet('ABAN12_A0',(190,15,345,145),6,'c.png')
    for k in('ABAN11_A0','ABAN12_A0'):
        i=srcs(k)['now']; print(i.size); sheet(k,(0,0)+i.size,2,k+'.png',('spr','now'),1)
