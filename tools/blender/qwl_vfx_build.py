"""Renders a QWLeague UI effect (VFX Lab) frame by frame. Runs inside Blender
(headless): tools/qwl_vfx.py starts it as

  blender -b --factory-startup --python qwl_vfx_build.py -- \\
      --effect <name> --out <dir> [--size PX] [--frames N] [--fps F] [--seed S]

and writes <dir>/0000.png ... : light on black, for the UI to add over what's
below (UI_BlendAdd). Every effect is built here, in code, from a seed: the same
arguments render the same frames, so a contact sheet of one run can be compared
with the next.

The scene is flat on purpose: an orthographic camera looks down at the XY plane
(10 units across, +Y up the screen), and every element is an emitter whose
colour and brightness are keyframed per frame through its object colour (RGB,
A = brightness), so one material serves them all. Bloom is the compositor's.
"""
import argparse
import math
import random
import sys

import bpy
from mathutils import Vector

VIEW = 10.0   # world units across the frame


def args():
    ap = argparse.ArgumentParser()
    ap.add_argument("--effect", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", type=int, default=480)
    ap.add_argument("--frames", type=int, default=60)
    ap.add_argument("--fps", type=float, default=30.0)
    ap.add_argument("--seed", type=int, default=7)
    return ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])


# ---------------------------------------------------------------- colour

