import sn,sys
SL=sn.SL; o=SL.refill
def r(C,hole,good,rng,**k):
    import numpy as np
    kn=good&~hole; print('hole',hole.sum(),'known',kn.sum()); D=o(C,hole,good,rng,**k); print('changed',(abs(D-C).sum(-1)>3).sum(), 'in hole',((abs(D-C).sum(-1)>3)&hole).sum()); return D
SL.refill=r; sn.main(sys.argv[1])
