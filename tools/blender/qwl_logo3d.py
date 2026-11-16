"""The QWLeague logo in 3D, putting itself together: the splash's
(src/qwleague/screen/qwl_splash.c draws it with UI_Model).

The site's logo (frontend/static/qwl-logo-anim.svg) cut from its paths into
solid pieces: the two pillars, the blade between them, the gold cap over it
and the two arrows out at the sides. Each is extruded DEPTH deep, its face's
edge chamfered (the chamfer polished metal, the light running along it as the
logo turns), its sides a dark burnt metal. Their faces keep the logo's own
colours, gradients and all (bright enough that the client keeps them lit, as
it does a model's glows).

Then the pieces come together, baked as the model's frames (FPS a second):
far apart and turned, drifting, then slammed home all at once; LOCK seconds
in, all of it is the logo. qwl_splash.c knows the lock, the frames' count and
how the model's bounds frame it, which this prints (SP_LOGO_* there).

  blender -b --factory-startup -P qwl_logo3d.py -- --svg SVG --out DIR [--preview DIR]

Writes DIR/qwl-logo.md3, qwl-logo.png (colour), qwl-logo_spec.png (r
metal, g roughness) and qwl-logo_pale.png (a skin: the pieces pale steel);
tools/qwl_model3d.py --install qwl-logo --dir intro puts them in the game.
--preview renders a few frames to look at (Workbench). Where the pieces meet
as they land is qwl_splash.c's too (sp_strikes): move a piece, move its spot.
"""

import argparse
import math
import os
import re
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qwl_md3  # noqa: E402

NAME = "qwl-logo"
FPS = 60
VIEW_W, VIEW_H = 52.0, 58.0      # the SVG's viewBox: the logo, centred on the origin, this wide and tall
DEPTH = 3.0                      # the pieces this deep (their faces at y = -DEPTH / 2, towards the camera)
CHAMFER, CHAMFER_SEGS = 0.42, 3  # the face's edge rounded off this wide

# the texture: a column each (COLS of them), its rows down the logo's height
COLS, TEX_W, TEX_H = 8, 256, 512
C_PILLAR, C_BLADE, C_ARROW, C_CAP, C_CHAMFER, C_CHAMFER_GOLD, C_SIDE, C_BACK = range(COLS)

ORANGE, ORANGE_DEEP, GOLD, WHITE = 0xff6b4a, 0xf5370c, 0xffce63, 0xffffff
CHAMFER_RGB = 0xa39a92           # polished warm steel (dim enough that the client lights it, not keeps it lit)
CHAMFER_GOLD_RGB = 0xa27c34
SIDE_RGB, BACK_RGB = 0x2c1a14, 0x1c1210

# each column's shine: (metal, roughness)
SHINE = {C_PILLAR: (0.0, 0.5), C_BLADE: (0.0, 0.5), C_ARROW: (0.0, 0.5), C_CAP: (0.0, 0.45),
         C_CHAMFER: (1.0, 0.16), C_CHAMFER_GOLD: (1.0, 0.18), C_SIDE: (0.85, 0.38), C_BACK: (0.6, 0.6)}


# ---------------------------------------------------------------- the pieces' moves
#
# Each piece starts far out (its apart() offset), turned; drifts in a little
# till SLAM, the tension building (DRIFT_IN, TURN_IN); then they all slam home at once,
# faster and faster, LOCK seconds in, recoiling a hair (RECOIL units out over
# RECOIL_T). The client draws them pale steel till then, white-hot at the
# lock, cooling to the logo's colours (qwl_splash.c).

SLAM, LOCK, END = 0.86, 1.1, 1.3   # the slam from here, home here; the bake runs on still to END
DRIFT_IN, TURN_IN = 0.16, 0.3      # by SLAM they've come this much of the way in, turned this much back
RECOIL, RECOIL_T = 1.1, 0.16


def ease_out_cubic(k):
    return 1 - (1 - k) ** 3


def window(t, t0, t1):
    return min(1.0, max(0.0, (t - t0) / (t1 - t0)))


