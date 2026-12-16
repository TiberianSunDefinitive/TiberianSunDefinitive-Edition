import fix as F, numpy as np, pickle
k='ABAN08_A0'; n=F.load(F.HERE+'/n0_'+k); from snow_layer import LAYER
g=dict(vars(F),x=n,k=k,LAYER=LAYER); s=open('a08.py').read()
g['lay']=lambda *a,**q:None
exec(s,g); n.save(F.HERE+'/u08'); np.save('w08.npy',g['w'])
