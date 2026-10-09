/*
QWLeague UI 3D models: a static .md3 drawn live into a picture for the 2D
layer. What it is and the files a model needs: qwl_model3d.h.

How: the model is read once, every frame of it, into one vertex buffer and
one index buffer shared by every model (a model's block: its texture coords,
then each frame's positions and normals); each draw points the attributes at
the two frames it blends, renders it into this frame's offscreen atlas
(framebuffer_qwl_models: models packed on shelves, refilled every frame) with
its own shader (glsl/qwl_model.*.glsl) and hands back that rect. Nothing here
touches the engine's model cache or the world renderer; the engine side is a
handful of registrations, each marked "QWLeague 3D models": the program and
its uniforms (r_program.h, gl_program.c), the buffers (r_buffers.h), the vertex
array (r_vao.h, gl_state.c), the rendering state (r_state.h, r_states.c) and
the framebuffer (gl_framebuffer.c/.h).
*/

#include "quakedef.h"
#include "qwl_model3d.h"

#ifdef RENDERER_OPTION_MODERN_OPENGL

#include "gl_model.h"
#include "gl_local.h"
#include "gl_framebuffer.h"
#include "glm_vao.h"
#include "r_aliasmodel_md3.h"
#include "r_buffers.h"
#include "r_matrix.h"
#include "r_program.h"
#include "r_renderer.h"
#include "r_state.h"
#include "r_texture.h"

#define QWLM_MODELS     8
#define QWLM_SURFACES   8
#define QWLM_FRAME_FLOATS 6    // per vertex per frame: position, normal (texture coords once per model)
#define QWLM_BONES      32     // a rig's bones at most (the shader's modelBones)
#define QWLM_ATLAS_W    4096   // the offscreen atlas
#define QWLM_ATLAS_H    2048

typedef struct {
	int vert_base;             // its first vertex within the model's block
	int idx_first, idx_count;  // its triangles in the shared index buffer
	char texture[MAX_QPATH];
	texture_ref tex, norm, spec;   // colour; <texture>_norm, <texture>_spec if there
} qwlm_surface_t;

typedef struct {
	char path[MAX_QPATH];
	qbool failed;
	vec3_t mins, maxs;
	float radius;              // furthest vertex from the vertical axis
	int vbase;                 // its block in qwlm_verts (floats): texture coords, skin, then each frame
	int num_verts, num_frames;
	int num_bones;             // its rig (<name>.rig), 0 for none
	int bone_parent[QWLM_BONES];
	vec3_t bone_head[QWLM_BONES];
	char bone_name[QWLM_BONES][32];
	int num_surfaces;
	qwlm_surface_t surfaces[QWLM_SURFACES];
} qwlm_model_t;

static qwlm_model_t qwlm_models[QWLM_MODELS];
static int qwlm_num_models;
static float* qwlm_verts;      // every model's block, as uploaded
static int qwlm_num_floats;
static unsigned int* qwlm_index;   // every surface's triangles, surface-local
static int qwlm_num_index;
static qbool qwlm_uploaded;
static int qwlm_restart = -1;
static double qwlm_frame = -1; // the atlas is refilled each frame: shelves packed from the bottom
static int qwlm_shelf_x, qwlm_shelf_y, qwlm_shelf_h;

// The shader (glsl/qwl_model.*.glsl), registered in gl_program.c, whose
// GL_DefineProgram_VF calls this to (re)compile it.
qbool GLM_CompileQWLModelProgram(void);
qbool GLM_CompileQWLModelProgram(void)
{
	if (R_ProgramRecompileNeeded(r_program_qwl_model, 0)) {
		R_ProgramCompile(r_program_qwl_model);
	}
	return R_ProgramReady(r_program_qwl_model);
}

static int QWLM_Int(const byte* p) { return LittleLong(*(const int*)p); }
static float QWLM_Float(const byte* p) { return LittleFloat(*(const float*)p); }
static short QWLM_Short(const byte* p) { return LittleShort(*(const short*)p); }

static qbool QWLM_InFile(int len, int ofs, int size)
{
	return ofs >= 0 && size >= 0 && ofs <= len && size <= len - ofs;
}

