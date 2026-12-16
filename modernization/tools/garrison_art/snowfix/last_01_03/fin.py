import sys,shutil,filecmp
from lib import *
B={'ABAN01_A0':[(300,296,434,368),(500,212,528,236),(480,174,672,278)],'ABAN03_A0':[(203,140,348,222),(498,64,522,94),(550,82,584,103),(335,258,374,310)]}
for K,bs in B.items():
    a=np.asarray(Image.open(G+'superseded/snow_before_last/'+K+'_sn/master4x.png').convert('RGBA')); n=np.asarray(Image.open(K+'_new.png'))
    d=(a!=n).any(2); q=np.zeros(d.shape,bool)
    for x0,y0,x1,y1 in bs: q[y0:y1,x0:x1]=1
    ys,xs=np.nonzero(d&~q); print(K,'changed',d.sum(),'outside',len(ys),(xs.min(),xs.max(),ys.min(),ys.max()) if len(ys) else '','alpha',(a[...,3]!=n[...,3]).sum())
    if not len(ys) and 'go' in sys.argv:
        shutil.copyfile(K+'_new.png',G+'trial/'+K+'_sn/master4x.png')
        print([filecmp.cmp(G+'trial/'+K+'_sn/'+f,G+'superseded/snow_before_last/'+K+'_sn/'+f,False) for f in('accent4x.png','fit.json')])
