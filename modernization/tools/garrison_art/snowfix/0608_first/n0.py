import base, snow_layer as SL, os, shutil
for k in ('ABAN06_A0','ABAN08_A0'):
    SL.LAYER[k]['snow']=[]; SL.build(k); shutil.rmtree('n0_'+k,1); shutil.copytree('g/trial/%s_sn'%k,'n0_'+k)
