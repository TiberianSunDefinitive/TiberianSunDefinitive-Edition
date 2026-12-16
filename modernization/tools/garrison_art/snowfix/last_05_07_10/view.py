import sys,json,os,numpy as np
from PIL import Image,ImageDraw
sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art')
import prep as P
G='F:/SUN-DEV/modernization/graphics/garrison_art/'
def arr_im(a):
    a=np.asarray(a)
    if a.dtype!=np.uint8:
        a=np.clip(a*(255 if a.max()<=1.01 else 1),0,255).astype('uint8')
    return Image.fromarray(a).convert('RGBA')
def sprite(k):
    f=json.load(open(G+f'trial/{k}_sn/fit.json'))
    o,_=P.body(f['name'],f['th'],0); o=P.crop(o,(o.shape[1]//2,o.shape[0]//2),f['box'],0)
    i=arr_im(o); return i.resize((i.width*4,i.height*4),0)
def load(k,v):
    p=v if '/' in v else f'trial/{k}_{v}'
    return Image.open(G+p+'/master4x.png').convert('RGBA')
def show(k,box,z,out,vs):
    ims=[sprite(k)]+[load(k,v) for v in vs]
    x0,y0,x1,y1=box; w,h=(x1-x0)*z,(y1-y0)*z
    c=Image.new('RGB',((w+8)*len(ims),h+14),(70,60,50)); d=ImageDraw.Draw(c)
    for i,m in enumerate(ims):
        m=m.crop(box); b=Image.new('RGBA',m.size,(70,60,50,255)); b.alpha_composite(m)
        c.paste(b.convert('RGB').resize((w,h),0 if z>2 else 1),(i*(w+8),14))
        d.text((i*(w+8),0),(['sprite']+vs)[i]+str(box),fill=(255,255,0))
    if z>2:
        for i in range(len(ims)):
            for x in range((x0+9)//10*10,x1,10): d.line([(i*(w+8)+(x-x0)*z,10),(i*(w+8)+(x-x0)*z,16)],fill=(255,0,0))
            for y in range((y0+9)//10*10,y1,10): d.line([(i*(w+8),14+(y-y0)*z),(i*(w+8)+6,14+(y-y0)*z)],fill=(255,0,0))
    c.save(os.path.join(os.path.dirname(os.path.abspath(__file__)),out))
if __name__=='__main__':
    k,b,z,out=sys.argv[1:5]; show(k,tuple(map(int,b.split(','))),int(z),out,sys.argv[5:])