// <model>.rig, if there is one (tools/blender/qwl_md3.py writes it): the bones,
// and each vertex's two bones and weights into the model's skin. A rig that
// doesn't match the mesh is left out (the model stands at rest).
static void QWLM_LoadRig(qwlm_model_t* m)
{
	char path[MAX_QPATH];
	int len = 0, o = 12, b, s, nb;
	byte* data;

	COM_StripExtension(m->path, path, sizeof(path));
	strlcat(path, ".rig", sizeof(path));
	if (!(data = FS_LoadTempFile(path, &len))) {
		return;
	}
	nb = len >= 12 ? QWLM_Int(data + 8) : 0;
	if (len < 12 || memcmp(data, "QWLR", 4) || QWLM_Int(data + 4) != 1 || nb < 1 || nb > QWLM_BONES || !QWLM_InFile(len, o, 48 * nb + 4)) {
		Con_Printf("&cf00qwl model&r: %s isn't a rig this client reads\n", path);
		return;
	}
	for (b = 0; b < nb; ++b, o += 48) {
		strlcpy(m->bone_name[b], (const char*)data + o, min(sizeof(m->bone_name[b]), 32));
		m->bone_parent[b] = bound(-1, QWLM_Int(data + o + 32), b - 1);   // parents come first
		m->bone_head[b][0] = QWLM_Float(data + o + 36);
		m->bone_head[b][1] = QWLM_Float(data + o + 40);
		m->bone_head[b][2] = QWLM_Float(data + o + 44);
	}
	if (QWLM_Int(data + o) != m->num_surfaces) {
		Con_Printf("&cf00qwl model&r: %s doesn't match its model\n", path);
		return;
	}
	o += 4;
	for (s = 0; s < m->num_surfaces; ++s) {
		const qwlm_surface_t* surf = &m->surfaces[s];
		int nv = QWLM_Int(data + o), i, next = s + 1 < m->num_surfaces ? m->surfaces[s + 1].vert_base : m->num_verts;
		float* skin = qwlm_verts + m->vbase + 2 * m->num_verts + 4 * surf->vert_base;

		o += 4;
		if (nv != next - surf->vert_base || !QWLM_InFile(len, o, 4 * nv)) {
			Con_Printf("&cf00qwl model&r: %s doesn't match its model\n", path);
			return;
		}
		for (i = 0; i < nv; ++i, o += 4) {
			skin[4 * i] = min(data[o], nb - 1);
			skin[4 * i + 1] = min(data[o + 1], nb - 1);
			skin[4 * i + 2] = data[o + 2] / 255.0f;
			skin[4 * i + 3] = data[o + 3] / 255.0f;
		}
	}
	m->num_bones = nb;
}