def apart(offset, turn):
    """A piece's move (t -> location, rotation): from `offset` (x, y, z: y
    towards the back) turned `turn` (degrees about x, y, z) to home."""
    out = Vector(offset)

    def move(t):
        drift = ease_out_cubic(window(t, 0, SLAM))
        slam = window(t, SLAM, LOCK) ** 3
        left = (1 - DRIFT_IN * drift) * (1 - slam)
        kick = RECOIL * math.sin(math.pi * window(t, LOCK, LOCK + RECOIL_T)) * (1 - window(t, LOCK, LOCK + RECOIL_T))
        loc = out * left + out.normalized() * kick
        rot = [math.radians(a) * (1 - TURN_IN * drift) * (1 - slam) for a in turn]
        return tuple(loc), tuple(rot)
    return move


# id in the SVG, the face's column, where it starts (its move); each turns
# about its own middle
PIECES = [
    dict(name="blade", path="path9", col=C_BLADE, move=apart((0, -10, -36), (25, 0, 70))),
    dict(name="pillar_l", path="path7", col=C_PILLAR, move=apart((-32, 14, 6), (15, 0, 75))),
    dict(name="pillar_r", path="path8", col=C_PILLAR, move=apart((32, -14, 6), (-15, 0, -75))),
    dict(name="cap", path="path5", col=C_CAP, move=apart((0, 18, 33), (0, 30, 200))),
    dict(name="arrow_l", path="path6", col=C_ARROW, move=apart((-42, -10, -9), (140, 0, 30))),
    dict(name="arrow_r", path="path4", col=C_ARROW, move=apart((42, 10, -9), (-140, 0, -30))),
]
PALE_RGB = 0xb4b2b0   # the pale steel the client draws them in before the lock (qwl-logo_pale.png, a skin)


# ---------------------------------------------------------------- the SVG

TOKEN = re.compile(r"[MLHVZmlhvz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")


def svg_polygon(d):
    """An SVG path of straight lines (M L H V Z, either case) as its corners."""
    toks, pts, x, y, cmd, i = TOKEN.findall(d), [], 0.0, 0.0, None, 0
    while i < len(toks):
        if toks[i].isalpha():
            cmd = toks[i]
            i += 1
            if cmd in "Zz":
                continue
        if cmd in "MLml":
            dx, dy = float(toks[i]), float(toks[i + 1])
            x, y = (x + dx, y + dy) if cmd.islower() else (dx, dy)
            i += 2
            cmd = {"M": "L", "m": "l"}.get(cmd, cmd)
        elif cmd in "Hh":
            x = x + float(toks[i]) if cmd == "h" else float(toks[i])
            i += 1
        elif cmd in "Vv":
            y = y + float(toks[i]) if cmd == "v" else float(toks[i])
            i += 1
        else:
            raise ValueError("path command %r: only straight lines are cut into pieces" % cmd)
        if not pts or (abs(pts[-1][0] - x) > 1e-3 or abs(pts[-1][1] - y) > 1e-3):
            pts.append((x, y))
    if len(pts) > 2 and abs(pts[0][0] - pts[-1][0]) < 1e-3 and abs(pts[0][1] - pts[-1][1]) < 1e-3:
        pts.pop()
    return pts


def svg_paths(svg_file):
    text = open(svg_file, encoding="utf-8").read()
    return {m.group(1): m.group(2) for m in re.finditer(r'<path id="qwl-logo-s-(path\d+)" d="([^"]+)"', text)}


# ---------------------------------------------------------------- the mesh

def column_uv(col, z):
    """Where a corner at height z (logo units, up) reads column col."""
    return ((col + 0.5) / COLS, (z + VIEW_H / 2) / VIEW_H)


def face_column(piece, normal):
    if normal.y < -0.95:
        return piece["col"]
    if normal.y > 0.95:
        return C_BACK
    if abs(normal.y) < 0.05:
        return C_SIDE
    return C_CHAMFER_GOLD if piece["col"] == C_CAP else C_CHAMFER


