"""Builds a QWLeague UI 3D model from a textured Meshy FBX. Runs inside Blender
(headless): tools/qwl_model3d.py starts it as

  blender -b --factory-startup --python qwl_model3d_build.py -- \\
      --fbx <meshy.fbx> --out <dir> --name <name> --shader <progs/dir/name> [--tris N] [--size PX]

and writes into <dir> what src/qwleague/engine/qwl_model3d.h reads:

  <name>.md3        the mesh, --tris triangles, 64 Quake units tall, foot at the
                    origin (MD3 via qwl_md3.py, beside this script)
  <name>.png        colour
  <name>_norm.png   object-space normals baked from the full-detail mesh, so the
                    detail survives the triangle cut
  <name>_spec.png   r = metal, g = roughness (Meshy's metallic / roughness maps)

All maps --size pixels square.
"""
import argparse
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qwl_md3  # noqa: E402  (beside this script)

QUAKE_HEIGHT = 64.0


def args():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fbx", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--name", required=True)
    ap.add_argument("--shader", required=True, help="the MD3 surface's texture path, e.g. progs/relics/beta-tester")
    ap.add_argument("--tris", type=int, default=150000)
    ap.add_argument("--size", type=int, default=2048)
    return ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])


def bsdf_image(mat, socket):
    """The image feeding the Principled BSDF's `socket` (through a normal-map node too)."""
    for node in mat.node_tree.nodes:
        if node.type != "TEX_IMAGE" or not node.image:
            continue
        for link in node.outputs["Color"].links:
            if link.to_node.type == "BSDF_PRINCIPLED" and link.to_socket.name == socket:
                return node.image
    return None


def pixels(img, size):
    if tuple(img.size) != (size, size):
        img = img.copy()
        img.scale(size, size)
    a = np.empty(size * size * 4, dtype=np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(size, size, 4)


def save_png(arr, path, colorspace):
    h, w = arr.shape[:2]
    img = bpy.data.images.new("_out", w, h, alpha=False)
    img.colorspace_settings.name = colorspace
    img.pixels.foreach_set(arr.ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def use_gpu(scene):
    """Cycles on the GPU when there is one (the bake takes seconds instead of minutes)."""
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 1
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.get_devices()
        kinds = {d.type for d in prefs.devices}
        for kind in ("OPTIX", "CUDA", "HIP", "ONEAPI", "METAL"):
            if kind in kinds:
                prefs.compute_device_type = kind
                for d in prefs.devices:
                    d.use = d.type == kind
                scene.cycles.device = "GPU"
                return kind
    except Exception as e:  # no GPU: the CPU bakes it, slower
        print("qwl_model3d: no GPU (%s), baking on the CPU" % e)
    return "CPU"


def main():
    a = args()
    os.makedirs(a.out, exist_ok=True)
    scene = bpy.context.scene

    for o in list(scene.objects):   # the factory startup's cube, camera, light
        bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.import_scene.fbx(filepath=a.fbx)
    meshes = [o for o in scene.objects if o.type == "MESH"]
    if len(meshes) != 1:
        sys.exit("qwl_model3d: expected one mesh in %s, found %d" % (a.fbx, len(meshes)))
    high = meshes[0]
    for o in scene.objects:
        o.select_set(o == high)
    bpy.context.view_layer.objects.active = high
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    mat = high.data.materials[0]
    colour = bsdf_image(mat, "Base Color")
    metal, rough = bsdf_image(mat, "Metallic"), bsdf_image(mat, "Roughness")
    if colour is None:
        sys.exit("qwl_model3d: no base colour texture in %s (the textured export, not the plain one)" % a.fbx)

    # the game mesh: the same UVs, fewer triangles
    low = bpy.data.objects.new(a.name, high.data.copy())
    scene.collection.objects.link(low)
    tris = sum(len(p.vertices) - 2 for p in high.data.polygons)
    if a.tris < tris:
        dec = low.modifiers.new("Decimate", "DECIMATE")
        dec.ratio = a.tris / tris
        dec.use_collapse_triangulate = True
        for o in scene.objects:
            o.select_set(o == low)
        bpy.context.view_layer.objects.active = low
        bpy.ops.object.modifier_apply(modifier="Decimate")

    # bake the full mesh's shading normals onto it; the bake target must not feed the
    # material (Blender skips a circular bake), so the low mesh gets a bare one
    device = use_gpu(scene)
    norm = bpy.data.images.new("_norm", a.size, a.size, alpha=False)
    norm.colorspace_settings.name = "Non-Color"
    bake = bpy.data.materials.new("_bake")
    bake.use_nodes = True
    target = bake.node_tree.nodes.new("ShaderNodeTexImage")
    target.image = norm
    bake.node_tree.nodes.active = target
    low.data.materials.clear()
    low.data.materials.append(bake)
    height = high.dimensions.z
    rb = scene.render.bake
    rb.use_selected_to_active = True
    rb.use_cage = False
    rb.cage_extrusion = 0.01 * height
    rb.max_ray_distance = 0.0       # unlimited: thin parts never miss
    rb.normal_space = "OBJECT"
    rb.margin = 8
    rb.margin_type = "EXTEND"
    for o in scene.objects:
        o.select_set(o in (high, low))
    bpy.context.view_layer.objects.active = low
    bpy.ops.object.bake(type="NORMAL")
    print("qwl_model3d: normals baked (%s)" % device)

    base = os.path.join(a.out, a.name)
    save_png(pixels(colour, a.size), base + ".png", "sRGB")
    save_png(pixels(norm, a.size), base + "_norm.png", "Non-Color")
    if metal is not None and rough is not None:
        spec = np.zeros((a.size, a.size, 4), dtype=np.float32)
        spec[..., 0] = pixels(metal, a.size)[..., 0]
        spec[..., 1] = pixels(rough, a.size)[..., 0]
        spec[..., 3] = 1
        save_png(spec, base + "_spec.png", "Non-Color")
    else:
        print("qwl_model3d: no metallic / roughness maps, no _spec")

    # Quake units: 64 tall, foot at the origin, centred on the vertical axis. A uniform
    # scale and a move keep the baked normals' directions.
    co = [v.co for v in low.data.vertices]
    lo, hi = Vector([min(c[i] for c in co) for i in range(3)]), Vector([max(c[i] for c in co) for i in range(3)])
    s = QUAKE_HEIGHT / (hi.z - lo.z)
    low.data.transform(Matrix.Scale(s, 4) @ Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)))

    # the exporter names the surface's texture <shader>; it saves the material's image
    # as <name>.png too, so hand it the colour already written
    export = bpy.data.materials.new("_export")
    export.use_nodes = True
    node = export.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(base + ".png")
    low.data.materials.clear()
    low.data.materials.append(export)
    scene.frame_start = scene.frame_end = 1
    shader_dir = os.path.dirname(a.shader) + "/"
    res = qwl_md3.export_md3(base + ".md3", objects=[low], shader_prefix=shader_dir)
    print("qwl_model3d: %s.md3 %s" % (base, res["surfaces"]))


if __name__ == "__main__":   # run by Blender (--python); importable for its helpers
    main()
