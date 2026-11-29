"""diag_brightness.py [NAME ...] : how well does plain brightness separate the three proxy-box faces?

For each building prints the mean luminance (0-255) and pixel count of the pixels inside the stage-1 roof / left / right box
faces (house colour and light pixels excluded) and a Fisher ratio (between-face variance / within-face variance).
Values near 0 mean brightness alone cannot tell the faces apart.
"""
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import facemap as fm

rules, art = fm.read_ini(fm.GAME + r'\rules.ini'), fm.read_ini(fm.GAME + r'\art.ini')
pal = fm.load_pal(fm.RAW + r'\UNITTEM.PAL')
for name in (sys.argv[1:] or fm.DEFAULT_BUILDINGS):
    r = fm.process(name, rules, art, pal, fit=True)
    L = fm.luminance(r['rgb'])
    known = r['opaque'] & ~r['ign']
    st = []
    for c in (1, 2, 3):
        m = (r['box'] == c) & known
        st.append((m.sum(), L[m].mean() if m.any() else 0.0, L[m].var() if m.any() else 0.0))
    n = np.array([s[0] for s in st], float); mu = np.array([s[1] for s in st]); var = np.array([s[2] for s in st])
    gm = (n * mu).sum() / n.sum()
    fisher = (n * (mu - gm) ** 2).sum() / ((n * var).sum() + 1e-9)
    print('%-7s roof n=%4d mean=%3.0f | left n=%4d mean=%3.0f | right n=%4d mean=%3.0f | Fisher %.2f' %
          (name, n[0], mu[0], n[1], mu[1], n[2], mu[2], fisher))