def add_piece(bm, deform, group, piece, polygon):
    """The piece into bm: extruded, its face's edge chamfered, each face's
    column set, every vertex wholly in vertex group `group`."""
    made = set(bm.faces)
    front = [bm.verts.new((x - VIEW_W / 2, -DEPTH / 2, VIEW_H / 2 - y)) for x, y in polygon]
    back = [bm.verts.new((v.co.x, DEPTH / 2, v.co.z)) for v in front]
    face = bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    n = len(front)
    for i in range(n):
        bm.faces.new((front[i], back[i], back[(i + 1) % n], front[(i + 1) % n]))
    mine = [f for f in bm.faces if f not in made]
    bmesh.ops.recalc_face_normals(bm, faces=mine)
    rim = list(face.edges)
    bmesh.ops.bevel(bm, geom=rim + list({v for e in rim for v in e.verts}), offset=CHAMFER, segments=CHAMFER_SEGS,
                    profile=0.5, affect="EDGES", clamp_overlap=True)
    mine = [f for f in bm.faces if f not in made]
    uv = bm.loops.layers.uv.verify()
    for f in mine:
        f.smooth = True
        col = face_column(piece, f.normal)
        for loop in f.loops:
            loop[uv].uv = column_uv(col, loop.vert.co.z)
            loop.vert[deform][group] = 1.0
    for e in {e for f in mine for e in f.edges}:
        e.smooth = not (e.is_manifold and e.calc_face_angle(0) > math.radians(35))


def build_mesh(paths, material):
    bm = bmesh.new()
    deform = bm.verts.layers.deform.verify()
    for gi, p in enumerate(PIECES):
        polygon = svg_polygon(paths[p["path"]])
        xs, ys = [x for x, _ in polygon], [y for _, y in polygon]
        p["pivot"] = ((min(xs) + max(xs)) / 2 - VIEW_W / 2, VIEW_H / 2 - (min(ys) + max(ys)) / 2)   # its middle (x, z)
        add_piece(bm, deform, gi, p, polygon)
    mesh = bpy.data.meshes.new(NAME)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material)
    obj = bpy.data.objects.new(NAME, mesh)
    bpy.context.scene.collection.objects.link(obj)
    for p in PIECES:
        obj.vertex_groups.new(name=p["name"])
    return obj


# ---------------------------------------------------------------- the texture

def hex_rgb(h):
    return ((h >> 16) / 255, (h >> 8 & 255) / 255, (h & 255) / 255)


def mix(a, b, k):
    k = min(1.0, max(0.0, k))
    return tuple(x + (y - x) * k for x, y in zip(hex_rgb(a), hex_rgb(b)))


def column_colour(col, y):
    """Column col's colour at y (SVG units, down from the top): the SVG's fills."""
    if col == C_PILLAR:
        return mix(ORANGE, ORANGE_DEEP, (y - 15) / (46.9883 - 15))
    if col == C_BLADE:
        return hex_rgb(GOLD) if y < 35 else mix(ORANGE, ORANGE_DEEP, (y - 34) / (45 - 34))
    if col == C_ARROW:
        return hex_rgb(ORANGE_DEEP)
    if col == C_CAP:
        return hex_rgb(WHITE) if y >= 11 else hex_rgb(GOLD)
    return hex_rgb({C_CHAMFER: CHAMFER_RGB, C_CHAMFER_GOLD: CHAMFER_GOLD_RGB, C_SIDE: SIDE_RGB}.get(col, BACK_RGB))


def make_images():
    colour = bpy.data.images.new(NAME, TEX_W, TEX_H, alpha=True)
    shine = bpy.data.images.new(NAME + "_spec", TEX_W, TEX_H, alpha=True)
    shine.colorspace_settings.name = "Non-Color"
    cw = TEX_W // COLS
    cpx, spx = [0.0] * (TEX_W * TEX_H * 4), [0.0] * (TEX_W * TEX_H * 4)
    for row in range(TEX_H):   # (rows from the bottom)
        y = (1 - (row + 0.5) / TEX_H) * VIEW_H
        for col in range(COLS):
            c, (metal, rough) = column_colour(col, y), SHINE[col]
            for x in range(col * cw, (col + 1) * cw):
                i = 4 * (row * TEX_W + x)
                cpx[i:i + 4] = (*c, 1.0)
                spx[i:i + 4] = (metal, rough, 0.0, 1.0)
    colour.pixels.foreach_set(cpx)
    shine.pixels.foreach_set(spx)
    return colour, shine


