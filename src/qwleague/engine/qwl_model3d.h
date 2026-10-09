/*
QWLeague UI 3D models: a static .md3 drawn live into a picture the 2D layer
draws (the trophy room's relics). The menu's draws are queued and flushed once
a frame, so each model is rendered when asked, into an offscreen atlas, and
its rect handed back as an mpic_t to queue like any picture. Models are read
straight from their file (every frame), outside the engine's model cache: no map,
no shared alias-model buffer, no world lighting needed. See qwl_model3d.c;
the UI's entry point is UI_Model() (qwl_ui.c). Modern renderer only.

A model can move two ways: by frames (the caller picks one; the two around
it are blended on the GPU) or, a character, by its skeleton (<name>.rig):
the caller turns its bones each frame and the GPU deforms the mesh, each
vertex by its two strongest bones.

A model is three files beside each other on the Quake filesystem, made from a
Meshy export by tools/qwl_model3d.py:
  progs/<dir>/<name>.md3        the mesh; its surface's shader names the texture
  progs/<dir>/<name>.png        colour (the look: paint, wear, the glows)
  progs/<dir>/<name>_norm.png   optional: object-space normals (rgb = xyz * 0.5 + 0.5)
  progs/<dir>/<name>_spec.png   optional: r = metal, g = roughness
  progs/<dir>/<name>.rig        optional: a character's skeleton and its
                                vertices' weights (tools/blender/qwl_md3.py);
                                the caller poses its bones (qwl_model_pose_t)
*/
#ifndef QWL_MODEL3D_H
#define QWL_MODEL3D_H

// A bone turned, by name: degrees about the model's x (nod), y (lean
// sideways) and z (turn) axes through the bone's pivot; its children follow.
typedef struct {
	const char *bone;
	float rot[3];
} qwl_bone_pose_t;

// How an animated model stands this frame.
typedef struct {
	float frame;                    // its frames (if it has them): wraps round them, blending between
	const qwl_bone_pose_t *bones;   // a rigged model's bones turned (the rest stay at rest)
	int bone_count;
} qwl_model_pose_t;

typedef struct {
	float yaw, pitch;   // degrees: turned about its upright axis, then tilted towards you
	float zoom;         // 1: the whole model, turned any way, fits the picture; more is closer
	float light[3];     // the room's light colour (0..1), for a faint rim
	float lit;          // 0..1: how lit (0 dims it right down)
	const qwl_model_pose_t *pose;   // NULL: at rest, frame 0
} qwl_model_view_t;

// Draws the model at `path` (an .md3 on the Quake filesystem) into a picture
// about width x height pixels (smaller if this frame's atlas is nearly full)
// and fills `pic` to draw it, valid for this frame. *foot: where the model's
// foot lands, as a fraction of the picture from its top. False when it can't
// be drawn (classic renderer, no framebuffers, no such file): draw something
// else.
qbool QWL_Model3D_Draw(const char *path, int width, int height, const qwl_model_view_t *view, mpic_t *pic, float *foot);

#endif
