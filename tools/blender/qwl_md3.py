"""Quake 3 .md3 writer for the QWLeague UI 3D models (tools/qwl_model3d.py,
run inside Blender by qwl_model3d_build.py).

    import qwl_md3
    qwl_md3.export_md3("<dir>/<name>.md3", objects=[mesh], shader_prefix="progs/relics/")

Writes the meshes as they evaluate on every timeline frame from the scene's
start to end (one frame for a static model). One MD3 surface per mesh and
material; each material's image is saved beside the .md3 as <name>.png
(<name>_<surface>.png once there are several), and the surface's shader names
it as <shader_prefix><that name>, the game path the client loads it from.
Vertices are stored in 1/64 units, so a model must stay within +-511 units.
"""
import math
import os
import struct

import bpy
from mathutils import Vector

MD3_SCALE = 64.0
MD3_LIMIT = 32767 / MD3_SCALE


def _encode_normal(n):
    x, y, z = n
    lng = math.acos(max(-1.0, min(1.0, z))) * 255 / (2 * math.pi)
    lat = math.atan2(y, x) * 255 / (2 * math.pi)
    return (int(round(lat)) & 255) << 8 | (int(round(lng)) & 255)


def _corner_normals(mesh):
    if hasattr(mesh, "corner_normals"):  # 4.1+
        return [cn.vector.copy() for cn in mesh.corner_normals]
    mesh.calc_normals_split()
    return [l.normal.copy() for l in mesh.loops]


def _material_image(mat):
    if mat and mat.use_nodes:
        for n in mat.node_tree.nodes:
            if n.type == "TEX_IMAGE" and n.image:
                return n.image
    return None


def export_md3(path, objects=None, context=None, shader_prefix="progs/", rig=None):
    context = context or bpy.context
    scene = context.scene
    objects = [o for o in (objects or context.selected_objects) if o.type == "MESH"]
    if not objects:
        raise ValueError("select at least one mesh to export")
    base = os.path.splitext(os.path.basename(path))[0]
    out_dir = os.path.dirname(os.path.abspath(path))
    frames = list(range(scene.frame_start, scene.frame_end + 1))
    depsgraph = context.evaluated_depsgraph_get()
    restore = scene.frame_current

    # surfaces[i] = dict(name, shader, image, corners=[loop index per md3 vert],
    #                    tris=[(i, j, k)], frames=[[(pos, normal)] per frame])
    surfaces, layout = [], {}
    try:
        for fi, frame in enumerate(frames):
            scene.frame_set(frame)
            for obj in objects:
                ev = obj.evaluated_get(depsgraph)
                mesh = ev.to_mesh()
                mesh.calc_loop_triangles()
                mw = ev.matrix_world
                nm = mw.to_3x3().inverted_safe().transposed()
                normals = _corner_normals(mesh)
                sig = (len(mesh.vertices), len(mesh.loop_triangles))
                if fi == 0:
                    layout[obj.name] = (sig, _build_surfaces(obj, mesh, normals, base, shader_prefix))
                    if rig is not None:
                        _skin_surfaces(obj, mesh, layout[obj.name][1], rig)
                    surfaces.extend(layout[obj.name][1])
                elif sig != layout[obj.name][0]:
                    raise ValueError(f"{obj.name}: topology changes on frame {frame}; "
                                     "the MD3 needs the same vertices on every frame")
                verts = mesh.vertices
                for s in layout[obj.name][1]:
                    s["frames"].append([(mw @ verts[mesh.loops[li].vertex_index].co,
                                         (nm @ normals[li]).normalized()) for li in s["corners"]])
                ev.to_mesh_clear()
    finally:
        scene.frame_set(restore)

    for s in surfaces:
        if s["image"] is not None:
            _save_png(s["image"], os.path.join(out_dir, s["tex"] + ".png"))

    os.makedirs(out_dir, exist_ok=True)
    if rig is not None:
        with open(os.path.splitext(path)[0] + ".rig", "wb") as f:
            f.write(_rig_bytes(rig, surfaces))
    with open(path, "wb") as f:
        f.write(_md3_bytes(base, frames, surfaces, scene, shader_prefix))
    return {"frames": len(frames), "surfaces": [(s["name"], len(s["corners"]), len(s["tris"])) for s in surfaces]}


def _build_surfaces(obj, mesh, normals, base, prefix):
    uv = mesh.uv_layers.active.data if mesh.uv_layers.active else None
    by_mat = {}
    for tri in mesh.loop_triangles:
        by_mat.setdefault(tri.material_index, []).append(tri)
    out = []
    for mi, tris in sorted(by_mat.items()):
        mat = mesh.materials[mi] if mi < len(mesh.materials) else None
        name = obj.name if len(by_mat) == 1 else f"{obj.name}_{mat.name if mat else mi}"
        name = "".join(c if c.isalnum() or c in "_-" else "_" for c in name)
        tex = base if name == base else f"{base}_{name}"
        s = dict(name=name, tex=tex, shader=prefix + tex, image=_material_image(mat),
                 corners=[], tris=[], frames=[])
        index = {}
        for tri in tris:
            ids = []
            for li in tri.loops:
                u = tuple(round(c, 5) for c in uv[li].uv) if uv else (0.0, 0.0)
                n = tuple(round(c, 3) for c in normals[li])
                k = (mesh.loops[li].vertex_index, u, n)
                if k not in index:
                    index[k] = len(s["corners"])
                    s["corners"].append(li)
                    s.setdefault("st", []).append((u[0], 1.0 - u[1]))
                ids.append(index[k])
            s["tris"].append((ids[0], ids[2], ids[1]))  # back to clockwise
        out.append(s)
    return out


