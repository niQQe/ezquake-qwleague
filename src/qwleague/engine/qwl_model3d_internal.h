/*
QWLeague UI 3D models, private to their two files: a model as parsed, and
the parsers. qwl_model3d_parse.c reads the files (an .md3 or a Quake .mdl,
and a character's .rig) into a qwlm_model_t with nothing of the renderer's,
so it builds and is tested on its own (tools/tests/); qwl_model3d.c joins
what it read to the GPU's buffers and draws it. The public interface:
qwl_model3d.h.
*/

#ifndef QWL_MODEL3D_INTERNAL_H
#define QWL_MODEL3D_INTERNAL_H

#define QWLM_SURFACES     8
#define QWLM_FRAME_FLOATS 6    // per vertex per frame: position, normal (texture coords once per model)
#define QWLM_BONES        32   // a rig's bones at most (the shader's modelBones)
#define QWLM_MAX_FLOATS   (1 << 25)   // a model's block at most (128 MB): past it, it's no model of ours

// The file formats' marks, and the vertex normals an .mdl indexes: the
// engine's (modelgen.h, r_aliasmodel_md3.h, gl_model.h), copied so the
// parser builds without the renderer; qwl_model3d.c checks they agree.
#define QWLM_MDL_IDENT    (('O' << 24) + ('P' << 16) + ('D' << 8) + 'I')   // "IDPO"
#define QWLM_MDL_VERSION  6
#define QWLM_MD3_IDENT    (('3' << 24) + ('P' << 16) + ('D' << 8) + 'I')   // "IDP3"
#define QWLM_NORMALS      162

typedef struct {
	int vert_base;             // its first vertex within the model's block
	int idx_first, idx_count;  // its triangles in the shared index buffer
	char name[64];             // its name: part-<slot>-<item> for a part worn or not (qwl_model_pose_t.wear)
	char texture[MAX_QPATH];
	qbool maps;                // its textures asked for (qwl_model3d.c's textures)
	int tex, norm, spec;       // colour; <texture>_norm, <texture>_spec if there (qwl_model3d.c's textures, -1: none)
	char skin[16];             // the last skin asked for, and its colour (-1: none, its own)
	int skin_tex;
	byte *skin8;               // an .mdl's: its skin's palette pixels, coloured as asked (qwl_model3d.c's PlayerSkin); NULL: an .md3's
	int skin_w, skin_h;
} qwlm_surface_t;

// A model is read and parsed by a worker (the file can be megabytes of
// frames), then joined to the shared buffers on the main thread.
typedef enum { QWLM_READING, QWLM_PARSED, QWLM_READY, QWLM_FAILED } qwlm_state_t;

typedef struct {
	char path[MAX_QPATH];
	qwlm_state_t state;        // under qwl_model3d.c's jobs_mx while a worker may have it
	qbool prefetched;          // its textures asked for ahead once it's joined
	char error[128];           // what went wrong reading it, said on the main thread
	float *verts;              // as parsed: its own block and triangles, until joined to qwl_model3d.c's verts / tri_index
	unsigned int *index;
	int num_floats, num_index;
	vec3_t mins, maxs;
	float radius;              // furthest vertex from the vertical axis
	int vbase;                 // its block in qwl_model3d.c's verts (floats): texture coords, skin, then each frame
	int num_verts, num_frames;
	int num_bones;             // its rig (<name>.rig), 0 for none
	int bone_parent[QWLM_BONES];
	vec3_t bone_head[QWLM_BONES];
	char bone_name[QWLM_BONES][32];
	int num_surfaces;
	qwlm_surface_t surfaces[QWLM_SURFACES];
} qwlm_model_t;

// A model's file (an .md3, or a Quake .mdl by its header) into m: its
// vertices (m->verts) and triangles (m->index), allocated here with malloc,
// the caller's to free. False, with m->error said and nothing left
// allocated, for a file that isn't one this can read (a float in it not
// finite, or a model with no size, among them). Any thread.
qbool QWLM_Parse(qwlm_model_t *m, const byte *data, int len);

// A character's rig (<name>.rig) into a parsed model: its bones, and each
// vertex's two strongest. A rig that doesn't fit the model is ignored. Any
// thread.
void QWLM_ParseRig(qwlm_model_t *m, const byte *data, int len);

#endif // QWL_MODEL3D_INTERNAL_H
