"""tunnel_head -- the Nod counterpart of the GDI dropship bay: a tunnel mouth for the Montauk, 3x3 cells.

blender -b --factory-startup -t 8 -P tunnel_head.py -- OUT.png VARIANT [SCALE] [SAMPLES]

VARIANT: talon  (the Hand of Nod's fingers as ribs over the mouth)
         drum   (a round armoured bunker with the mouth cut into it)
         shell  (a clamshell hangar over a landing apron)

Units are cells. Game x runs down-right on screen and y down-left; Blender X = game x, Blender Y = -game y. The camera is
the game's: orthographic, 30 degrees above the ground, one cell 48 x 24 pixels. The frame is 192 x 144 like GTDROP.SHP.
Pure red material = house colour. No image is read.
"""
import bpy, sys, math
from mathutils import Vector

A = sys.argv[sys.argv.index('--') + 1:]
OUT, VARIANT = A[0], A[1]
SCALE = int(A[2]) if len(A) > 2 else 6
SAMPLES = int(A[3]) if len(A) > 3 else 96
pi, sin, cos = math.pi, math.sin, math.cos

bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete()
scene = bpy.context.scene


# ---------------------------------------------------------------- materials
def material(name, colour, rough=0.4, metal=0.0, emit=0.0, stripes=None, bump=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n['Principled BSDF']
    b.inputs['Base Color'].default_value = (*colour, 1); b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    if emit:
        b.inputs['Emission'].default_value = (*colour, 1); b.inputs['Emission Strength'].default_value = emit
    if stripes:
        tc = n.new('ShaderNodeTexCoord'); mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = stripes[1]
        ns = n.new('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = stripes[2]; ns.inputs['Detail'].default_value = 3
        r = n.new('ShaderNodeValToRGB'); r.color_ramp.elements[0].position = 0.42; r.color_ramp.elements[1].position = 0.60
        r.color_ramp.elements[0].color = (*colour, 1); r.color_ramp.elements[1].color = (*stripes[0], 1)
        l.new(tc.outputs['Object'], mp.inputs[0]); l.new(mp.outputs[0], ns.inputs['Vector'])
        l.new(ns.outputs['Fac'], r.inputs[0]); l.new(r.outputs[0], b.inputs['Base Color'])
        if bump:
            bp = n.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = bump; bp.inputs['Distance'].default_value = 0.02
            l.new(ns.outputs['Fac'], bp.inputs['Height']); l.new(bp.outputs[0], b.inputs['Normal'])
    return m


BLACK = material('black', (0.012, 0.012, 0.015), 0.30, 0.55, stripes=((0.085, 0.085, 0.095), (2.5, 2.5, 16), 1.6), bump=0.3)
PLATE = material('plate', (0.030, 0.030, 0.034), 0.42, 0.6, stripes=((0.065, 0.065, 0.070), (2, 2, 2), 3.0))
STEEL = material('steel', (0.20, 0.20, 0.22), 0.35, 0.9)
GRATE = material('grate', (0.07, 0.07, 0.07), 0.6, 0.4)
RED = material('house', (0.46, 0.003, 0.003), 0.45, 0.1)
ROCK = material('rock', (0.045, 0.032, 0.022), 0.95, 0.0, stripes=((0.10, 0.070, 0.045), (1, 1, 1), 7.0), bump=1.0)
GLOW = material('glow', (1.0, 0.03, 0.01), 0.4, 0, emit=5.0)
LAMP = material('lamp', (0.85, 0.92, 1.0), 0.4, 0, emit=14.0)
VOID = material('void', (0.002, 0.002, 0.002), 1.0)


# ---------------------------------------------------------------- shapes
def mesh(name, verts, faces, mat, smooth=False, bevel=0.0, solid=0.0):
    me = bpy.data.meshes.new(name); me.from_pydata([tuple(v) for v in verts], [], faces); me.update()
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob); me.materials.append(mat)
    bpy.context.view_layer.objects.active = ob; ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT'); ob.select_set(False)
    if solid:
        md = ob.modifiers.new('s', 'SOLIDIFY'); md.thickness = solid; md.offset = 0
    if bevel:
        md = ob.modifiers.new('b', 'BEVEL'); md.width = bevel; md.segments = 2; md.limit_method = 'ANGLE'
    if smooth:
        for p in me.polygons: p.use_smooth = True
        me.use_auto_smooth = True; me.auto_smooth_angle = math.radians(40)
    return ob


def prism(ring0, ring1, mat, bevel=0.015, name='prism'):
    n = len(ring0)
    f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    return mesh(name, list(ring0) + list(ring1), f, mat, bevel=bevel)


def ring(r, z, n=8, turn=0.5, cx=0, cy=0, squash=1.0):
    return [(cx + r * cos(2 * pi * (i + turn) / n), cy + squash * r * sin(2 * pi * (i + turn) / n), z) for i in range(n)]


def box(x0, x1, y0, y1, z0, z1, mat, bevel=0.012, top=0.0):
    a = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]
    b = [(x0 + top, y0 + top, z1), (x1 - top, y0 + top, z1), (x1 - top, y1 - top, z1), (x0 + top, y1 - top, z1)]
    return prism(a, b, mat, bevel)


