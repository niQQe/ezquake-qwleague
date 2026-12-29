/*
QWLeague UI 3D models: an .md3 drawn live into a picture the 2D layer draws
(PLAY's hero, the trophy room's relics). The menu's draws are queued and
flushed once a frame, so each model is rendered when asked, into an offscreen
atlas, and its rect handed back as an mpic_t to queue like any picture. Models
are read straight from their file (all its frames) by a worker, outside the
engine's model cache: no map, no shared alias-model buffer, no world lighting
needed; their textures load in the background too (qwl_picload.c). See
qwl_model3d.c; the UI's entry points are UI_Model() and UI_PreloadModel()
(qwl_ui_draw.c). Modern renderer only.

A character's swappable parts (helmets...) are surfaces of its model named
part-<slot>-<item>, each drawn only while the pose wears it
(qwl_model_pose_t.wear); every other surface is always drawn.

A model can move two ways: by frames (the caller picks one; the two around
it are blended on the GPU) or, a character, by its skeleton (<name>.rig):
the caller turns its bones each frame and the GPU deforms the mesh, each
vertex by its two strongest bones.

A model is a few files beside each other on the Quake filesystem, made from a
Meshy export by tools/qwl_model3d.py:
  progs/<dir>/<name>.md3        the mesh; its surface's shader names the texture
  progs/<dir>/<name>.png        colour (the look: paint, wear, the glows)
  progs/<dir>/<name>_norm.png   optional: object-space normals (rgb = xyz * 0.5 + 0.5)
  progs/<dir>/<name>_spec.png   optional: r = metal, g = roughness
                                (each .png an .avif, or a fetched trophy's .jpg, instead)
  progs/<dir>/<name><skin>.png  optional: another look for a surface, its colour only
                                (the pose's skin, e.g. warrior_helmet_red.png)
  progs/<dir>/<name>.rig        optional: a character's skeleton and its
                                vertices' weights (tools/blender/qwl_md3.py);
                                the caller poses its bones (qwl_model_pose_t)

Or a Quake alias model (.mdl), from the player's own paks: the player
(progs/player.mdl) in the colours a pose gives it, its skin's shirt and
pants rows recoloured as the game does (R_TranslatePlayerSkin, 0-16): SET UP MY
QUAKE shows you, and your teammates and enemies, as a match will.
*/
#ifndef QWL_MODEL3D_H
#define QWL_MODEL3D_H

// A bone turned, by name: degrees about the model's x (nod), y (lean
// sideways) and z (turn) axes through the bone's pivot; its children follow.
typedef struct {
	const char *bone;
	float rot[3];
} qwl_bone_pose_t;

// How an animated model stands, and looks, this frame.
typedef struct {
	float frame;                    // its frames (if it has them): wraps round them, blending between
	const qwl_bone_pose_t *bones;   // a rigged model's bones turned (the rest stay at rest)
	int bone_count;
	const char *skin;               // a look: each surface with a <texture><skin>.png ("_red") wears it, the rest their own; NULL: their own
	const char *wear;               // its parts worn: of its surfaces named part-<slot>-<item>, only those whose <slot>-<item>
	                                // ("helmet-viking") is listed here (comma separated) are drawn; NULL: none of them
	// An .mdl (the player), dressed as the game dresses a player (skin.c):
	const char *player_skin;        // its skin, skins/<name> (teamskin / enemyskin), found as the game finds it: a
	                                // 32-bit picture first, else a classic .pcx; NULL: "base", else the model's own
	qbool colours;                  // its shirt and pants in these player colours (0-16, as `color` takes them),
	int top, bottom;                // a classic .pcx skin's only (a 32-bit one keeps its own); else the skin's own
	qbool tint;                     // then tinted (r_teamskincolor / r_enemyskincolor) in tint_rgb,
	byte tint_rgb[3];               // tint_mode the way (r_skincolormode: 0 solid, 2 blend, 4 add,
	int tint_mode;                  // 1 and 3 none, else multiplied)
} qwl_model_pose_t;

typedef struct {
	float yaw, pitch;   // degrees: turned about its upright axis, then tilted towards you
	float zoom;         // 1: the whole model, turned any way, fits the picture; more is closer
	float light[3];     // the room's light colour (0..1), for a faint rim
	float lit;          // 0..1: how lit (0 dims it right down)
	const qwl_model_pose_t *pose;   // NULL: at rest, frame 0
	qbool mirror;       // its reflection in a floor at its foot instead: the model mirrored through that floor, seen by
	                    // the same camera, the picture the one just under the model's own from the foot down
} qwl_model_view_t;

// Draws the model at `path` (an .md3 on the Quake filesystem) into a picture
// about width x height pixels (smaller if this frame's atlas is nearly full)
// and fills `pic` to draw it, valid for this frame. *foot: where the model's
// foot lands, as a fraction of the picture from its top. False when it can't
// be drawn (classic renderer, no framebuffers, no such file): draw something
// else. With view->mirror the picture is its reflection, its top at the foot.
qbool QWL_Model3D_Draw(const char *path, int width, int height, const qwl_model_view_t *view, mpic_t *pic, float *foot);

// Ahead of time (a page's prefetch): the model read by a worker and its
// textures on their way (qwl_picload.c), so its first draw is instant. Until
// they're in, QWL_Model3D_Draw draws nothing.
void  QWL_Model3D_Prefetch(const char *path);

// The textures of the model at `path` let go (its mesh stays), but for those
// another model draws too: they load again if it's drawn again. One not
// loaded: nothing. Main thread.
void  QWL_Model3D_Drop(const char *path);

// Once a frame: models read in the background joined in (their textures then
// asked for, if prefetched).
void  QWL_Model3D_Pump(void);

// Its worker (QWL_Host_Init; else on the first model read).
void  QWL_Model3D_Start(void);

// qwl_picload.c: the texture file `file` (a model's .png) is in; tex is
// invalid when it couldn't be read.
void  QWL_Model3D_TextureIn(const char *file, texture_ref tex);

#endif
