# v.py OUT SCALE x0,y0,x1,y1 DIR|sprite:KEY ... ; panels side by side with coordinate ticks (row layout if col=1)
import sys,json,os
sys.path.insert(0,'F:/SUN-DEV/modernization/tools/garrison_art')
import snow_layer as SL, numpy as np
from PIL import Image,ImageDraw
T=SL.G+'trial/'
def get(d):
    if d.startswith('sprite:'):
        k=d[7:]; f=json.load(open(T+'%s/fit.json'%(k+'_ice' if os.path.exists(T+k+'_ice') else k+'_r_'+k)))
        s=SL.sprite(f); im=Image.fromarray(s).convert('RGBA'); return im.resize((im.width*4,im.height*4),0)
    p=d if os.path.exists(d+'/master4x.png') else T+d
    if p.endswith('.png'): return Image.open(p).convert('RGBA')
    im=Image.open(p+'/master4x.png').convert('RGBA'); a=np.array(im); ac=np.asarray(Image.open(p+'/accent4x.png').convert('L'))[...,None]/255.
    a[...,:3]=(a[...,:3]*(1-ac)+ac*a[...,:3]*np.array([1.2,.3,.25])).clip(0,255); return Image.fromarray(a)
def main(out,s,box,ds,col=False):
    P=[]
    for d in ds:
        im=get(d); x0,y0,x1,y1=box or (0,0)+im.size; c=im.crop((x0,y0,x1,y1)); bg=Image.new('RGBA',c.size,(70,86,74,255)); bg.alpha_composite(c); c=bg.resize((round(c.width*s),round(c.height*s)),Image.LANCZOS if not d.startswith('sprite') else 0).convert('RGB')
        g=ImageDraw.Draw(c); st=20 if s>=3 else 50
        for x in range((x0//st+1)*st,x1,st): g.line([((x-x0)*s,0),((x-x0)*s,6)],fill=(255,255,0)); g.text(((x-x0)*s+1,5),str(x),fill=(255,255,0))
        for y in range((y0//st+1)*st,y1,st): g.line([(0,(y-y0)*s),(6,(y-y0)*s)],fill=(255,255,0)); g.text((8,(y-y0)*s-5),str(y),fill=(255,255,0))
        P.append(c)
    if col: o=Image.new('RGB',(max(p.width for p in P),sum(p.height+6 for p in P))); y=0
    else: o=Image.new('RGB',(sum(p.width+6 for p in P),max(p.height for p in P))); y=0
    for p in P:
        o.paste(p,(0,y) if col else (y,0)); y+=(p.height if col else p.width)+6
    o.save(out); print(o.size)
if __name__=='__main__':
    a=sys.argv; box=None if a[3]=='all' else tuple(map(int,a[3].split(','))); ds=[d for d in a[4:] if d!='col']; main(a[1],float(a[2]),box,ds,'col' in a)