def pipe(points, r, mat, radii=None, cyclic=False):
    cu = bpy.data.curves.new('pipe', 'CURVE'); cu.dimensions = '3D'; cu.bevel_depth = r; cu.bevel_resolution = 3; cu.use_fill_caps = True
    sp = cu.splines.new('POLY'); sp.points.add(len(points) - 1); sp.use_cyclic_u = cyclic
    for i, p in enumerate(points):
        sp.points[i].co = (*p, 1); sp.points[i].radius = radii[i] if radii else 1.0
    cu.materials.append(mat); ob = bpy.data.objects.new('pipe', cu); scene.collection.objects.link(ob); return ob


def ball(c, r, mat, seg=32):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=seg // 2, radius=r, location=c)
    ob = bpy.context.object; ob.data.materials.append(mat)
    for p in ob.data.polygons: p.use_smooth = True
    return ob


def cylinder(x, y, z0, z1, r, mat, n=24, r1=None):
    return prism(ring(r, z0, n, 0, x, y), ring(r1 if r1 is not None else r, z1, n, 0, x, y), mat, 0.006)


def cut(ob, tool):
    md = ob.modifiers.new('cut', 'BOOLEAN'); md.object = tool; md.operation = 'DIFFERENCE'; md.solver = 'EXACT'
    tool.hide_render = True; tool.hide_viewport = True
    ob.modifiers.move(len(ob.modifiers) - 1, 0)


# ---------------------------------------------------------------- the parts every variant has
MOUTH_W, MOUTH_H = 0.62, 0.92       # half width and height of the opening: the Montauk is 1.3 cells wide
RAMP0, RAMP1 = -1.40, 0.55          # the ramp, from the front edge down into the ground


def arch(w, h, y, n=24, z0=0.0, power=2.3):
    """points of an upright arch, left foot to right foot"""
    pts = []
    for i in range(n + 1):
        a = pi * i / n; c, s = cos(a), sin(a)
        pts.append((-w * math.copysign(abs(c) ** (2 / power), c), y, z0 + h * abs(s) ** (2 / power)))
    return pts


def slab(outline, z=0.14):
    low = [(x, y, 0) for x, y in outline]; high = [(x * 0.965, y * 0.965, z) for x, y in outline]
    s = prism(low, high, PLATE, 0.02, 'slab')
    hole = box(-MOUTH_W, MOUTH_W, RAMP0 + 0.02, RAMP1 + 0.6, -2, 1, VOID, 0); cut(s, hole)
    pipe([(x * 0.975, y * 0.975, z) for x, y in outline], 0.028, RED, cyclic=True)
    return s


