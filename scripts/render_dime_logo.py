# Render the DIME logo with Blender Cycles: a blue keycap with DIME on a satin US dime.
# scripts/make_dime_logo.py starts this script. To run it alone:
#   blender -b -P scripts/render_dime_logo.py -- <folder> <scene> <pixels> <samples>
# <folder> has the maps tone.png, field.png and relief.png from make_dime_logo.py. It receives <scene>.png.
# <scene> is logo (the full picture), coin (the coin only) or key (the key without letters).
# The coin photo gives all details of the portrait and the text. This script adds only the light and the coin edge.
# The letters use the font Segoe UI Black from Windows.
import bmesh
import bpy
import math
import os
import sys
from mathutils import Matrix, Vector

WORK, SCENE, PIXELS, SAMPLES = sys.argv[sys.argv.index('--') + 1:]
FONT = os.path.join(os.environ['WINDIR'], 'Fonts', 'seguibl.ttf')
KEY_HALF_WIDTH = .60       # The coin radius is 1.
KEY_BLUE = '316FB4'

bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene
S.render.engine = 'CYCLES'
try:
    prefs = bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type = 'OPTIX'
    prefs.get_devices()
    for d in prefs.devices: d.use = d.type == 'OPTIX'
    S.cycles.device = 'GPU'
except Exception as e:
    print('No OptiX device. Blender uses the CPU.', e)
S.cycles.samples = int(SAMPLES)
S.cycles.use_denoising = False
S.cycles.use_adaptive_sampling = False
S.cycles.filter_width = 1.2
S.render.film_transparent = True
S.render.resolution_x = S.render.resolution_y = int(PIXELS)
S.render.image_settings.file_format = 'PNG'
S.render.image_settings.color_mode = 'RGBA'
S.render.image_settings.color_depth = '16'
S.view_settings.view_transform = 'Standard'
S.view_settings.look = 'None'

def lin(h):
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple(x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4 for x in c) + (1,)

def img(name):
    i = bpy.data.images.load(os.path.join(WORK, name))
    i.colorspace_settings.name = 'Non-Color'
    return i

def material(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, m.node_tree.nodes, m.node_tree.links, m.node_tree.nodes['Principled BSDF']

def revolve(rings, cap_top=True, cap_bottom=True):
    """Build a mesh from a list of closed rings of equal length, top centre first."""
    me = bpy.data.meshes.new('m')
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in ring] for ring in rings]
    n = len(rings[0])
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], b[i], b[j], a[j]))
    if cap_top:
        z = sum(v.co.z for v in vs[0]) / n
        c = bm.verts.new((0, 0, z))
        for i in range(n): bm.faces.new((c, vs[0][i], vs[0][(i + 1) % n]))
    if cap_bottom: bm.faces.new(list(reversed(vs[-1])))
    bm.normal_update()
    for f in bm.faces: f.smooth = True
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new('o', me)
    S.collection.objects.link(o)
    return o

def satin():
    """Satin silver coin: the photo gives the detail, and the relief map shapes the light."""
    m, N, K, B = material('coin')
    tc = N.new('ShaderNodeTexCoord'); mp = N.new('ShaderNodeMapping')
    k = 1000 / 2048
    mp.inputs['Scale'].default_value = (k, k, 1); mp.inputs['Location'].default_value = (.5, .5, 0)
    K.new(tc.outputs['Object'], mp.inputs['Vector'])
    def tex(f):
        t = N.new('ShaderNodeTexImage'); t.image = img(f); t.extension = 'EXTEND'; t.interpolation = 'Cubic'
        K.new(mp.outputs['Vector'], t.inputs['Vector']); return t.outputs['Color']
    def ramp(sock, stops):
        c = N.new('ShaderNodeValToRGB'); K.new(sock, c.inputs['Fac']); e = c.color_ramp.elements
        e[0].position, e[0].color = stops[0][0], stops[0][1] + (1,)
        e[1].position, e[1].color = stops[-1][0], stops[-1][1] + (1,)
        for p, q in stops[1:-1]: e.new(p).color = q + (1,)
        return c.outputs['Color']
    warm = lambda v: (v, v * .985, v * .945)
    tone = ramp(tex('tone.png'), [(.0, warm(.03)), (.35, warm(.26)), (.62, warm(.74)), (.85, warm(.95)), (1, warm(1.0))])
    x = N.new('ShaderNodeMix'); x.data_type = 'RGBA'
    K.new(tex('field.png'), x.inputs['Factor']); K.new(tone, x.inputs['A']); x.inputs['B'].default_value = warm(.80) + (1,)
    ao = N.new('ShaderNodeAmbientOcclusion'); ao.inputs['Distance'].default_value = .42; ao.samples = 12   # contact shadow of the key
    pw = N.new('ShaderNodeMath'); pw.operation = 'POWER'; pw.inputs[1].default_value = 2.8; K.new(ao.outputs['AO'], pw.inputs[0])
    mu = N.new('ShaderNodeMix'); mu.data_type = 'RGBA'; mu.blend_type = 'MULTIPLY'; mu.inputs['Factor'].default_value = 1
    K.new(x.outputs['Result'], mu.inputs['A']); K.new(pw.outputs[0], mu.inputs['B'])
    K.new(mu.outputs['Result'], B.inputs['Base Color'])
    bp = N.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = 1; bp.inputs['Distance'].default_value = .045
    K.new(tex('relief.png'), bp.inputs['Height']); K.new(bp.outputs['Normal'], B.inputs['Normal'])
    B.inputs['Metallic'].default_value = 1; B.inputs['Roughness'].default_value = .42
    return m