def make_material(image):
    mat = bpy.data.materials.new(NAME)   # (its nodes on: Blender 5's own)
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.interpolation = "Closest"
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    return mat


# ---------------------------------------------------------------- the rig and its moves

def make_rig(obj):
    data = bpy.data.armatures.new(NAME + "-rig")
    rig = bpy.data.objects.new(NAME + "-rig", data)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    for p in PIECES:
        bone = data.edit_bones.new(p["name"])
        bone.head = (p["pivot"][0], 0, p["pivot"][1])
        bone.tail = (p["pivot"][0], 2, p["pivot"][1])   # along +y, roll 0: the bone's axes are the world's
        bone.roll = 0
    bpy.ops.object.mode_set(mode="OBJECT")
    mod = obj.modifiers.new("rig", "ARMATURE")
    mod.object = rig
    return rig


def animate(rig, last):
    for p in PIECES:
        pb = rig.pose.bones[p["name"]]
        pb.rotation_mode = "XYZ"
        for f in range(last + 1):
            loc, rot = p["move"](f / FPS)
            pb.location, pb.rotation_euler = loc, rot
            pb.keyframe_insert("location", frame=f)
            pb.keyframe_insert("rotation_euler", frame=f)


def framing(obj, last):
    """The bounds over every frame, as the client frames them (qwl_model3d.c):
    the lowest point, the height's middle, and the half height a square
    picture shows at zoom 1."""
    scene, dg = bpy.context.scene, bpy.context.evaluated_depsgraph_get()
    lo, hi, radius = 1e9, -1e9, 0.0
    for f in range(last + 1):
        scene.frame_set(f)
        ev = obj.evaluated_get(dg)
        mesh = ev.to_mesh()
        for v in mesh.vertices:
            lo, hi = min(lo, v.co.z), max(hi, v.co.z)
            radius = max(radius, math.hypot(v.co.x, v.co.y))
        ev.to_mesh_clear()
    return lo, (lo + hi) / 2, max((hi - lo) / 2, radius) * 1.08


# ---------------------------------------------------------------- a look at it

def preview(obj, out, frames):
    scene = bpy.context.scene
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    cam.location = (40, -150, 8)
    cam.rotation_euler = (math.radians(87), 0, math.radians(15))
    cam.data.lens = 70
    scene.camera = cam
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = scene.render.resolution_y = 640
    os.makedirs(out, exist_ok=True)
    for f in frames:
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out, "logo-%03d.png" % f)
        bpy.ops.render.render(write_still=True)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--svg", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--preview")
    a = ap.parse_args(argv)

    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    scene = bpy.context.scene
    last = round(END * FPS)
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 0, last

    colour, shine = make_images()
    obj = build_mesh(svg_paths(a.svg), make_material(colour))
    rig = make_rig(obj)
    animate(rig, last)

    os.makedirs(a.out, exist_ok=True)
    res = qwl_md3.export_md3(os.path.join(a.out, NAME + ".md3"), objects=[obj], shader_prefix="progs/intro/")
    shine.filepath_raw = os.path.join(a.out, NAME + "_spec.png")
    shine.file_format = "PNG"
    shine.save()
    pale = bpy.data.images.new(NAME + "_pale", 4, 4, alpha=True)
    pale.pixels.foreach_set([*hex_rgb(PALE_RGB), 1.0] * 16)
    pale.filepath_raw = os.path.join(a.out, NAME + "_pale.png")
    pale.file_format = "PNG"
    pale.save()
    foot, centre, half_h = framing(obj, last)
    print("qwl_logo3d: %s.md3 %s" % (NAME, res))
    print("qwl_logo3d: SP_LOGO_FRAMES %d  SP_LOGO_FIT %.4ff  SP_LOGO_CENTRE %.4ff  SP_LOGO_FOOT %.4ff  SP_LOCK %.2ff"
          % (last + 1, VIEW_H / (2 * half_h), centre / VIEW_H, foot / VIEW_H, LOCK))
    if a.preview:
        preview(obj, a.preview, [0, 40, 56, 62, 66, last])


main()