def ramp():
    """a grated ramp between two kerbs, going down under the hood, with guide lights"""
    z_in = -1.15
    f = lambda y: (y - RAMP0) / (RAMP1 - RAMP0)
    mesh('ramp', [(-MOUTH_W, RAMP0, 0.10), (MOUTH_W, RAMP0, 0.10), (MOUTH_W, RAMP1, z_in), (-MOUTH_W, RAMP1, z_in)], [(0, 1, 2, 3)], GRATE)
    for i in range(15):
        y = RAMP0 + 0.06 + i * 0.125; z = 0.10 + f(y) * (z_in - 0.10)
        pipe([(-MOUTH_W, y, z + 0.008), (MOUTH_W, y, z + 0.008)], 0.013, STEEL if i % 3 == 0 else PLATE)
    for s in (-1, 1):
        mesh('side', [(s * MOUTH_W, RAMP0, 0.14), (s * MOUTH_W, RAMP1, 0.14), (s * MOUTH_W, RAMP1, z_in), (s * MOUTH_W, RAMP0, 0.08)], [(0, 1, 2, 3)], ROCK)
        pipe([(s * (MOUTH_W + 0.02), RAMP0, 0.17), (s * (MOUTH_W + 0.02), -0.55, 0.17)], 0.045, PLATE)
        for i in range(4):
            ball((s * (MOUTH_W + 0.02), RAMP0 + 0.10 + i * 0.23, 0.215), 0.030, GLOW, 12)


def tunnel(y0=-0.40, depth=1.5):
    """the bored throat behind the mouth: rock lining, steel ribs, red strips and lamps, as in the Montauk's own tunnel"""
    rows, n = 8, 24
    v, f = [], []
    for k in range(rows):
        t = k / (rows - 1)
        v += [(x, y0 + depth * t, z - 1.25 * t) for x, _, z in arch(MOUTH_W + 0.06, MOUTH_H + 0.04, 0, n)]
    for k in range(rows - 1):
        for i in range(n):
            a = k * (n + 1) + i; f.append((a, a + 1, a + n + 2, a + n + 1))
    mesh('throat', v, f, ROCK, smooth=True)
    mesh('end', [(-0.75, y0 + depth - 0.02, -3), (0.75, y0 + depth - 0.02, -3), (0.75, y0 + depth - 0.02, 0.1), (-0.75, y0 + depth - 0.02, 0.1)], [(0, 1, 2, 3)], VOID)
    for k in range(4):
        t = 0.05 + k * 0.17
        pts = [(x, y0 + depth * t, z - 1.25 * t) for x, _, z in arch(MOUTH_W, MOUTH_H, 0, n)]
        pipe(pts, 0.035, STEEL)
        if k: pipe([(x * 0.94, y + 0.03, z - 0.03) for x, y, z in pts], 0.013, GLOW)
    for s in (-1, 1):
        ball((s * 0.30, y0 + 0.10, MOUTH_H - 0.13), 0.045, LAMP, 12)
    li = bpy.data.lights.new('in', 'POINT'); li.energy = 9; li.color = (1, 0.16, 0.08); li.shadow_soft_size = 0.2
    ob = bpy.data.objects.new('in', li); ob.location = (0, y0 + 0.55, 0.12); scene.collection.objects.link(ob)


def vault(plates, mat=BLACK, lip=RED, power=2.2, pipe_r=0.040, n=28):
    """overlapping arched plates, rear to front: (y0, w0, h0, y1, w1, h1); each flares over the next and ends in a red lip"""
    for y0, w0, h0, y1, w1, h1 in plates:
        rows = 7; v, f = [], []
        for k in range(rows):
            t = k / (rows - 1); bulge = sin(pi * t) * 0.035
            v += arch(w0 + (w1 - w0) * t + bulge, h0 + (h1 - h0) * t + bulge, y0 + (y1 - y0) * t, n, 0.10, power)
        for k in range(rows - 1):
            for i in range(n):
                a = k * (n + 1) + i; f.append((a, a + 1, a + n + 2, a + n + 1))
        mesh('vault', v, f, mat, smooth=True, solid=0.05)
        pipe(arch(w1, h1, y1, n, 0.10, power), pipe_r, lip)


