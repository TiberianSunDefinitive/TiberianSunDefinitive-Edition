import sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import v
from PIL import Image,ImageDraw,ImageFont
import sn,os
KS=['01','03','05','07','10','11','12','13']; B=dict((k,(150,10,840,510)) for k in KS); B.update({'03':(50,10,690,400),'05':(40,0,470,350),'07':(110,0,570,430),'10':(145,20,470,335),'11':(160,20,450,260),'12':(160,10,445,275),'13':(95,15,330,190)})
F=ImageFont.truetype('arial.ttf',20); R=[]
for k in KS:
    K='ABAN%s_A0'%k; cur=sn.BASE.get(K,v.T+K+'_ice'); s=2.6 if k in '10 11 12 13' else 1.6; s=min(s,1100/(B[k][2]-B[k][0])); P=[]
    for d,t in (('sprite:'+K,'sprite 1999'),(cur,'current'),(v.T+K+'_sn','new (computed, no drawing)')):
        im=v.get(d).crop(B[k]); bg=Image.new('RGBA',im.size,(70,86,74,255)); bg.alpha_composite(im); bg=bg.resize((round(bg.width*s),round(bg.height*s)),0 if d[0]=='s' else Image.LANCZOS).convert('RGB'); P.append((bg,K+'  '+t))
    o=Image.new('RGB',(3*1110,P[0][0].height+34),(24,24,24)); D=ImageDraw.Draw(o)
    for i,(p,t) in enumerate(P): o.paste(p,(i*1110,30)); D.text((i*1110+6,4),t,fill=(240,240,240),font=F)
    R.append(o)
o=Image.new('RGB',(3330,sum(r.height for r in R))); y=0
for r in R: o.paste(r,(0,y)); y+=r.height
p='F:/SUN-DEV/modernization/graphics/garrison_art/proof/snow_prep.png'; o.save(p); o.resize((o.width*2//5,o.height*2//5),Image.LANCZOS).save('p.png'); print(o.size)
