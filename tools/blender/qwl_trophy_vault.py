"""The relics' trophy room (PROFILE > RELICS), built and rendered: the
backdrop behind the relics (qwl_assets.py's trophy-chamber reads the render).

A vault in cool steel: a polished floor, its panels grooved, the lights in
it; the back wall, five niches in it where the relics hang (the middle one's
big, the others' the side columns' places, Relics_Draw's), each a plinth on
its floor and a thin light round its edge; ribbed walls and the ceiling's
light strips running back to it. Neutral, so the relics' own colours (the
page adds them, their columns and glows) carry the room.

  blender -b --factory-startup -P qwl_trophy_vault.py -- OUT.png [W H SAMPLES]
"""

import math
import sys

import bpy

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = argv[0] if argv else '//trophy-vault.png'
W = int(argv[1]) if len(argv) > 1 else 2560
H = int(argv[2]) if len(argv) > 2 else 1440
SAMPLES = int(argv[3]) if len(argv) > 3 else 256

# the camera: level, looking at the back wall this far ahead. On the back
# wall the picture is 2 * HALF_W wide, 2 * HALF_H tall; screen places (x from
# the middle and y down, fractions of the picture: Relics_Draw's) land there,
# its eye high enough that the floor meets the wall at FLOOR_Y.
BACK, LENS, SENSOR, FLOOR_Y = 22.0, 28.0, 36.0, 0.80
HALF_W = BACK * SENSOR / 2 / LENS
HALF_H = HALF_W * H / W
EYE = (FLOOR_Y - 0.5) * 2 * HALF_H
# the niches, where the relics hang: across (from the middle), wide, the
# top (y), the top of the plinth under it (y). The middle one's; the inner
# side columns'; the outer ones'.
NICHES = [(0.0, 0.15, 0.20, 0.745), (-0.17, 0.095, 0.33, 0.605), (0.17, 0.095, 0.33, 0.605),
          (-0.30, 0.08, 0.36, 0.59), (0.30, 0.08, 0.36, 0.59)]
HALL = 0.39                                   # the side walls: this far out (of the picture's width) at the back wall
CEIL_Y = 0.12                                 # the ceiling meets the back wall here

STEEL = (0.05, 0.058, 0.074)
LIGHT = (0.72, 0.86, 1.0)                     # the trims: a cool white


def X(f):
    return f * 2 * HALF_W


def Z(y):
    return EYE - (y - 0.5) * 2 * HALF_H


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, base, metal=0.8, rough=0.3, coat=0.0, emit=None, strength=0.0, grooves=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    p = nt.nodes['Principled BSDF']
    p.inputs['Base Color'].default_value = (*base, 1)
    p.inputs['Metallic'].default_value = metal
    p.inputs['Roughness'].default_value = rough
    p.inputs['Coat Weight'].default_value = coat
    p.inputs['Coat Roughness'].default_value = 0.05
    if emit:
        p.inputs['Emission Color'].default_value = (*emit, 1)
        p.inputs['Emission Strength'].default_value = strength
    if grooves:
        # panel grooves: a brick texture's mortar, darker and sunk (the bump), in object space
        scale, mortar = grooves
        tc = nt.nodes.new('ShaderNodeTexCoord')
        br = nt.nodes.new('ShaderNodeTexBrick')
        br.inputs['Scale'].default_value = scale
        br.inputs['Mortar Size'].default_value = mortar
        br.inputs['Mortar Smooth'].default_value = 0.1
        br.inputs['Brick Width'].default_value = 1.0
        br.inputs['Row Height'].default_value = 1.0
        br.offset = 0.0
        br.inputs['Color1'].default_value = (1, 1, 1, 1)
        br.inputs['Color2'].default_value = (1, 1, 1, 1)
        br.inputs['Mortar'].default_value = (0, 0, 0, 1)
        nt.links.new(tc.outputs['Object'], br.inputs['Vector'])
        mix = nt.nodes.new('ShaderNodeMix')
        mix.data_type = 'RGBA'
        mix.inputs['A'].default_value = (base[0] * 0.25, base[1] * 0.25, base[2] * 0.25, 1)
        mix.inputs['B'].default_value = (*base, 1)
        nt.links.new(br.outputs['Fac'], mix.inputs['Factor'])
        nt.links.new(mix.outputs['Result'], p.inputs['Base Color'])
        bump = nt.nodes.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value = 0.6
        bump.inputs['Distance'].default_value = 0.02
        nt.links.new(br.outputs['Fac'], bump.inputs['Height'])
        nt.links.new(bump.outputs['Normal'], p.inputs['Normal'])
    return m