def dome(x, y, r):
    """the Hand's ribbed metal ball, on a collar"""
    cylinder(x, y, 0, 0.26, r * 1.25, PLATE, 12, r * 1.05)
    pipe(ring(r * 1.07, 0.27, 28, 0, x, y), 0.026, RED, cyclic=True)
    ball((x, y, 0.30), r, STEEL)
    for i in range(12):
        a = pi * i / 12
        pipe([(x + r * 1.01 * cos(t) * cos(a), y + r * 1.01 * cos(t) * sin(a), 0.30 + r * 1.01 * sin(t)) for t in [pi * j / 20 for j in range(21)]], 0.013, BLACK)


def mast(x, y, h=1.9):
    cylinder(x, y, 0, 0.30, 0.16, PLATE, 8, 0.12)
    for dx, dy, k, r in ((0, 0, 1.0, 0.040), (-0.085, 0.03, 0.80, 0.030), (0.07, 0.05, 0.64, 0.030)):
        cylinder(x + dx, y + dy, 0.2, h * k, r, BLACK, 12, r * 0.75)
        cylinder(x + dx, y + dy, h * k * 0.66, h * k * 0.70, r * 1.5, RED, 12)
        ball((x + dx, y + dy, h * k + 0.02), 0.030, GLOW, 12)


def vents(x, y, along, n=4):
    for i in range(n):
        d = i * 0.10
        box(x + (d if along else 0), x + (d if along else 0) + 0.055, y + (0 if along else d), y + (0 if along else d) + 0.055, 0.14, 0.24, STEEL, 0.006)


def emblem(x, y, r, z=0.152):
    """an eight-sided pad with a red edge and a light triangle, the Brotherhood's landing mark"""
    prism(ring(r, z - 0.02, 8, 0.5, x, y), ring(r, z, 8, 0.5, x, y), VOID, 0)
    pipe(ring(r, z, 8, 0.5, x, y), 0.026, RED, cyclic=True)
    tri = [(x + r * 0.68 * sin(2 * pi * i / 3 + pi), y + r * 0.68 * cos(2 * pi * i / 3 + pi), z + 0.01) for i in range(3)]
    pipe(tri, 0.020, STEEL, cyclic=True)
    pipe(ring(r * 0.20, z + 0.01, 12, 0, x, y), 0.018, STEEL, cyclic=True)


OCT = [(1.46 * x, 1.46 * y) for x, y in ((-0.45, -1), (0.45, -1), (1, -0.45), (1, 0.45), (0.45, 1), (-0.45, 1), (-1, 0.45), (-1, -0.45))]


# ---------------------------------------------------------------- variants
def talon():
    slab(OCT); ramp(); tunnel(-0.30)
    vault([(1.32, 0.30, 0.22, 0.80, 0.74, 0.74), (0.92, 0.66, 0.66, 0.35, 0.92, 1.06), (0.46, 0.84, 0.98, -0.12, 0.98, 1.24), (-0.02, 0.88, 1.14, -0.50, 0.92, 1.20)])
    # four fingers over the hood, knuckled, ending in claws that hang before the mouth
    for s in (-1.0, -0.36, 0.36, 1.0):
        side = abs(s) > 0.5
        a = s * (0.98 if side else 0.80)
        path, rad = [], []
        for k in range(26):
            t = k / 25.0
            y = 1.20 - 2.05 * t
            w = 0.36 + 0.68 * sin(pi * min(1, 0.16 + 0.62 * t)); h = 0.30 + 1.06 * sin(pi * min(1, 0.10 + 0.56 * t))
            droop = max(0.0, t - 0.70) / 0.30
            z = 0.10 + (h * cos(a) ** 0.8 + 0.05) * min(1.0, t / 0.24) ** 0.6 - (0.62 if side else 0.50) * droop ** 1.7
            path.append((w * sin(a) * 1.10 + 0.05 * s * droop, y - 0.10 * droop, z)); rad.append(1.0 if t < 0.72 else max(0.16, 1 - 0.84 * droop ** 1.4))
        pipe(path, 0.088, BLACK, rad)
        pipe([(x, y, z + 0.075 * q) for (x, y, z), q in zip(path[:20], rad[:20])], 0.036, RED)
        for k in (17, 21):
            x, y, z = path[k]; ball((x, y, z), 0.112 if k == 17 else 0.092, RED if k == 17 else BLACK, 16)
        x, y, z = path[17]; ball((x + 0.03, y - 0.05, z + 0.09), 0.034, GLOW, 12)
    dome(-1.06, 0.10, 0.27); mast(1.00, 0.72); vents(1.00, -0.60, False); vents(-1.16, -0.70, False, 3)
    # the cuff: swept crescents behind, as at the Hand's wrist
    for k, (r, z) in enumerate(((1.34, 0.18), (1.12, 0.30), (0.92, 0.42))):
        pipe([(r * sin(t), 0.25 + r * 0.92 * cos(t), z) for t in [(-0.95 + 1.9 * j / 20) for j in range(21)]], 0.050, RED if k != 1 else BLACK)