def coin(mat, T=.17, dome=.03):
    REEDS, SUB = 118, 10
    n = REEDS * SUB
    def ring(r, z, amp=0.0):
        out = []
        for i in range(n):
            t = 2 * math.pi * i / n
            q = r + amp * (.5 + .5 * math.tanh(2.2 * math.cos(REEDS * t)) / math.tanh(2.2))
            out.append((q * math.cos(t), q * math.sin(t), z))
        return out
    rings = [ring(r, dome * (1 - (r / .92) ** 2)) for r in [.02 + .9 * i / 40 for i in range(41)]]
    H = .038
    rings += [ring(.93, .003), ring(.942, H * .85), ring(.948, H), ring(.955, H + .002), ring(.975, H + .002)]
    rings += [ring(.988, H - .003, .001), ring(.996, H - .012, .006), ring(1.0, H - .022, .012)]
    rings += [ring(1.0, z, .013) for z in (H - .03, H - T * .5, H - T + .03)]
    rings += [ring(1.0, H - T + .022, .012), ring(.99, H - T + .004, .004), ring(.97, H - T), ring(.5, H - T)]
    o = revolve(rings)
    o.name = 'coin'
    o.data.materials.append(mat)
    m, N, K, B = material('edge')
    B.inputs['Base Color'].default_value = (.80, .79, .76, 1)
    B.inputs['Metallic'].default_value = 1; B.inputs['Roughness'].default_value = .36
    o.data.materials.append(m)
    for f in o.data.polygons:
        c = f.center
        if math.hypot(c.x, c.y) > .98 or c.z < -.02: f.material_index = 1
    return o

def rrect(a, rad, n=720):
    """Rounded square of half size a, sampled by angle."""
    pts = []
    for i in range(n):
        t = 2 * math.pi * (i + .5) / n
        c, s = math.cos(t), math.sin(t)
        k = a / max(abs(c), abs(s))
        x, y = k * c, k * s
        q = a - rad
        if abs(x) > q and abs(y) > q:
            # ray against the corner circle
            cx, cy = math.copysign(q, x), math.copysign(q, y)
            b = c * cx + s * cy
            k = b + math.sqrt(max(0, b * b - (cx * cx + cy * cy - rad * rad)))
            x, y = k * c, k * s
        pts.append((x, y))
    return pts

def plastic(name, col, rough, coat):
    """Key plastic with a thin clear coat."""
    m, N, K, B = material(name)
    B.inputs['Base Color'].default_value = col
    B.inputs['Roughness'].default_value = rough
    B.inputs['Coat Weight'].default_value = coat
    B.inputs['Coat Roughness'].default_value = .18
    B.inputs['Subsurface Weight'].default_value = .06
    B.inputs['Subsurface Radius'].default_value = (.1, .1, .1)
    return m

def keycap(mat, base, top, H, rb, rt, dish, bevel, back):
    """Keycap with its top edge at z = 0. back moves the base down, so the front side is long."""
    n = 720
    sq = lambda a, rad, z: [(x, y, z) for x, y in rrect(a, rad, n)]
    outer = rrect(top - bevel, max(rt - bevel, .03), n)
    rings = []
    for i in range(1, 41):
        f = i / 40
        rings.append([(x * f, y * f, -dish * (1 - (f * x / (top - bevel)) ** 2) * (1 - (f * y / (top - bevel)) ** 2)) for x, y in outer])
    for i in range(1, 9):
        a = math.pi / 2 * i / 8 * .86
        d = bevel * math.sin(a)
        rings.append(sq(top - bevel + d, max(rt - bevel, .03) + d, -bevel * (1 - math.cos(a))))
    z0 = rings[-1][0][2]
    a0 = max(p[0] for p in rings[-1])
    for i in range(1, 25):
        f = i / 24
        g = f ** 1.12
        rings.append([(x, y - back * g, z) for x, y, z in sq(a0 + (base - a0) * g, rt + (rb - rt) * f, z0 + (-H - z0) * f)])
    for a, b, z in ((base - .004, rb, -H - .02), (base - .03, rb - .02, -H - .04)):
        rings.append([(x, y - back, q) for x, y, q in sq(a, b, z)])
    o = revolve(rings, cap_top=True)
    o.name = 'key'
    o.data.materials.append(mat)
    return o

