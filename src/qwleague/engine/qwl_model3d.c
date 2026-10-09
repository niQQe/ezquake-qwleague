/*
QWLeague UI 3D models: a static .md3 drawn live into a picture for the 2D
layer. What it is and the files a model needs: qwl_model3d.h.

How: the model is read once (frame 0) into one vertex buffer shared by every
model; each draw renders it into this frame's offscreen atlas
(framebuffer_qwl_models: models packed on shelves, refilled every frame) with
its own shader (glsl/qwl_model.*.glsl) and hands back that rect. Nothing here
touches the engine's model cache or the world renderer; the engine side is a
handful of registrations, each marked "QWLeague 3D models": the program and
its uniforms (r_program.h, gl_program.c), the buffer (r_buffers.h), the vertex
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
#define QWLM_FLOATS     8      // per vertex: position, normal, texture coords
#define QWLM_ATLAS_W    4096   // the offscreen atlas
#define QWLM_ATLAS_H    2048

typedef struct {
	int first, count;          // vertices in the shared buffer
	char texture[MAX_QPATH];
	texture_ref tex, norm, spec;   // colour; <texture>_norm, <texture>_spec if there
} qwlm_surface_t;

typedef struct {
	char path[MAX_QPATH];
	qbool failed;
	vec3_t mins, maxs;
	float radius;              // furthest vertex from the vertical axis
	int num_surfaces;
	qwlm_surface_t surfaces[QWLM_SURFACES];
} qwlm_model_t;

static qwlm_model_t qwlm_models[QWLM_MODELS];
static int qwlm_num_models;
static float* qwlm_verts;      // every model's vertices, as uploaded
static int qwlm_num_verts;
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

// Reads frame 0 of an .md3 into qwlm_verts, one surface per texture.
static qbool QWLM_Load(qwlm_model_t* m)
{
	int len = 0, s, ofs_surf, num_surfaces;
	byte* data = FS_LoadTempFile(m->path, &len);

	if (!data || len < 108 || QWLM_Int(data) != MD3_IDENT) {
		Con_Printf("&cf00qwl model&r: can't read %s\n", m->path);
		return false;
	}
	num_surfaces = QWLM_Int(data + 84);
	ofs_surf = QWLM_Int(data + 100);
	if (QWLM_Int(data + 76) < 1 || !QWLM_InFile(len, QWLM_Int(data + 92), 56)) {
		return false;
	}
	VectorSet(m->mins, 9999, 9999, 9999);
	VectorSet(m->maxs, -9999, -9999, -9999);
	m->radius = 0;
	for (s = 0; s < num_surfaces && m->num_surfaces < QWLM_SURFACES; ++s) {
		const byte* surf = data + ofs_surf;
		int nverts, ntris, ofs_tris, ofs_shaders, ofs_st, ofs_xyz, ofs_end, t, k;
		qwlm_surface_t* out;
		float* v;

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
		if (nverts <= 0 || ntris <= 0 || nverts > 1 << 20 || ntris > 1 << 20 ||
			!QWLM_InFile(len - ofs_surf, ofs_tris, 12 * ntris) || !QWLM_InFile(len - ofs_surf, ofs_shaders, 68) ||
			!QWLM_InFile(len - ofs_surf, ofs_st, 8 * nverts) || !QWLM_InFile(len - ofs_surf, ofs_xyz, 8 * nverts) || ofs_end <= 0) {
			return false;
		}

		out = &m->surfaces[m->num_surfaces++];
		strlcpy(out->texture, (const char*)surf + ofs_shaders, min(sizeof(out->texture), 64));
		COM_StripExtension(out->texture, out->texture, sizeof(out->texture));
		out->first = qwlm_num_verts;
		out->count = 3 * ntris;
		qwlm_verts = Q_realloc(qwlm_verts, sizeof(float) * QWLM_FLOATS * (qwlm_num_verts + out->count));
		v = qwlm_verts + QWLM_FLOATS * qwlm_num_verts;
		for (t = 0; t < ntris; ++t) {
			for (k = 0; k < 3; ++k, v += QWLM_FLOATS) {
				int i = QWLM_Int(surf + ofs_tris + 12 * t + 4 * k);
				const byte* xyz;
				float lat, lng;
				unsigned short n;

				i = bound(0, i, nverts - 1);
				xyz = surf + ofs_xyz + 8 * i;
				v[0] = QWLM_Short(xyz) / 64.0f;
				v[1] = QWLM_Short(xyz + 2) / 64.0f;
				v[2] = QWLM_Short(xyz + 4) / 64.0f;
				n = (unsigned short)QWLM_Short(xyz + 6);
				lat = ((n >> 8) & 255) * (2 * M_PI) / 255;
				lng = (n & 255) * (2 * M_PI) / 255;
				v[3] = cos(lat) * sin(lng);
				v[4] = sin(lat) * sin(lng);
				v[5] = cos(lng);
				v[6] = QWLM_Float(surf + ofs_st + 8 * i);
				v[7] = QWLM_Float(surf + ofs_st + 8 * i + 4);
				m->mins[0] = min(m->mins[0], v[0]); m->maxs[0] = max(m->maxs[0], v[0]);
				m->mins[1] = min(m->mins[1], v[1]); m->maxs[1] = max(m->maxs[1], v[1]);
				m->mins[2] = min(m->mins[2], v[2]); m->maxs[2] = max(m->maxs[2], v[2]);
				m->radius = max(m->radius, sqrt(v[0] * v[0] + v[1] * v[1]));
			}
		}
		qwlm_num_verts += out->count;
		ofs_surf += ofs_end;
	}
	qwlm_uploaded = false;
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
	if (!qwlm_uploaded || !R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data)) {
		int size = sizeof(float) * QWLM_FLOATS * qwlm_num_verts;
		if (R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data)) {
			buffers.Resize(r_buffer_qwl_model_vertex_data, size, qwlm_verts);
		}
		else {
			buffers.Create(r_buffer_qwl_model_vertex_data, buffertype_vertex, "qwl-models", size, qwlm_verts, bufferusage_constant_data);
		}
		qwlm_uploaded = R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data);
	}
	if (qwlm_uploaded && !R_VertexArrayCreated(vao_qwl_model)) {
		GLsizei stride = sizeof(float) * QWLM_FLOATS;
		R_GenVertexArray(vao_qwl_model);
		GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0, 0);
		GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 3), 0);
		GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 6), 0);
		R_BindVertexArray(vao_none);
	}
	return qwlm_uploaded && R_VertexArrayCreated(vao_qwl_model);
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
	for (s = 0; s < m->num_surfaces; ++s) {
		const qwlm_surface_t* surf = &m->surfaces[s];
		qbool norm = R_TextureReferenceIsValid(surf->norm), spec = R_TextureReferenceIsValid(surf->spec);
		renderer.TextureUnitBind(0, surf->tex);
		renderer.TextureUnitBind(1, norm ? surf->norm : surf->tex);
		renderer.TextureUnitBind(2, spec ? surf->spec : surf->tex);
		R_ProgramUniform1i(r_program_uniform_qwl_model_maps, (norm ? 1 : 0) | (spec ? 2 : 0));
		GL_DrawArrays(GL_TRIANGLES, surf->first, surf->count);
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