def drum():
    slab(OCT); ramp(); tunnel(-0.62, 1.7)
    body = prism(ring(1.12, 0.10, 40, 0, 0, 0.20), ring(1.00, 0.98, 40, 0, 0, 0.20), BLACK, 0.05, 'drum')
    wall = prism(ring(1.30, 0.08, 16, 0.5, 0, 0.16), ring(1.20, 0.46, 16, 0.5, 0, 0.16), PLATE, 0.03, 'wall')
    roof = prism(ring(0.96, 0.97, 40, 0, 0, 0.20), ring(0.80, 1.14, 40, 0, 0, 0.20), PLATE, 0.03, 'roof')
    v = arch(MOUTH_W + 0.03, MOUTH_H + 0.03, -2.2, 24, -0.2); w = [(x, 0.9, z) for x, _, z in v]
    tool = prism(v, w, VOID, 0, 'tool')
    for ob in (body, wall, roof): cut(ob, tool)
    pipe(ring(1.005, 0.985, 48, 0, 0, 0.20), 0.045, RED, cyclic=True)
    pipe(ring(0.62, 1.145, 32, 0, 0, 0.20), 0.022, RED, cyclic=True)
    for i in range(16):
        a = 2 * pi * (i + 0.5) / 16
        if sin(a) < -0.55: continue
        pipe([(1.14 * cos(a), 0.20 + 1.14 * sin(a), 0.44), (1.03 * cos(a), 0.20 + 1.03 * sin(a), 0.97)], 0.034, RED if i % 2 else STEEL)
    for k, y in enumerate((-0.98, -0.86)):
        pipe(arch(MOUTH_W + 0.10 + 0.05 * k, MOUTH_H + 0.10 + 0.05 * k, y, 24, 0.04), 0.060, RED if k == 0 else BLACK)
    # red fan plates over the mouth, up onto the roof
    for s in range(-3, 4):
        pipe([(s * 0.105, -0.80, 1.06), (s * 0.085, -0.45, 1.16), (s * 0.055, -0.08, 1.19)], 0.036, RED)
    cylinder(0, 0.30, 1.12, 1.24, 0.22, PLATE, 12, 0.16); ball((0, 0.30, 1.22), 0.13, STEEL)
    mast(1.17, 0.70, 2.0); vents(-1.26, -0.56, False, 3)


