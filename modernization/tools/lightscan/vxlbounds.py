import struct, sys, os, glob
root = sys.argv[1]
def parse(path):
    d = open(path,'rb').read()
    if d[:15] != b'Voxel Animation': return None
    nl = struct.unpack_from('<I', d, 20)[0]
    body = struct.unpack_from('<I', d, 28)[0]
    tail0 = 802 + 28*nl + body
    secs = []
    for i in range(nl):
        o = tail0 + 92*i
        det = struct.unpack_from('<f', d, o+12)[0]
        mat = struct.unpack_from('<12f', d, o+16)
        mn = struct.unpack_from('<3f', d, o+64)
        mx = struct.unpack_from('<3f', d, o+76)
        sz = struct.unpack_from('<3B', d, o+88)
        secs.append((det, mat, mn, mx, sz))
    return secs
for p in sorted(glob.glob(os.path.join(root, 'voxels', '*', '*.VXL'))):
    n = os.path.basename(p)[:-4]
    s = parse(p)
    if not s: continue
    det, mat, mn, mx, sz = s[0]
    ext = tuple(round((mx[i]-mn[i]),1) for i in range(3))
    print(n, 'sections', len(s), 'det', round(det,4), 'min', tuple(round(v,1) for v in mn), 'max', tuple(round(v,1) for v in mx), 'size', sz, 'mat_t', tuple(round(v,1) for v in mat[3::4]))