// Reads an .md3 (every frame) into qwlm_verts / qwlm_index, one surface per
// texture. A model's block is its texture coordinates (2 floats a vertex), its
// skin (4: two bones, two weights), then each frame's positions and normals (6),
// so a draw blends two frames by pointing two sets of attributes into it.
static qbool QWLM_Load(qwlm_model_t* m)
{
	int len = 0, s, f, ofs_surf, num_surfaces, num_frames, nv = 0, uv_floats;
	byte* data = FS_LoadTempFile(m->path, &len);

	if (!data || len < 108 || QWLM_Int(data) != MD3_IDENT) {
		Con_Printf("&cf00qwl model&r: can't read %s\n", m->path);
		return false;
	}
	num_frames = QWLM_Int(data + 76);
	num_surfaces = QWLM_Int(data + 84);
	if (num_frames < 1 || num_frames > 256 || num_surfaces < 1) {
		return false;
	}

	// first the surfaces' sizes, to lay the block out
	ofs_surf = QWLM_Int(data + 100);
	for (s = 0; s < num_surfaces && s < QWLM_SURFACES; ++s) {
		const byte* surf = data + ofs_surf;
		int nverts, ntris, ofs_tris, ofs_shaders, ofs_st, ofs_xyz, ofs_end;
		qwlm_surface_t* out;

		if (!QWLM_InFile(len, ofs_surf, 108)) {
			return false;
		}
		nverts = QWLM_Int(surf + 80);
		ntris = QWLM_Int(surf + 84);
		ofs_tris = QWLM_Int(surf + 88);
		ofs_shaders = QWLM_Int(surf + 92);
		ofs_st = QWLM_Int(surf + 96);
		ofs_xyz = QWLM_Int(surf + 100);
		ofs_end = QWLM_Int(surf + 104);
		if (nverts <= 0 || ntris <= 0 || nverts > 1 << 20 || ntris > 1 << 20 || QWLM_Int(surf + 72) != num_frames ||
			!QWLM_InFile(len - ofs_surf, ofs_tris, 12 * ntris) || !QWLM_InFile(len - ofs_surf, ofs_shaders, 68) ||
			!QWLM_InFile(len - ofs_surf, ofs_st, 8 * nverts) || !QWLM_InFile(len - ofs_surf, ofs_xyz, 8 * nverts * num_frames) || ofs_end <= 0) {
			Con_Printf("&cf00qwl model&r: %s: surface %d is malformed\n", m->path, s);
			return false;
		}
		out = &m->surfaces[m->num_surfaces++];
		strlcpy(out->texture, (const char*)surf + ofs_shaders, min(sizeof(out->texture), 64));
		COM_StripExtension(out->texture, out->texture, sizeof(out->texture));
		out->vert_base = nv;
		out->idx_count = 3 * ntris;
		nv += nverts;
		ofs_surf += ofs_end;
	}

	m->vbase = qwlm_num_floats;
	m->num_verts = nv;
	m->num_frames = num_frames;
	uv_floats = (2 + 4) * nv;   // texture coords, then the skin (bone, bone, weight, weight)
	qwlm_verts = Q_realloc(qwlm_verts, sizeof(float) * (qwlm_num_floats + uv_floats + num_frames * nv * QWLM_FRAME_FLOATS));
	VectorSet(m->mins, 9999, 9999, 9999);
	VectorSet(m->maxs, -9999, -9999, -9999);
	m->radius = 0;

	// then their texture coords, every frame's vertices and the triangles
	ofs_surf = QWLM_Int(data + 100);
	for (s = 0; s < m->num_surfaces; ++s) {
		const byte* surf = data + ofs_surf;
		qwlm_surface_t* out = &m->surfaces[s];
		int nverts = QWLM_Int(surf + 80), ntris = QWLM_Int(surf + 84), i, t, k;
		const byte* st = surf + QWLM_Int(surf + 96);
		const byte* xyz = surf + QWLM_Int(surf + 100);
		const byte* tris = surf + QWLM_Int(surf + 88);
		float* uv = qwlm_verts + m->vbase + 2 * out->vert_base;

		float* skin = qwlm_verts + m->vbase + 2 * nv + 4 * out->vert_base;

		for (i = 0; i < nverts; ++i) {
			uv[2 * i] = QWLM_Float(st + 8 * i);
			uv[2 * i + 1] = QWLM_Float(st + 8 * i + 4);
			skin[4 * i] = skin[4 * i + 1] = 0;          // no rig: bone 0, no weight
			skin[4 * i + 2] = 1; skin[4 * i + 3] = 0;
		}
		for (f = 0; f < num_frames; ++f) {
			float* v = qwlm_verts + m->vbase + uv_floats + (f * nv + out->vert_base) * QWLM_FRAME_FLOATS;
			for (i = 0; i < nverts; ++i, v += QWLM_FRAME_FLOATS) {
				const byte* x = xyz + 8 * (f * nverts + i);
				unsigned short n = (unsigned short)QWLM_Short(x + 6);
				float lat = ((n >> 8) & 255) * (2 * M_PI) / 255, lng = (n & 255) * (2 * M_PI) / 255;
				v[0] = QWLM_Short(x) / 64.0f;
				v[1] = QWLM_Short(x + 2) / 64.0f;
				v[2] = QWLM_Short(x + 4) / 64.0f;
				v[3] = cos(lat) * sin(lng);
				v[4] = sin(lat) * sin(lng);
				v[5] = cos(lng);
				for (k = 0; k < 3; ++k) {
					m->mins[k] = min(m->mins[k], v[k]);
					m->maxs[k] = max(m->maxs[k], v[k]);
				}
				m->radius = max(m->radius, sqrt(v[0] * v[0] + v[1] * v[1]));
			}
		}
		out->idx_first = qwlm_num_index;
		qwlm_index = Q_realloc(qwlm_index, sizeof(unsigned int) * (qwlm_num_index + out->idx_count));
		for (t = 0; t < ntris; ++t) {
			for (k = 0; k < 3; ++k) {
				qwlm_index[qwlm_num_index++] = (unsigned int)bound(0, QWLM_Int(tris + 12 * t + 4 * k), nverts - 1);
			}
		}
		ofs_surf += QWLM_Int(surf + 104);
	}
	qwlm_num_floats += uv_floats + num_frames * nv * QWLM_FRAME_FLOATS;
	qwlm_uploaded = false;
	QWLM_LoadRig(m);
	return m->num_surfaces > 0;
}

