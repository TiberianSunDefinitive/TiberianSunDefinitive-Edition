import pickle, os, struct, collections
from gcommon import *
index, store = pickle.load(open(os.path.join(MIXINI, 'index.pkl'), 'rb'))
names = pickle.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'names.pkl'), 'rb'))
seen = 0
cnt = collections.Counter()
for i, lst in index.items():
    d = store.get(lst[0][0], {}).get(i)
    if d is None or sniff(d) != 'TMP': continue
    bx, by, cx, cy = struct.unpack_from('<4i', d, 0)
    offs = struct.unpack_from('<%di' % (bx * by), d, 16)
    for o in offs:
        if o == 0: continue
        h = struct.unpack_from('<9iI', d, o)
        z_ofs, extra_ofs = h[3], h[2]
        D = (z_ofs - o - 52) if z_ofs > o else None
        cnt[(D, h[9] & 1)] += 1
        if seen < 6:
            print(names.get(i), 'o', o, 'hdr', h, 'D', D); seen += 1
print(cnt.most_common(10))
