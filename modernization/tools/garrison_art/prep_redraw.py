"""prep_redraw.py [KEY ...]: clean single-building input sheets r_<KEY> for the redraw (default: all of fitted/)."""
import glob, os, subprocess, sys
from PIL import Image
T = os.path.dirname(os.path.abspath(__file__)); G = 'F:/SUN-DEV/modernization/graphics/garrison_art/'
ks = sys.argv[1:] or sorted(os.path.basename(d) for d in glob.glob(G + 'fitted/*_[TA]0'))
for k in ks:
    n, t = k.rsplit('_', 1)
    r = subprocess.run([sys.executable, '-I', T + '/prep_mix.py', 'r_' + k, '1x1', '%s:%s:%s' % (n, t[0], t[1:])], capture_output=True, text=True)
    if r.returncode: print(k, 'FAILED', r.stderr[-300:]); continue
    Image.open(G + 'inputs/r_%s_1_art.png' % k).convert('RGB').resize((1168, 876), Image.LANCZOS).save(G + 'inputs/r_%s_small.png' % k); print(k, 'ok', flush=True)