// The surface's texture: its shader name, else that name beside the model. Full
// size and smoothly filtered whatever gl_picmip / gl_texturemode say: those are
// for the world, and a packed atlas shrunk 2^picmip times is noise.
#define QWLM_TEXMODE (TEX_MIPMAP | TEX_NOSCALE | TEX_NO_TEXTUREMODE)
static texture_ref QWLM_Texture(const qwlm_model_t* m, const qwlm_surface_t* surf, const char* suffix)
{
	// the normal / shine maps are data: no gamma, no lossy compression
	int mode = QWLM_TEXMODE | (*suffix ? TEX_LUMA | TEX_NOCOMPRESS : 0);
	char path[MAX_QPATH];
	texture_ref tex;

	snprintf(path, sizeof(path), "%s%s", surf->texture, suffix);
	tex = R_LoadTextureImage(path, path, 0, 0, mode);
	if (!R_TextureReferenceIsValid(tex)) {
		const char* slash = strrchr(m->path, '/');
		int dir_len = slash ? (int)(slash - m->path) : 0;
		snprintf(path, sizeof(path), "%.*s%s%s%s", dir_len, m->path, dir_len ? "/" : "", COM_SkipPath(surf->texture), suffix);
		tex = R_LoadTextureImage(path, path, 0, 0, mode);
	}
	if (R_TextureReferenceIsValid(tex)) {
		renderer.TextureSetFiltering(tex, texture_minification_linear_mipmap_linear, texture_magnification_linear);
	}
	return tex;
}

static qwlm_model_t* QWLM_Find(const char* path)
{
	extern int vid_restart_count;
	qwlm_model_t* m;
	int i;

	if (qwlm_restart != vid_restart_count) {
		// a vid_restart dropped the buffer, the vertex array and the textures
		qwlm_restart = vid_restart_count;
		qwlm_uploaded = false;
		for (i = 0; i < qwlm_num_models; ++i) {
			int s;
			for (s = 0; s < qwlm_models[i].num_surfaces; ++s) {
				qwlm_surface_t* surf = &qwlm_models[i].surfaces[s];
				memset(&surf->tex, 0, sizeof(surf->tex));
				memset(&surf->norm, 0, sizeof(surf->norm));
				memset(&surf->spec, 0, sizeof(surf->spec));
			}
		}
	}
	for (i = 0; i < qwlm_num_models; ++i) {
		if (!strcmp(qwlm_models[i].path, path)) {
			return qwlm_models[i].failed ? NULL : &qwlm_models[i];
		}
	}
	if (qwlm_num_models >= QWLM_MODELS) {
		return NULL;
	}
	m = &qwlm_models[qwlm_num_models++];
	memset(m, 0, sizeof(*m));
	strlcpy(m->path, path, sizeof(m->path));
	m->failed = !QWLM_Load(m);
	return m->failed ? NULL : m;
}