def box(name, loc, size, mat, bevel=0.03):
    bpy.ops.mesh.primitive_cube_add(location=loc)
    o = bpy.context.object
    o.name = name
    o.scale = (size[0] / 2, size[1] / 2, size[2] / 2)
    bpy.ops.object.transform_apply(scale=True)
    if bevel:
        b = o.modifiers.new('bevel', 'BEVEL')
        b.width = bevel
        b.segments = 3
        b.limit_method = 'ANGLE'
    o.data.materials.append(mat)
    return o


def cylinder(name, loc, r, depth, mat, bevel=0.02):
    bpy.ops.mesh.primitive_cylinder_add(vertices=96, radius=r, depth=depth, location=loc)
    o = bpy.context.object
    o.name = name
    if bevel:
        b = o.modifiers.new('bevel', 'BEVEL')
        b.width = bevel
        b.segments = 3
        b.limit_method = 'ANGLE'
    bpy.ops.object.shade_smooth()
    o.data.materials.append(mat)
    return o


def build():
    floor_m = material('floor', (0.022, 0.026, 0.034), metal=0.6, rough=0.12, coat=0.7, grooves=(0.35, 0.01))
    wall_m = material('wall', STEEL, metal=0.85, rough=0.3, grooves=(0.45, 0.006))
    rib_m = material('rib', (0.07, 0.08, 0.1), metal=0.95, rough=0.2)
    dark_m = material('recess', (0.016, 0.019, 0.026), metal=0.7, rough=0.35, grooves=(1.2, 0.01))
    trim_m = material('trim', (0, 0, 0), metal=0, rough=0.5, emit=LIGHT, strength=16)
    trim_soft = material('trim-soft', (0, 0, 0), metal=0, rough=0.5, emit=LIGHT, strength=5)
    trim_wall = material('trim-wall', (0, 0, 0), metal=0, rough=0.5, emit=LIGHT, strength=1.6)   # the side walls': quieter (the name plate's over them)
    plinth_m = material('plinth', (0.08, 0.09, 0.11), metal=1.0, rough=0.14, coat=0.5)

    cam_y, yb = -BACK, 0.0                         # the camera at -BACK, the back wall's face at 0
    hw, ceil = X(HALL), Z(CEIL_Y)
    near = cam_y - 2
    length = yb - near

    # the room: floor, back wall, side walls, ceiling
    box('floor', (0, near + length / 2, -0.1), (hw * 2 + 2, length, 0.2), floor_m, bevel=0)
    box('back', (0, yb + 0.5, ceil / 2), (hw * 2 + 2, 1.0, ceil + 0.4), wall_m, bevel=0)
    for s in (-1, 1):
        box(f'wall{s}', (s * (hw + 0.5), near + length / 2, ceil / 2), (1.0, length, ceil + 0.4), wall_m, bevel=0)
    box('ceiling', (0, near + length / 2, ceil + 0.2), (hw * 2 + 2, length, 0.4), wall_m, bevel=0)

    # the niches: a dark recess framed in the wall (posts and a lintel standing out of it, a light
    # along their inner edge), a light from its top falling on the plinth (a pedestal under it, the side ones)
    for fx, wf, ty, py in NICHES:
        x, nw, top, pz = X(fx), X(wf), Z(ty), Z(py)
        mid = fx == 0
        box(f'recess{fx}', (x, yb - 0.1, top / 2), (nw, 0.4, top), dark_m, bevel=0.02)
        for s in (-1, 1):
            box(f'post{fx}{s}', (x + s * (nw / 2 + 0.2), yb - 0.35, top / 2 + 0.15), (0.4, 0.6, top + 0.3), rib_m, bevel=0.06)
            box(f'trimv{fx}{s}', (x + s * (nw / 2 + 0.005), yb - 0.4, top / 2), (0.04, 0.05, top - 0.3), trim_m, bevel=0)
        box(f'lintel{fx}', (x, yb - 0.35, top + 0.3), (nw + 0.8, 0.6, 0.45), rib_m, bevel=0.06)
        box(f'trimh{fx}', (x, yb - 0.4, top - 0.01), (nw - 0.08, 0.05, 0.04), trim_m, bevel=0)
        r = nw * (0.3 if mid else 0.36)
        py0 = yb - 0.6 - r
        if not mid:   # a pedestal up to the plinth
            box(f'pedestal{fx}', (x, py0, (pz - 0.3) / 2), (r * 1.5, r * 1.5, pz - 0.3), rib_m, bevel=0.05)
        cylinder(f'plinth{fx}', (x, py0, pz - 0.18), r * 1.15, 0.24, plinth_m)
        cylinder(f'plinth-top{fx}', (x, py0, pz - 0.03), r * 0.9, 0.08, plinth_m)
        cylinder(f'plinth-ring{fx}', (x, py0, pz - 0.075), r * 0.92, 0.02, trim_soft, bevel=0)
        bpy.ops.object.light_add(type='SPOT', location=(x, yb - 0.5, top - 0.2))
        sp = bpy.context.object
        sp.data.energy = 900 if mid else 380
        sp.data.spot_size = math.radians(70)
        sp.data.spot_blend = 0.9
        sp.data.color = LIGHT

    # the side walls: ribs standing out, a thin light along each, running toward us
    for s in (-1, 1):
        for i in range(12):
            y = yb - 2.0 - i * 2.4
            box(f'rib{s}{i}', (s * (hw - 0.2), y, ceil / 2), (0.4, 0.5, ceil), rib_m, bevel=0.05)
            box(f'ribline{s}{i}', (s * (hw - 0.41), y, ceil / 2), (0.02, 0.06, ceil - 1.2), trim_wall, bevel=0)
        box(f'skirt{s}', (s * (hw - 0.05), near + length / 2, 0.06), (0.05, length, 0.04), trim_soft, bevel=0)

    # the ceiling: light strips running back to the wall, a beam over each
    for f in (-0.27, -0.09, 0.09, 0.27):
        box(f'strip{f}', (X(f), near + length / 2, ceil - 0.02), (0.1, length, 0.04), trim_m, bevel=0)

    # soft light from above the room and from behind us, cool
    bpy.ops.object.light_add(type='AREA', location=(0, yb - 9, ceil - 0.3))
    a = bpy.context.object
    a.data.energy = 3500
    a.data.size = 14
    a.data.color = LIGHT
    bpy.ops.object.light_add(type='AREA', location=(0, cam_y + 3, EYE + 3), rotation=(math.radians(75), 0, 0))
    f = bpy.context.object
    f.data.energy = 700
    f.data.size = 12
    f.data.color = (0.8, 0.88, 1.0)

    world = bpy.data.worlds.new('world')
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs['Color'].default_value = (0.004, 0.005, 0.008, 1)
    bpy.context.scene.world = world

    bpy.ops.object.camera_add(location=(0, cam_y, EYE), rotation=(math.radians(90), 0, 0))
    cam = bpy.context.object
    cam.data.lens = LENS
    cam.data.sensor_width = SENSOR
    cam.data.sensor_fit = 'HORIZONTAL'
    cam.data.clip_end = 200
    bpy.context.scene.camera = cam


def render():
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    prefs = bpy.context.preferences.addons['cycles'].preferences
    for kind in ('OPTIX', 'CUDA'):
        try:
            prefs.compute_device_type = kind
            break
        except TypeError:
            continue
    prefs.get_devices()
    for d in prefs.devices:
        d.use = True
    sc.cycles.device = 'GPU'
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = 'AgX'
    sc.view_settings.look = 'AgX - Medium High Contrast'
    sc.render.resolution_x, sc.render.resolution_y = W, H
    sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGB'
    sc.render.filepath = OUT
    bpy.ops.render.render(write_still=True)


clear()
build()
render()