def area(loc, target, size, power, col=(1, 1, 1), sy=None):
    l = bpy.data.lights.new('a', 'AREA'); l.energy = power; l.color = col
    l.shape = 'RECTANGLE'; l.size = size; l.size_y = sy or size
    o = bpy.data.objects.new('a', l); S.collection.objects.link(o)
    o.location = loc
    o.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    return o

def world(stops, strength=1.0, axis=(-.6, .8, 0)):
    """Gradient environment along one direction. stops = [(-1..1, grey or rgb)]"""
    w = bpy.data.worlds.new('w'); S.world = w; w.use_nodes = True
    N, K = w.node_tree.nodes, w.node_tree.links
    bg = N['Background']; bg.inputs['Strength'].default_value = strength
    tc = N.new('ShaderNodeTexCoord'); d = N.new('ShaderNodeVectorMath'); d.operation = 'DOT_PRODUCT'
    d.inputs[1].default_value = Vector(axis).normalized()
    K.new(tc.outputs['Generated'], d.inputs[0])
    mr = N.new('ShaderNodeMapRange'); mr.inputs['From Min'].default_value = -1
    K.new(d.outputs['Value'], mr.inputs['Value'])
    cr = N.new('ShaderNodeValToRGB'); K.new(mr.outputs[0], cr.inputs['Fac'])
    cr.color_ramp.interpolation = 'EASE'
    e = cr.color_ramp.elements
    while len(e) > 1: e.remove(e[-1])
    for i, (h, c) in enumerate(stops):
        c = (c, c, c, 1) if not isinstance(c, tuple) else c + (1,)
        k = e[0] if i == 0 else e.new((h + 1) / 2)
        k.position = (h + 1) / 2; k.color = c
    K.new(cr.outputs['Color'], bg.inputs['Color'])

def word(text, mat, width, depth, bevel, spacing):
    """Solid letters, centred on the origin, with their back at z = 0 and the given total width."""
    cu = bpy.data.curves.new('t', 'FONT'); cu.body = text
    cu.font = bpy.data.fonts.load(FONT)
    cu.space_character = spacing
    cu.resolution_u = 24
    o = bpy.data.objects.new('t', cu); S.collection.objects.link(o)
    bpy.context.view_layer.update()
    k = width / o.dimensions.x
    cu.size = k
    cu.extrude, cu.bevel_depth, cu.bevel_resolution = depth / 2, bevel, 4
    cu.offset = -bevel * .5
    bpy.context.view_layer.update()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(o)
    xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    for v in me.vertices: v.co = (v.co.x - cx, v.co.y - cy, v.co.z + depth / 2)
    o = bpy.data.objects.new('word', me); S.collection.objects.link(o)
    me.materials.clear(); me.materials.append(mat)
    return o

def blue_key(half, letters):
    """Keycap with its base at z = 0. The word DIME is on its top."""
    H, back = .62, .22
    parts = [keycap(plastic('blue', lin(KEY_BLUE), .4, .25), base=1.0, top=.77, H=H, rb=.13, rt=.15, dish=.035, bevel=.05, back=back)]
    if letters:
        w = word('DIME', plastic('white', (1, 1, 1, 1), .5, 0), width=1.38, depth=.035, bevel=.008, spacing=1.03)
        w.location = (0, 0, -.03)
        parts.append(w)
    bpy.context.view_layer.update()
    for o in parts:
        o.visible_glossy = False          # The coin must not show a blue reflection.
        o.matrix_world = Matrix.Scale(half, 4) @ Matrix.Translation((0, back / 2, H + .04)) @ o.matrix_world

world([(-1, .03), (-.5, .10), (-.15, .34), (.15, .60), (.5, .92), (1, .6)], .85)
area((-2.2, 2.6, 3.0), (0, 0, 0), .8, 125)
area((2.8, -2.0, 2.6), (0, 0, 0), 1.6, 9, (.92, .96, 1))
if SCENE in ('logo', 'coin'): coin(satin()).visible_glossy = False
if SCENE == 'logo': blue_key(KEY_HALF_WIDTH, True)
if SCENE == 'key': blue_key(1.0, False)

camera = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))
S.collection.objects.link(camera)
camera.location = (0, 0, 12)
camera.data.lens = 170 if SCENE == 'key' else 190
S.camera = camera

S.render.filepath = os.path.join(WORK, SCENE + '.png')
bpy.ops.render.render(write_still=True)