static qbool QWLM_Upload(void)
{
	if (!qwlm_uploaded || !R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data) || !R_BufferReferenceIsValid(r_buffer_qwl_model_index_data)) {
		int vsize = sizeof(float) * qwlm_num_floats, isize = sizeof(unsigned int) * qwlm_num_index;
		// no vertex array bound: creating an index buffer binds it into whichever is
		R_BindVertexArray(vao_none);
		if (R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data)) {
			buffers.Resize(r_buffer_qwl_model_vertex_data, vsize, qwlm_verts);
		}
		else {
			buffers.Create(r_buffer_qwl_model_vertex_data, buffertype_vertex, "qwl-models", vsize, qwlm_verts, bufferusage_constant_data);
		}
		if (R_BufferReferenceIsValid(r_buffer_qwl_model_index_data)) {
			buffers.Resize(r_buffer_qwl_model_index_data, isize, qwlm_index);
		}
		else {
			buffers.Create(r_buffer_qwl_model_index_data, buffertype_index, "qwl-models-index", isize, qwlm_index, bufferusage_constant_data);
		}
		qwlm_uploaded = R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data) && R_BufferReferenceIsValid(r_buffer_qwl_model_index_data);
	}
	if (qwlm_uploaded && !R_VertexArrayCreated(vao_qwl_model)) {
		R_GenVertexArray(vao_qwl_model);
		R_BindVertexArray(vao_none);
	}
	return qwlm_uploaded && R_VertexArrayCreated(vao_qwl_model);
}

// The vertex array pointed at model m blending frames f0 -> f1: attributes 0 / 1
// its position / normal in f0, 3 / 4 in f1, 2 its texture coords, 5 its skin.
static void QWLM_PointAttributes(const qwlm_model_t* m, int f0, int f1)
{
	GLsizei stride = sizeof(float) * QWLM_FRAME_FLOATS;
	uintptr_t base = sizeof(float) * m->vbase, skin = base + sizeof(float) * 2 * m->num_verts, frames = base + sizeof(float) * 6 * m->num_verts;
	uintptr_t a = frames + (uintptr_t)f0 * m->num_verts * stride, b = frames + (uintptr_t)f1 * m->num_verts * stride;

	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 0, 3, GL_FLOAT, GL_FALSE, stride, (void*)a, 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(a + sizeof(float) * 3), 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 2, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2, (void*)base, 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 3, 3, GL_FLOAT, GL_FALSE, stride, (void*)b, 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 4, 3, GL_FLOAT, GL_FALSE, stride, (void*)(b + sizeof(float) * 3), 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 5, 4, GL_FLOAT, GL_FALSE, sizeof(float) * 4, (void*)skin, 0);
	buffers.Bind(r_buffer_qwl_model_index_data);   // bound with the vertex array bound: it keeps it
}

// Column-major 4x4: out = a * b
static void QWLM_Mul(const float* a, const float* b, float* out)
{
	float r[16];
	int i, j;
	for (i = 0; i < 4; ++i) {
		for (j = 0; j < 4; ++j) {
			r[j * 4 + i] = a[i] * b[j * 4] + a[4 + i] * b[j * 4 + 1] + a[8 + i] * b[j * 4 + 2] + a[12 + i] * b[j * 4 + 3];
		}
	}
	memcpy(out, r, sizeof(r));
}

static void QWLM_Rotation(float* m, float degrees, int axis)
{
	float c = cos(DEG2RAD(degrees)), s = sin(DEG2RAD(degrees));
	int a = (axis + 1) % 3, b = (axis + 2) % 3;
	R_SetIdentityMatrix(m);
	m[a * 4 + a] = c; m[a * 4 + b] = s;
	m[b * 4 + a] = -s; m[b * 4 + b] = c;
}

static void QWLM_Translation(float* m, float x, float y, float z)
{
	R_SetIdentityMatrix(m);
	m[12] = x; m[13] = y; m[14] = z;
}

// The rig posed: each bone's matrix (column-major, model space), parents
// first: its parent's, then turned about its pivot by the pose (x, then y,
// then z). Returns how many.
static int QWLM_PoseBones(const qwlm_model_t* m, const qwl_model_pose_t* pose, float* out)
{
	int b, i;
	for (b = 0; b < m->num_bones; ++b) {
		float local[16], r[16], t[16];
		const float* h = m->bone_head[b];
		const float* rot = NULL;
		for (i = 0; pose && i < pose->bone_count; ++i) {
			if (pose->bones[i].bone && !strcmp(pose->bones[i].bone, m->bone_name[b])) rot = pose->bones[i].rot;
		}
		QWLM_Translation(local, h[0], h[1], h[2]);
		if (rot) {
			QWLM_Rotation(r, rot[2], 2); QWLM_Mul(local, r, local);
			QWLM_Rotation(r, rot[1], 1); QWLM_Mul(local, r, local);
			QWLM_Rotation(r, rot[0], 0); QWLM_Mul(local, r, local);
		}
		QWLM_Translation(t, -h[0], -h[1], -h[2]);
		QWLM_Mul(local, t, local);
		if (m->bone_parent[b] >= 0) QWLM_Mul(out + 16 * m->bone_parent[b], local, out + 16 * b);
		else memcpy(out + 16 * b, local, sizeof(local));
	}
	return m->num_bones;
}