def lin(hexrgb):
    """0xRRGGBB (sRGB, the theme's) -> linear RGB."""
    def c(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return (c((hexrgb >> 16) & 255), c((hexrgb >> 8) & 255), c(hexrgb & 255))


WHITE = (1.0, 1.0, 1.0)
GOLD = lin(0xf5b400)      # QWL_HEX_TIER_GOLD
ACCENT = lin(0xff3b1f)    # QWL_HEX_ACCENT
EMBER = lin(0xff7a2a)


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def ramp(stops, t):
    """Colour along [(t, rgb), ...] at t."""
    if t <= stops[0][0]:
        return stops[0][1]
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        if t <= t1:
            return mix(c0, c1, (t - t0) / max(t1 - t0, 1e-6))
    return stops[-1][1]


def clamp01(v):
    return max(0.0, min(1.0, v))


def ease_out(t, p=3.0):
    return 1.0 - (1.0 - clamp01(t)) ** p


def ease_in(t, p=2.0):
    return clamp01(t) ** p


def fade(t, a_in, a_out):
    """0 -> 1 over the first a_in of a life, 1 -> 0 over its last a_out."""
    t = clamp01(t)
    return min(clamp01(t / a_in) if a_in > 0 else 1.0, clamp01((1.0 - t) / a_out) if a_out > 0 else 1.0)


# ---------------------------------------------------------------- scene

def scene_setup(a):
    sc = bpy.context.scene
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    sc.render.engine = "BLENDER_EEVEE"
    sc.render.resolution_x = sc.render.resolution_y = a.size
    sc.render.resolution_percentage = 100
    sc.render.fps = int(round(a.fps))
    sc.render.film_transparent = False
    sc.render.use_motion_blur = True
    sc.render.motion_blur_shutter = 0.5
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGB"
    sc.eevee.taa_render_samples = 32
    sc.eevee.motion_blur_steps = 4      # fast sparks smear, not dot
    sc.frame_start, sc.frame_end = 0, a.frames - 1
    try:
        sc.view_settings.view_transform = "AgX"
        sc.view_settings.look = "AgX - Punchy"
    except TypeError:
        pass
    world = bpy.data.worlds.new("black")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.0
    sc.world = world

    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = VIEW
    cam.location = (0, 0, 20)
    sc.collection.objects.link(cam)
    sc.camera = cam
    bloom(sc)
    return sc


def bloom(sc):
    ng = bpy.data.node_groups.new("bloom", "CompositorNodeTree")
    ng.interface.new_socket("Image", in_out="OUTPUT", socket_type="NodeSocketColor")
    rl = ng.nodes.new("CompositorNodeRLayers")
    out = ng.nodes.new("NodeGroupOutput")
    wide = ng.nodes.new("CompositorNodeGlare")   # the halo round everything bright
    tight = ng.nodes.new("CompositorNodeGlare")  # ...and a hot rim close in
    for g, size, strength in ((wide, 0.7, 0.35), (tight, 0.3, 0.6)):
        g.inputs["Type"].default_value = "Bloom"
        g.inputs["Quality"].default_value = "High"
        g.inputs["Threshold"].default_value = 0.6
        g.inputs["Size"].default_value = size
        g.inputs["Strength"].default_value = strength
    ng.links.new(rl.outputs["Image"], tight.inputs["Image"])
    ng.links.new(tight.outputs["Image"], wide.inputs["Image"])
    ng.links.new(wide.outputs["Image"], out.inputs[0])
    sc.compositing_node_group = ng


def material(name, profile):
    """An emitter lit by its object colour: RGB its colour, A its brightness.

    profile "flat": even over the mesh (rays, streaks, the sigil).
    profile "facet": brighter where a face turns edge-on (shards: crystal).
    profile "soft": a radial glow over a 2x2 plane; the object's custom
        properties `ring` (band radius, 0 = a disc) and `band` (its width)
        shape it into a disc or a ring.
    """
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    em = nt.nodes.new("ShaderNodeEmission")
    info = nt.nodes.new("ShaderNodeObjectInfo")
    k = nt.nodes.new("ShaderNodeMath")
    k.operation = "MULTIPLY"
    nt.links.new(info.outputs["Color"], em.inputs["Color"])
    nt.links.new(info.outputs["Alpha"], k.inputs[0])
    k.inputs[1].default_value = 1.0
    if profile == "facet":
        lw = nt.nodes.new("ShaderNodeLayerWeight")
        lw.inputs["Blend"].default_value = 0.35
        rim = nt.nodes.new("ShaderNodeMapRange")
        rim.inputs["To Min"].default_value = 0.35
        nt.links.new(lw.outputs["Facing"], rim.inputs["Value"])
        nt.links.new(rim.outputs["Result"], k.inputs[1])
    elif profile == "soft":
        tc = nt.nodes.new("ShaderNodeTexCoord")
        ln = nt.nodes.new("ShaderNodeVectorMath")
        ln.operation = "LENGTH"
        nt.links.new(tc.outputs["Object"], ln.inputs[0])
        ring = nt.nodes.new("ShaderNodeAttribute")
        ring.attribute_type = "OBJECT"
        ring.attribute_name = "ring"
        band = nt.nodes.new("ShaderNodeAttribute")
        band.attribute_type = "OBJECT"
        band.attribute_name = "band"
        # exp(-((r - ring) / band)^2)
        d = nt.nodes.new("ShaderNodeMath"); d.operation = "SUBTRACT"
        q = nt.nodes.new("ShaderNodeMath"); q.operation = "DIVIDE"
        sq = nt.nodes.new("ShaderNodeMath"); sq.operation = "MULTIPLY"
        neg = nt.nodes.new("ShaderNodeMath"); neg.operation = "MULTIPLY"; neg.inputs[1].default_value = -1.0
        ex = nt.nodes.new("ShaderNodeMath"); ex.operation = "EXPONENT"
        nt.links.new(ln.outputs["Value"], d.inputs[0])
        nt.links.new(ring.outputs["Fac"], d.inputs[1])
        nt.links.new(d.outputs[0], q.inputs[0])
        nt.links.new(band.outputs["Fac"], q.inputs[1])
        nt.links.new(q.outputs[0], sq.inputs[0])
        nt.links.new(q.outputs[0], sq.inputs[1])
        nt.links.new(sq.outputs[0], neg.inputs[0])
        nt.links.new(neg.outputs[0], ex.inputs[0])
        nt.links.new(ex.outputs[0], k.inputs[1])
        m.surface_render_method = "BLENDED"
        tr = nt.nodes.new("ShaderNodeBsdfTransparent")
        add = nt.nodes.new("ShaderNodeAddShader")
        nt.links.new(em.outputs[0], add.inputs[0])
        nt.links.new(tr.outputs[0], add.inputs[1])
        em_out = add
    nt.links.new(k.outputs[0], em.inputs["Strength"])
    nt.links.new((em_out if profile == "soft" else em).outputs[0], out.inputs["Surface"])
    return m


def mesh_object(name, verts, faces, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def plane(name, mat):
    return mesh_object(name, [(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)], [(0, 1, 2, 3)], mat)


def taper(name, mat, w0=1.0, w1=0.0):
    """A strip from the origin up +Y to y=1, w0 wide at its foot, w1 at its tip."""
    return mesh_object(name, [(-w0 / 2, 0, 0), (w0 / 2, 0, 0), (w1 / 2, 1, 0), (-w1 / 2, 1, 0)], [(0, 1, 2, 3)], mat)


def hex_prism(name, mat, depth=0.35):
    v = []
    for z in (-depth / 2, depth / 2):
        v += [(math.cos(math.radians(60 * i + 30)), math.sin(math.radians(60 * i + 30)), z) for i in range(6)]
    f = [tuple(range(6)), tuple(range(11, 5, -1))] + [(i, (i + 1) % 6, 6 + (i + 1) % 6, 6 + i) for i in range(6)]
    return mesh_object(name, v, f, mat)


def hex_outline(name, mat, width=0.06):
    """A pointy-top hexagon's outline, radius 1 to its corners (the rank badge's shape)."""
    o = [(math.cos(math.radians(60 * i + 90)), math.sin(math.radians(60 * i + 90))) for i in range(6)]
    k = 1.0 - width
    v = [(x, y, 0) for x, y in o] + [(x * k, y * k, 0) for x, y in o]
    return mesh_object(name, v, [(i, (i + 1) % 6, 6 + (i + 1) % 6, 6 + i) for i in range(6)], mat)


class Track:
    """Per-frame keys for one object: call set(frame, ...) for every frame."""

    def __init__(self, ob):
        self.ob = ob

    def set(self, f, loc=None, rot=None, scale=None, rgb=WHITE, bright=0.0, **props):
        ob = self.ob
        on = bright > 1e-4
        ob.hide_render = not on
        ob.keyframe_insert("hide_render", frame=f)
        ob.color = (rgb[0], rgb[1], rgb[2], bright)
        ob.keyframe_insert("color", frame=f)
        if loc is not None:
            ob.location = loc
            ob.keyframe_insert("location", frame=f)
        if rot is not None:
            ob.rotation_euler = rot
            ob.keyframe_insert("rotation_euler", frame=f)
        if scale is not None:
            ob.scale = scale if isinstance(scale, tuple) else (scale, scale, scale)
            ob.keyframe_insert("scale", frame=f)
        for k, v in props.items():
            ob[k] = v
            ob.keyframe_insert('["%s"]' % k, frame=f)


# ---------------------------------------------------------------- effects

def effect_rankup(a, rnd):
    """Rank up: energy streams in, bursts at the centre, the badge's hex burns
    in and cools, shards fly out and embers rise after. Impact at IMPACT."""
    N, fps = a.frames, a.fps
    IMPACT = int(round(0.4 * fps))
    flat = material("flat", "flat")
    facet = material("facet", "facet")
    soft = material("soft", "soft")

    def t_of(f):
        return (f - IMPACT) / fps   # seconds since the impact

    # the gathering: streaks rushing in, each on its own beat (angles and
    # starts dealt out shuffled, nothing sweeps round)
    for i in range(22):
        ang = rnd.uniform(0, 2 * math.pi)
        start = rnd.uniform(0, IMPACT - 5)
        dur = rnd.uniform(4, 6)
        r0, length, w = rnd.uniform(3.6, 4.8), rnd.uniform(0.9, 1.6), rnd.uniform(0.04, 0.08)
        col = GOLD if rnd.random() < 0.6 else WHITE
        tr = Track(taper("in%d" % i, flat, w, w * 0.15))
        for f in range(N):
            k = (f - start) / dur
            if 0 <= k <= 1:
                r = r0 * (1 - ease_in(k, 2.2))
                tip = Vector((math.cos(ang), math.sin(ang), 0)) * r
                tr.set(f, loc=tuple(tip), rot=(0, 0, ang + math.pi / 2), scale=(1, min(length, r + 0.05), 1),
                       rgb=col, bright=6.0 * fade(k, 0.25, 0.1))
            else:
                tr.set(f)

    # the core: a glow gathering, the flash, and an afterglow
    core = Track(plane("core", soft))
    for f in range(N):
        if f < IMPACT:
            k = f / IMPACT
            core.set(f, loc=(0, 0, 0.5), scale=0.4 + 0.5 * ease_in(k), rgb=mix(GOLD, WHITE, k), bright=2.0 + 10.0 * ease_in(k, 3), ring=0.0, band=0.45)
        else:
            t = t_of(f)
            core.set(f, loc=(0, 0, 0.5), scale=0.9 + 1.4 * ease_out(t / 0.2), rgb=ramp([(0, WHITE), (0.15, GOLD), (0.6, ACCENT)], t),
                     bright=16.0 * math.exp(-t / 0.06) + 1.2 * math.exp(-t / 0.5), ring=0.0, band=0.38)

    # shockwaves: a white one fast, an accent one wider and slower
    for i, (dur, r1, col, b) in enumerate(((0.5, 3.7, WHITE, 8.0), (0.9, 4.1, ACCENT, 5.0))):
        ring = Track(plane("wave%d" % i, soft))
        delay = i * 0.05
        for f in range(N):
            k = (t_of(f) - delay) / dur
            if 0 <= k <= 1:
                r = 0.3 + (r1 - 0.3) * ease_out(k, 3.2)
                ring.set(f, loc=(0, 0, 0.2 + 0.1 * i), scale=r, rgb=mix(col, ACCENT, k), bright=b * (1 - k) ** 1.6, ring=0.92, band=0.012 + 0.03 * (1 - k))
            else:
                ring.set(f)

    # rays: unevenly spaced, each growing out on its own beat
    for i in range(9):
        ang = rnd.uniform(0, 2 * math.pi)
        delay, length, w = rnd.uniform(0, 0.08), rnd.uniform(2.0, 3.6), rnd.uniform(0.22, 0.4)
        life = rnd.uniform(0.35, 0.55)
        tr = Track(taper("ray%d" % i, flat, w, 0.0))
        for f in range(N):
            k = (t_of(f) - delay) / life
            if 0 <= k <= 1:
                tr.set(f, loc=(0, 0, 0.1), rot=(0, 0, ang - math.pi / 2), scale=(1 - 0.6 * k, length * ease_out(k / 0.35, 2.5), 1),
                       rgb=mix(WHITE, GOLD, k), bright=7.0 * fade(k, 0.05, 0.7))
            else:
                tr.set(f)

    # the badge's hex: burns in white at the impact, cools to gold, then accent
    sig = Track(hex_outline("sigil", flat, 0.07))
    glow = Track(plane("sigil_glow", soft))
    for f in range(N):
        t = t_of(f)
        if t >= 0:
            k = clamp01(t / 1.3)
            s = 1.25 + 0.18 * ease_out(t / 1.3, 2)
            b = 10.0 * fade(t / 1.3, 0.03, 0.55)
            sig.set(f, loc=(0, 0, 0.3), scale=s, rgb=ramp([(0, WHITE), (0.25, GOLD), (1, ACCENT)], k), bright=b)
            glow.set(f, loc=(0, 0, 0.25), scale=s * 1.05, rgb=ramp([(0, GOLD), (1, ACCENT)], k), bright=0.35 * b, ring=0.86, band=0.09)
        else:
            sig.set(f)
            glow.set(f)

    # shards: hex crystals thrown out, tumbling, cooling as they slow
    for i in range(22):
        ang = rnd.uniform(0, 2 * math.pi)
        d = Vector((math.cos(ang), math.sin(ang), 0))
        speed, drag = rnd.uniform(6.0, 10.0), rnd.uniform(2.7, 3.2)   # at most speed / drag out: inside the frame
        rise = rnd.uniform(0.2, 0.6)                         # they drift up as they slow
        size, life = rnd.uniform(0.16, 0.34), rnd.uniform(0.75, 1.35)
        spin = Vector((rnd.uniform(-9, 9), rnd.uniform(-9, 9), rnd.uniform(-5, 5)))
        rot0 = Vector((rnd.uniform(0, 6.3), rnd.uniform(0, 6.3), rnd.uniform(0, 6.3)))
        born = rnd.uniform(0, 0.04)
        r0 = rnd.uniform(0.15, 0.5)
        tr = Track(hex_prism("shard%d" % i, facet))
        for f in range(N):
            t = t_of(f) - born
            k = t / life
            if 0 <= k <= 1:
                travel = speed * (1 - math.exp(-drag * t)) / drag
                p = d * (r0 + travel) + Vector((0, rise * t * t, 0))
                tr.set(f, loc=(p.x, p.y, 1.0), rot=tuple(rot0 + spin * t), scale=size * (1 - 0.55 * k),
                       rgb=ramp([(0, WHITE), (0.2, GOLD), (0.65, ACCENT), (1, ACCENT)], k), bright=14.0 * fade(k, 0.02, 0.45))
            else:
                tr.set(f)

    # embers: sparks rising after, born one by one through the rest of the run
    for i in range(44):
        life = rnd.uniform(0.6, 1.1)
        born = rnd.uniform(0.05, (N - 2 - IMPACT) / fps - life)   # out before the last frame
        x0, y0 = rnd.uniform(-2.6, 2.6), rnd.uniform(-1.8, 1.2)
        vy, sway, ph = rnd.uniform(0.9, 2.0), rnd.uniform(0.08, 0.25), rnd.uniform(0, 6.3)
        size = rnd.uniform(0.05, 0.11)
        col = GOLD if rnd.random() < 0.5 else EMBER
        tr = Track(plane("ember%d" % i, soft))
        for f in range(N):
            t = t_of(f) - born
            k = t / life
            if 0 <= k <= 1:
                tr.set(f, loc=(x0 + sway * math.sin(ph + 5 * t), y0 + vy * t, 1.5), scale=size * (1 - 0.4 * k),
                       rgb=col, bright=9.0 * fade(k, 0.15, 0.5), ring=0.0, band=0.5)
            else:
                tr.set(f)


EFFECTS = {"rankup": effect_rankup}


def main():
    a = args()
    if a.effect not in EFFECTS:
        sys.exit("qwl_vfx_build: no effect %r (%s)" % (a.effect, ", ".join(sorted(EFFECTS))))
    sc = scene_setup(a)
    EFFECTS[a.effect](a, random.Random(a.seed))
    sc.render.filepath = a.out.rstrip("\\/") + "/"
    bpy.ops.render.render(animation=True)


main()