def shell():
    slab(OCT); ramp(); tunnel(0.02, 1.4)
    vault([(1.36, 0.50, 0.40, 0.98, 1.00, 0.86), (1.12, 0.94, 0.80, 0.55, 1.22, 1.14), (0.68, 1.12, 1.06, 0.02, 1.24, 1.30)], power=2.6, pipe_r=0.052)
    # the fan of red struts in the open front of the shell
    front = arch(1.22, 1.28, 0.00, 20, 0.10, 2.6); inner = arch(MOUTH_W + 0.06, MOUTH_H + 0.06, 0.02, 20, 0.02)
    f = [(i, i + 1, 21 + i + 1, 21 + i) for i in range(20)]
    mesh('face', front + inner, f, PLATE)
    for i in range(1, 20, 2):
        pipe([front[i], inner[i]], 0.026, RED)
    pipe(inner, 0.055, STEEL)
    for s in (-1, 1):     # side claws reaching forward along the ramp
        path = [(s * (1.20 - 0.10 * t - 0.16 * t ** 3), 0.10 - 1.22 * t, 0.12 + 0.66 * (1 - t) ** 0.8 * (0.4 + t) + 0.10) for t in [k / 14 for k in range(15)]]
        pipe(path, 0.125, BLACK, [1 - 0.8 * (k / 14) ** 1.8 for k in range(15)])
        pipe([(x, y, z + 0.115 * (1 - 0.8 * (k / 14) ** 1.8)) for k, (x, y, z) in enumerate(path)], 0.036, RED)
        for k in (3, 7): x, y, z = path[k]; ball((x, y - 0.02, z + 0.13), 0.034, GLOW, 12)
    dome(-1.12, 0.78, 0.24); mast(1.22, 0.62, 2.0)


{'talon': talon, 'drum': drum, 'shell': shell}[VARIANT]()

# the ground: cuts away everything below it except what is seen through the ramp's opening
hold = bpy.data.materials.new('hold'); hold.use_nodes = True
hn = hold.node_tree; hn.nodes.clear(); hn.links.new(hn.nodes.new('ShaderNodeHoldout').outputs[0], hn.nodes.new('ShaderNodeOutputMaterial').inputs[0])
for x0, x1, y0, y1 in ((-9, -MOUTH_W, -9, 9), (MOUTH_W, 9, -9, 9), (-MOUTH_W, MOUTH_W, -9, RAMP0), (-MOUTH_W, MOUTH_W, 1.3, 9)):
    g = mesh('ground', [(x0, y0, 0), (x1, y0, 0), (x1, y1, 0), (x0, y1, 0)], [(0, 1, 2, 3)], hold)
    g.visible_shadow = False; g.visible_diffuse = False; g.visible_glossy = False

# ---------------------------------------------------------------- light, camera, render
cam = bpy.data.cameras.new('cam'); cam.type = 'ORTHO'; cam.ortho_scale = 192 / (48 / math.sqrt(2)); cam.clip_end = 100
co = bpy.data.objects.new('cam', cam); scene.collection.objects.link(co); scene.camera = co
view = Vector((-cos(math.radians(30)) / math.sqrt(2), cos(math.radians(30)) / math.sqrt(2), -0.5))
co.rotation_euler = view.to_track_quat('-Z', 'Y').to_euler()
co.location = Vector((0, 0, 0.62)) - view * 30

sun = bpy.data.lights.new('sun', 'SUN'); sun.energy = 5.2; sun.angle = 0.05; sun.color = (1.0, 0.97, 0.90)
so = bpy.data.objects.new('sun', sun); scene.collection.objects.link(so)
so.rotation_euler = Vector((0.95, 0.10, -0.92)).to_track_quat('-Z', 'Y').to_euler()      # from the left of the screen, as in the stock art
w = bpy.data.worlds.new('w'); scene.world = w; w.use_nodes = True
w.node_tree.nodes['Background'].inputs[0].default_value = (0.62, 0.68, 0.80, 1); w.node_tree.nodes['Background'].inputs[1].default_value = 0.75

scene.render.engine = 'CYCLES'; scene.cycles.device = 'CPU'; scene.cycles.samples = SAMPLES; scene.cycles.use_denoising = True
scene.render.film_transparent = True; scene.view_settings.view_transform = 'Standard'
scene.render.resolution_x, scene.render.resolution_y = 192 * SCALE, 144 * SCALE; scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = 'PNG'; scene.render.image_settings.color_mode = 'RGBA'; scene.render.filepath = OUT
bpy.ops.render.render(write_still=True)
bpy.ops.wm.save_as_mainfile(filepath=OUT[:-3] + 'blend')
print('DONE', VARIANT)