def _save_png(img, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    # re-encode the pixels: save() on a packed image (an FBX's embedded JPEG)
    # writes its original bytes whatever file_format says
    w, h = img.size
    out = bpy.data.images.new("_qwl_export_png", w, h, alpha=True)
    out.colorspace_settings.name = img.colorspace_settings.name
    out.pixels = img.pixels[:]
    out.filepath_raw = dst
    out.file_format = "PNG"
    out.save()
    bpy.data.images.remove(out)


def _name(s, n):
    return s.encode("latin-1", "replace")[:n - 1].ljust(n, b"\0")


def _md3_bytes(base, frames, surfaces, scene, prefix):
    marker = {m.frame: m.name for m in scene.timeline_markers}
    nframes = len(frames)
    head = 108
    frame_blob = b""
    for fi, frame in enumerate(frames):
        pts = [p for s in surfaces for p, _ in s["frames"][fi]]
        for p in pts:
            if max(abs(p.x), abs(p.y), abs(p.z)) > MD3_LIMIT:
                raise ValueError(f"frame {frame}: a vertex lies {max(map(abs, p)):.0f} units out; MD3 holds +-{MD3_LIMIT:.0f}")
        lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
        hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
        radius = max(p.length for p in pts)
        frame_blob += struct.pack("<3f3f3ff16s", *lo, *hi, 0, 0, 0, radius, _name(marker.get(frame, f"frame{fi}"), 16))

    surf_blobs = []
    for s in surfaces:
        nv, nt = len(s["corners"]), len(s["tris"])
        ofs_shaders = 108
        ofs_tris = ofs_shaders + 68
        ofs_st = ofs_tris + 12 * nt
        ofs_xyz = ofs_st + 8 * nv
        ofs_end = ofs_xyz + 8 * nv * nframes
        b = bytearray(struct.pack("<4s64siiiiiiiiii", b"IDP3", _name(s["name"], 64), 0, nframes, 1, nv, nt,
                                  ofs_tris, ofs_shaders, ofs_st, ofs_xyz, ofs_end))
        b += struct.pack("<64si", _name(s["shader"], 64), 0)
        for t in s["tris"]:
            b += struct.pack("<3i", *t)
        for st in s["st"]:
            b += struct.pack("<2f", *st)
        for verts in s["frames"]:
            for p, n in verts:
                b += struct.pack("<3hH", *(int(round(c * MD3_SCALE)) for c in p), _encode_normal(n))
        surf_blobs.append(bytes(b))

    ofs_frames = head
    ofs_tags = ofs_frames + len(frame_blob)
    ofs_surfs = ofs_tags
    ofs_end = ofs_surfs + sum(map(len, surf_blobs))
    header = struct.pack("<4si64siiiiiiiii", b"IDP3", 15, _name(f"{prefix}{base}.md3", 64), 0, nframes, 0,
                         len(surfaces), 0, ofs_frames, ofs_tags, ofs_surfs, ofs_end)
    return header + frame_blob + b"".join(surf_blobs)


# ---------------------------------------------------------------- the rig sidecar
#
# <name>.rig beside <name>.md3, for a character the client poses itself
# (src/qwleague/engine/qwl_model3d.c), little-endian:
#   "QWLR", int version (1), int bones; per bone: char name[32], int parent
#   (-1 for none; parents come first), float head[3] (its pivot, in the MD3's
#   space); int surfaces; per surface: int verts; per MD3 vertex, in the MD3's
#   order: byte bone0, byte bone1, byte weight0, byte weight1 (/255).
# The MD3 holds the rest pose.

RIG_MAX_BONES = 32


def _skin_surfaces(obj, mesh, surfaces, rig):
    """Each surface's vertices' two strongest bones, by the object's vertex groups."""
    bones = [b.name for b in rig.data.bones]
    group_bone = {g.index: bones.index(g.name) for g in obj.vertex_groups if g.name in bones}
    for s in surfaces:
        skin = []
        for li in s["corners"]:
            ws = sorted(((g.weight, group_bone[g.group]) for g in mesh.vertices[mesh.loops[li].vertex_index].groups
                         if g.group in group_bone and g.weight > 0), reverse=True)[:2]
            if not ws:
                ws = [(1.0, 0)]
            total = sum(w for w, _ in ws)
            ws = [(w / total, b) for w, b in ws] + [(0.0, ws[0][1])] * (2 - len(ws))
            skin.append(ws)
        s["skin"] = skin


def _rig_bytes(rig, surfaces):
    bones = list(rig.data.bones)
    if len(bones) > RIG_MAX_BONES:
        raise ValueError(f"{rig.name}: {len(bones)} bones, the client takes {RIG_MAX_BONES}")
    out = bytearray(struct.pack("<4sii", b"QWLR", 1, len(bones)))
    for b in bones:
        head = rig.matrix_world @ b.head_local
        parent = bones.index(b.parent) if b.parent else -1
        out += struct.pack("<32si3f", _name(b.name, 32), parent, *head)
    out += struct.pack("<i", len(surfaces))
    for s in surfaces:
        out += struct.pack("<i", len(s["skin"]))
        for (w0, b0), (w1, b1) in s["skin"]:
            q0 = int(round(w0 * 255))
            out += struct.pack("<4B", b0, b1, q0, 255 - q0 if w1 > 0 else 0)
    return bytes(out)
