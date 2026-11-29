import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import json,shutil,os,re
V=(_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices')
O=r'C:\Westwood\SUN\Taunts'
os.makedirs(O,exist_ok=True)
cat={'EVA':{1:'mock',2:'demand',3:'demand',4:'threat',5:'threat',6:'threat',7:'mock',8:'demand',9:'threat',10:'threat'},
'CABAL':{1:'mock',2:'gloat',3:'threat',4:'threat',5:'threat',6:'threat',7:'mock',8:'mock',9:'gloat',10:'threat'}}
rows=[]
for side,folder,tag in (('GDI','EVA','E'),('NOD','CABAL','C')):
    ents=json.load(open(f'{V}\\{folder}\\transcripts.json',encoding='utf-8'))
    pick=[]
    for n in range(1,11):
        k='VOX_%s_TAUNT_%02d'%('GDI' if side=='GDI' else 'NOD',n)
        pick.append((next(e for e in ents if e['vox_name']==k),cat[folder][n]))
    if side=='NOD':
        for k,c in (('VOX_01_N468','mock'),('VOX_01_N452','threat')):
            pick.append((next(e for e in ents if e['vox_name']==k),c))
    for i,(e,c) in enumerate(pick,1):
        name='%s%02d.wav'%(tag,i)
        shutil.copyfile(f'{V}\\{folder}\\{e["file"]}',f'{O}\\{name}')
        rows.append((side,i,c,name,e['text'].strip()))
out=['; Multiplayer voice taunts. Same file must exist on every machine.','; Ids are stable: side + number. File is 16-bit PCM WAV, 22050 Hz mono, in this folder.','']
for side in ('GDI','NOD'):
    r=[x for x in rows if x[0]==side]
    out+=['[%s]'%side,'Count=%d'%len(r)]
    for _,i,c,f,t in r:
        out.append('%d=%s,%s,%s'%(i,c,f,t))
    out.append('')
open(O+r'\TAUNTS.INI','w',newline='\n',encoding='ascii',errors='replace').write('\n'.join(out))
print('\n'.join(out))