qbool QWL_Model3D_Draw(const char* path, int width, int height, const qwl_model_view_t* view, mpic_t* pic, float* foot)
{
	qwlm_model_t* m = QWLM_Find(path);
	float proj[16], saved[16], turn[16], mv[16], mvp[16], t[16], half_w, half_h, dist, zoom, centre;
	float foot_clip[4], foot_pt[4];
	float rim[4] = { view->light[0], view->light[1], view->light[2], bound(0, view->lit, 1) };
	unsigned int previous;
	int viewport[4], x, y, s;

	if (!R_UseModernOpenGL() || !m || width <= 0 || height <= 0 || !GLM_CompileQWLModelProgram() || !QWLM_Upload()) {
		return false;
	}
	for (s = 0; s < m->num_surfaces; ++s) {
		if (!R_TextureReferenceIsValid(m->surfaces[s].tex)) {
			m->surfaces[s].tex = QWLM_Texture(m, &m->surfaces[s], "");
			m->surfaces[s].norm = QWLM_Texture(m, &m->surfaces[s], "_norm");
			m->surfaces[s].spec = QWLM_Texture(m, &m->surfaces[s], "_spec");
		}
	}

	// room in this frame's atlas
	if (qwlm_frame != curtime) {
		qwlm_frame = curtime;
		qwlm_shelf_x = qwlm_shelf_y = qwlm_shelf_h = 0;
	}
	{
		// on the current shelf, or a new one under it: wherever it shrinks least
		// (the atlas may be nearly full; smaller beats not drawn)
		float here = min(1.0f, min((QWLM_ATLAS_W - qwlm_shelf_x) / (float)width, (QWLM_ATLAS_H - qwlm_shelf_y) / (float)height));
		float below = min(1.0f, min((float)QWLM_ATLAS_W / width, (QWLM_ATLAS_H - qwlm_shelf_y - qwlm_shelf_h) / (float)height));
		if (below > here) {
			qwlm_shelf_x = 0;
			qwlm_shelf_y += qwlm_shelf_h;
			qwlm_shelf_h = 0;
			here = below;
		}
		if (here * height < 16 || here * width < 16) {
			return false;
		}
		width = (int)(width * here);
		height = (int)(height * here);
	}
	x = qwlm_shelf_x;
	y = qwlm_shelf_y;

	R_GetViewport(viewport);
	if (!GL_FramebufferOffscreenBegin(QWLM_ATLAS_W, QWLM_ATLAS_H, &previous)) {
		return false;
	}
	R_ApplyRenderingState(r_state_qwl_model);
	if (x == 0 && y == 0) {
		R_Viewport(0, 0, QWLM_ATLAS_W, QWLM_ATLAS_H);
		R_ClearColor(0, 0, 0, 0);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	}
	R_Viewport(x, y, width, height);
	qwlm_shelf_x += width;
	qwlm_shelf_h = max(qwlm_shelf_h, height);

	// the camera: at zoom 1 the model, turned any way, fits the picture with a margin
	zoom = max(0.05f, view->zoom);
	centre = (m->mins[2] + m->maxs[2]) / 2;
	half_h = max((m->maxs[2] - m->mins[2]) / 2, m->radius * height / (float)width) * 1.08f;
	half_w = half_h * width / (float)height;
	dist = 4 * max(half_h, m->radius);
	R_PushProjectionMatrix(saved);
	R_IdentityProjectionView();
	R_Frustum(-half_w / zoom / 4, half_w / zoom / 4, -half_h / zoom / 4, half_h / zoom / 4, dist / 4, dist * 4);
	memcpy(proj, R_ProjectionMatrix(), sizeof(proj));
	R_PopProjectionMatrix(saved);

	// turn = pitch * (quake z-up -> gl y-up) * yaw; mv = back off * turn * centre the model
	QWLM_Rotation(turn, view->pitch, 0);
	QWLM_Rotation(t, -90, 0);
	QWLM_Mul(turn, t, turn);
	QWLM_Rotation(t, view->yaw, 2);
	QWLM_Mul(turn, t, turn);
	QWLM_Translation(t, 0, 0, -dist);
	QWLM_Mul(t, turn, mv);
	QWLM_Translation(t, 0, 0, -centre);
	QWLM_Mul(mv, t, mv);
	QWLM_Mul(proj, mv, mvp);

	// samplers set each draw: a recompile (vid_restart, r_program changes) resets them
	R_ProgramUse(r_program_qwl_model);
	R_ProgramUniform1i(r_program_uniform_qwl_model_tex, 0);
	R_ProgramUniform1i(r_program_uniform_qwl_model_norm, 1);
	R_ProgramUniform1i(r_program_uniform_qwl_model_spec, 2);
	R_ProgramUniformMatrix4fv(r_program_uniform_qwl_model_mvp, mvp);
	R_ProgramUniformMatrix4fv(r_program_uniform_qwl_model_turn, turn);
	R_ProgramUniform4fv(r_program_uniform_qwl_model_rim, rim);
	{
		// the frames to blend (the pose's frame wraps round the model's frames), the bones
		static float bones[16 * QWLM_BONES];
		const qwl_model_pose_t* pose = view->pose;
		float fr = m->num_frames > 1 && pose ? (float)fmod(max(0.0f, pose->frame), (float)m->num_frames) : 0;
		int f0 = (int)fr, nb = pose && m->num_bones ? QWLM_PoseBones(m, pose, bones) : 0;
		QWLM_PointAttributes(m, f0, (f0 + 1) % m->num_frames);
		R_ProgramUniform1f(r_program_uniform_qwl_model_lerp, fr - f0);
		R_ProgramUniform1i(r_program_uniform_qwl_model_skinned, nb > 0);
		if (nb > 0) R_ProgramUniformMatrix4fv(r_program_uniform_qwl_model_bones, bones);
	}
	for (s = 0; s < m->num_surfaces; ++s) {
		const qwlm_surface_t* surf = &m->surfaces[s];
		qbool norm = R_TextureReferenceIsValid(surf->norm), spec = R_TextureReferenceIsValid(surf->spec);
		renderer.TextureUnitBind(0, surf->tex);
		renderer.TextureUnitBind(1, norm ? surf->norm : surf->tex);
		renderer.TextureUnitBind(2, spec ? surf->spec : surf->tex);
		R_ProgramUniform1i(r_program_uniform_qwl_model_maps, (norm ? 1 : 0) | (spec ? 2 : 0));
		GL_DrawElementsBaseVertex(GL_TRIANGLES, surf->idx_count, GL_UNSIGNED_INT, (GLvoid*)(sizeof(unsigned int) * surf->idx_first), surf->vert_base);
	}

	GL_FramebufferOffscreenEnd(previous);
	R_Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);

	// the picture: the atlas rect, upright (the framebuffer's rows run bottom-up)
	pic->texnum = GL_FramebufferTextureReference(framebuffer_qwl_models, fbtex_standard);
	pic->width = width;
	pic->height = height;
	pic->sl = x / (float)QWLM_ATLAS_W;
	pic->sh = (x + width) / (float)QWLM_ATLAS_W;
	pic->tl = (y + height) / (float)QWLM_ATLAS_H;
	pic->th = y / (float)QWLM_ATLAS_H;

	// where the foot of the model lands, as a fraction of the picture from the top
	foot_pt[0] = foot_pt[1] = 0;
	foot_pt[2] = m->mins[2];
	foot_pt[3] = 1;
	R_MultiplyVector(mvp, foot_pt, foot_clip);
	if (foot) {
		*foot = foot_clip[3] > 0 ? (1 - foot_clip[1] / foot_clip[3]) / 2 : 1;
	}
	return true;
}

#else // classic renderer only: there's no 3D picture, the caller draws its fallback

qbool QWL_Model3D_Draw(const char* path, int width, int height, const qwl_model_view_t* view, mpic_t* pic, float* foot)
{
	return false;
}

#endif // RENDERER_OPTION_MODERN_OPENGL
