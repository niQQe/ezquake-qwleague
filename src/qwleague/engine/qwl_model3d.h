/*
QWLeague UI 3D models: a static .md3 drawn live into a picture the 2D layer
draws (the trophy room's relics). The menu's draws are queued and flushed once
a frame, so each model is rendered when asked, into an offscreen atlas, and
its rect handed back as an mpic_t to queue like any picture. Models are read
straight from their file (frame 0), outside the engine's model cache: no map,
no shared alias-model buffer, no world lighting needed. See qwl_model3d.c;
the UI's entry point is UI_Model() (qwl_ui.c). Modern renderer only.

A model is three files beside each other on the Quake filesystem, made from a
Meshy export by tools/qwl_model3d.py:
  progs/<dir>/<name>.md3        the mesh; its surface's shader names the texture
  progs/<dir>/<name>.png        colour (the look: paint, wear, the glows)
  progs/<dir>/<name>_norm.png   optional: object-space normals (rgb = xyz * 0.5 + 0.5)
  progs/<dir>/<name>_spec.png   optional: r = metal, g = roughness
*/
#ifndef QWL_MODEL3D_H
#define QWL_MODEL3D_H

typedef struct {
	float yaw, pitch;   // degrees: turned about its upright axis, then tilted towards you
	float zoom;         // 1: the whole model, turned any way, fits the picture; more is closer
	float light[3];     // the room's light colour (0..1), for a faint rim
	float lit;          // 0..1: how lit (0 dims it right down)
} qwl_model_view_t;

// Draws the model at `path` (an .md3 on the Quake filesystem) into a picture
// about width x height pixels (smaller if this frame's atlas is nearly full)
// and fills `pic` to draw it, valid for this frame. *foot: where the model's
// foot lands, as a fraction of the picture from its top. False when it can't
// be drawn (classic renderer, no framebuffers, no such file): draw something
// else.
qbool QWL_Model3D_Draw(const char *path, int width, int height, const qwl_model_view_t *view, mpic_t *pic, float *foot);

#endif
