/*
QWLeague UI 3D models: a static .md3 drawn live into a picture for the 2D
layer. What it is and the files a model needs: qwl_model3d.h.

How: the model is read once, every frame of it, by a worker (QWLM_Read), then
joined on the main thread into one vertex buffer and one index buffer shared
by every model (a model's block: its texture coords, its skin, then each
frame's positions and normals); its textures are kept in one table shared
by every model (qwlm_tex), loaded by qwl_picload.c; each draw points the attributes at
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
#include "qwl_host.h"
#include "qwl_model3d.h"
#include "qwl_model3d_internal.h"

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
#include "image.h"
#include "qwl_picload.h"

#include <SDL_mutex.h>
#include <SDL_thread.h>

// The parser's copies of the formats' marks are the engine's.
typedef char qwlm_formats_match[(QWLM_MDL_IDENT == IDPOLYHEADER && QWLM_MDL_VERSION == ALIAS_VERSION
                                 && QWLM_MD3_IDENT == MD3_IDENT && QWLM_NORMALS == NUMVERTEXNORMALS) ? 1 : -1];

#define QWLM_MODELS     32     // loaded at once (SHOOTING's eight weapons, the players)
#define QWLM_ATLAS_W    4096   // the offscreen atlas
#define QWLM_ATLAS_H    2048


static qwlm_model_t qwlm_models[QWLM_MODELS];
static int qwlm_num_models;
static float* qwlm_verts;      // every model's block, as uploaded
static int qwlm_num_floats;
static unsigned int* qwlm_index;   // every surface's triangles, surface-local
static int qwlm_num_index;
static qbool qwlm_uploaded;
static int qwlm_restart = -1;
static SDL_mutex* qwlm_mx;
static SDL_cond* qwlm_cv;
static qwlm_model_t* qwlm_jobs[QWLM_MODELS];   // waiting for the worker
static int qwlm_num_jobs;
static qbool qwlm_started;     // QWL_Model3D_Start ran
static qbool qwlm_worker;      // it started (else models are read on the main thread)
// Model textures, shared (a helmet's maps are the character's part and its
// own preview's): a loose .png is read off the main thread (qwl_picload.c),
// so a model's first draw never stalls on its maps — it's drawn once they're in.
#define QWLM_TEXTURES   64
typedef enum { QWLM_TEX_LOADING, QWLM_TEX_IN, QWLM_TEX_NONE } qwlm_tex_state_t;
typedef struct {
	char name[MAX_QPATH];      // its path, no extension
	texture_ref tex;
	qwlm_tex_state_t state;
	int mode;                  // its TEX_*
	qbool soon;                // LOADING: asked for as wanted on screen (else prefetched, or the queue was full)
} qwlm_tex_t;
static qwlm_tex_t qwlm_tex[QWLM_TEXTURES];
static int qwlm_num_tex;

// An .mdl's skin as a pose dresses it (which skin, its colours, a tint), made
// when first asked for: a few kept (a teammate and an enemy on one screen, the
// last few looks picked), the least lately drawn making way.
#define QWLM_PLAYER_SKINS 8
typedef struct {
	const qwlm_surface_t* surf;
	char skin[32];
	int top, bottom;
	qbool tint;
	byte rgb[3];
	int mode;
	texture_ref tex;
	double used;
} qwlm_pskin_t;
static qwlm_pskin_t qwlm_pskins[QWLM_PLAYER_SKINS];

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

// Whether <gamedir>/<path> is a file of its own (else it's in a pak, or nowhere).
static qbool QWLM_LooseFile(const char* path)
{
	char os_path[MAX_OSPATH];
	FILE* f;
	snprintf(os_path, sizeof(os_path), "%s/%s", com_gamedir, path);
	if (!(f = fopen(os_path, "rb"))) return false;
	fclose(f);
	return true;
}

// <gamedir>/<path> whole, as an OS file (any thread; free it), else NULL
// (none, too big, unread, or no memory).
static byte* QWLM_ReadFile(const char* path, int* len)
{
	char os_path[MAX_OSPATH];
	byte* data = NULL;
	long n;
	FILE* f;

	snprintf(os_path, sizeof(os_path), "%s/%s", com_gamedir, path);
	if (!(f = fopen(os_path, "rb"))) {
		return NULL;
	}
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && n < (1 << 30) && fseek(f, 0, SEEK_SET) == 0) {
		data = malloc((size_t)n);   // (a worker, a size from the disk: malloc)
		if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
			free(data);
			data = NULL;
		}
		*len = (int)n;
	}
	fclose(f);
	return data;
}

// The model and its rig, parsed: from loose files (a worker), else by the
// filesystem's search (paks; the main thread: FS_LoadTempFile isn't safe off it).
static void QWLM_Read(qwlm_model_t* m, qbool loose)
{
	char rig_path[MAX_QPATH];
	byte *data, *rig;
	int len = 0;
	qbool ok;

	data = loose ? QWLM_ReadFile(m->path, &len) : FS_LoadTempFile(m->path, &len);
	ok = QWLM_Parse(m, data, len);
	if (loose) free(data);   // (a pak's is the filesystem's temp buffer: not ours)
	if (ok) {
		COM_StripExtension(m->path, rig_path, sizeof(rig_path));
		strlcat(rig_path, ".rig", sizeof(rig_path));
		len = 0;
		rig = loose ? QWLM_ReadFile(rig_path, &len) : FS_LoadTempFile(rig_path, &len);
		if (rig) QWLM_ParseRig(m, rig, len);
		if (loose) free(rig);
	}
	if (qwlm_mx) SDL_LockMutex(qwlm_mx);
	m->state = ok ? QWLM_PARSED : QWLM_FAILED;
	if (qwlm_mx) SDL_UnlockMutex(qwlm_mx);
}

static int QWLM_Worker(void* unused)
{
	SDL_LockMutex(qwlm_mx);
	for (;;) {
		qwlm_model_t* m;
		while (!qwlm_num_jobs) SDL_CondWait(qwlm_cv, qwlm_mx);
		m = qwlm_jobs[0];
		memmove(qwlm_jobs, qwlm_jobs + 1, --qwlm_num_jobs * sizeof(qwlm_jobs[0]));
		SDL_UnlockMutex(qwlm_mx);
		QWLM_Read(m, true);
		SDL_LockMutex(qwlm_mx);
	}
	return 0;
}

void QWL_Model3D_Start(void)
{
	SDL_Thread* t;
	if (qwlm_started) {
		return;
	}
	qwlm_started = true;
	if (!(qwlm_mx = SDL_CreateMutex()) || !(qwlm_cv = SDL_CreateCond())) {
		Com_Printf("qwl models: no worker thread (%s)\n", SDL_GetError());   // read on the main thread then
		return;
	}
	if ((t = SDL_CreateThread(QWLM_Worker, "QWLeague models", NULL)) != NULL) {
		SDL_DetachThread(t);
		qwlm_worker = true;
	}
	else Com_Printf("qwl models: no worker thread (%s)\n", SDL_GetError());
}

// A loose model goes to the worker; one in a pak (or with no worker) is read
// here and now.
static void QWLM_StartReading(qwlm_model_t* m)
{
	qbool loose = QWLM_LooseFile(m->path);
	QWL_Model3D_Start();
	if (!loose || !qwlm_worker) {
		QWLM_Read(m, loose);
		return;
	}
	SDL_LockMutex(qwlm_mx);
	qwlm_jobs[qwlm_num_jobs++] = m;   // one job a model at most: QWLM_MODELS is room enough
	SDL_CondSignal(qwlm_cv);
	SDL_UnlockMutex(qwlm_mx);
}

// The surface's texture: its shader name, else that name beside the model. Full
// size and smoothly filtered whatever gl_picmip / gl_texturemode say: those are
// for the world, and a packed atlas shrunk 2^picmip times is noise.
#define QWLM_TEXMODE (TEX_MIPMAP | TEX_NOSCALE | TEX_NO_TEXTUREMODE)

static void QWLM_TextureFilter(texture_ref tex)
{
	renderer.TextureSetFiltering(tex, texture_minification_linear_mipmap_linear, texture_magnification_linear);
}

// Asks the loader (qwl_picload.c) for a texture on its way: now (a draw
// wants it) ahead of what's prefetched. Not queued (full): asked again on the
// next draw.
static void QWLM_TextureAsk(qwlm_tex_t* t, qbool now)
{
	char file[MAX_QPATH];
	if (t->state != QWLM_TEX_LOADING || t->soon) return;
	snprintf(file, sizeof(file), "%s.png", t->name);
	if (now) t->soon = QWL_PicLoad_Request(QWL_PIC_FILE, file, t->mode);
	else QWL_PicLoad_Prefetch(QWL_PIC_FILE, file, t->mode);
}

// Its index in qwlm_tex (-1: no room). A loose .png is asked of the loader
// (now: wanted on screen, ahead of prefetches); anything else (a pak, another
// format, the old gamma) is loaded here, the usual way.
static int QWLM_Texture(const qwlm_model_t* m, const qwlm_surface_t* surf, const char* suffix, qbool data, qbool now)
{
	// the normal / shine maps are data: no gamma, no lossy compression
	int mode = QWLM_TEXMODE | (data ? TEX_LUMA | TEX_NOCOMPRESS : 0), i, c;
	const char* slash = strrchr(m->path, '/');
	int dir_len = slash ? (int)(slash - m->path) : 0;
	char path[2][MAX_QPATH];
	qwlm_tex_t* t;

	snprintf(path[0], sizeof(path[0]), "%s%s", surf->texture, suffix);
	snprintf(path[1], sizeof(path[1]), "%.*s%s%s%s", dir_len, m->path, dir_len ? "/" : "", COM_SkipPath(surf->texture), suffix);
	for (c = 0; c < 2; ++c) {
		for (i = 0; i < qwlm_num_tex; ++i) {
			if (!strcmp(qwlm_tex[i].name, path[c])) return i;
		}
	}
	if (qwlm_num_tex >= QWLM_TEXTURES) {
		QWL_TableFull("model textures (QWLM_TEXTURES)", QWLM_TEXTURES);
		return -1;
	}
	t = &qwlm_tex[qwlm_num_tex];
	memset(t, 0, sizeof(*t));
	t->state = QWLM_TEX_NONE;
	strlcpy(t->name, path[0], sizeof(t->name));
	t->mode = mode;
	for (c = 0; c < 2; ++c) {
		if (!R_OldGammaBehaviour() && QWLM_LooseFile(va("%s.png", path[c]))) {
			strlcpy(t->name, path[c], sizeof(t->name));
			t->state = QWLM_TEX_LOADING;
			QWLM_TextureAsk(t, now);
			return qwlm_num_tex++;
		}
	}
	for (c = 0; c < 2 && t->state == QWLM_TEX_NONE; ++c) {
		t->tex = R_LoadTextureImage(path[c], path[c], 0, 0, mode);
		if (R_TextureReferenceIsValid(t->tex)) {
			strlcpy(t->name, path[c], sizeof(t->name));
			t->state = QWLM_TEX_IN;
			QWLM_TextureFilter(t->tex);
		}
	}
	return qwlm_num_tex++;
}

void QWL_Model3D_TextureIn(const char* file, texture_ref tex)
{
	char name[MAX_QPATH];
	int i;
	COM_StripExtension(file, name, sizeof(name));
	for (i = 0; i < qwlm_num_tex; ++i) {
		qwlm_tex_t* t = &qwlm_tex[i];
		if (t->state == QWLM_TEX_LOADING && !strcmp(t->name, name)) {
			t->tex = tex;
			t->state = R_TextureReferenceIsValid(tex) ? QWLM_TEX_IN : QWLM_TEX_NONE;
			if (t->state == QWLM_TEX_IN) QWLM_TextureFilter(tex);
			return;
		}
	}
	if (R_TextureReferenceIsValid(tex)) R_DeleteTexture(&tex);   // asked for before a vid_restart: no one's now
}

// The texture to bind for qwlm_tex index i (invalid: none).
static texture_ref QWLM_TextureRef(int i)
{
	static const texture_ref none;
	return i >= 0 && qwlm_tex[i].state == QWLM_TEX_IN ? qwlm_tex[i].tex : none;
}

// Shade i (0-15) of player colour c's palette row, as R_TranslatePlayerSkin
// swaps it in: the rows from 8 on run backwards, as their art does. 16 has no
// row of its own (black on the scoreboard): the darkest greys.
static byte QWLM_ColourShade(int c, int i)
{
	if (c >= 16) return (byte)(i / 4);
	return (byte)(c < 8 ? 16 * c + i : 16 * c + 15 - i);
}

// The skin's pixels, RGBA, *w x *h, as the game finds skins/<name> (skin.c
// Skin_PixelsLoad): a 32-bit picture first, kept as it is; else a classic
// .pcx, else the model's own, their shirt (palette 16-31) and pants (96-111)
// rows swapped for colours top / bottom (R_TranslatePlayerSkin), on the
// model's skin size (a .pcx is 320 x 200, its top left the model's). Q_free it.
static byte* QWLM_SkinPixels(const qwlm_surface_t* surf, const char* name, int top, int bottom, int* w, int* h)
{
	byte translate[256], *rgba, *pcx = NULL;
	const byte* src;
	int i, x, y, sw, sh;

	if (!gl_no24bit.integer && (rgba = R_LoadImagePixels(va("skins/%s", name), 0, 0, TEX_NO_PCX, w, h)) != NULL) {
		return rgba;
	}
	if ((pcx = Image_LoadPCX(NULL, va("skins/%s.pcx", name), 0, 0, &sw, &sh)) != NULL) {
		src = pcx;
	}
	else {
		src = surf->skin8;
		sw = surf->skin_w;
		sh = surf->skin_h;
	}
	for (i = 0; i < 256; ++i) translate[i] = (byte)i;
	for (i = 0; i < 16; ++i) {
		translate[16 + i] = QWLM_ColourShade(top, i);
		translate[96 + i] = QWLM_ColourShade(bottom, i);
	}
	*w = surf->skin_w;
	*h = surf->skin_h;
	rgba = Q_malloc(4 * *w * *h);
	for (y = 0; y < *h; ++y) {
		for (x = 0; x < *w; ++x) {
			const byte* c = host_basepal + 3 * translate[x < sw && y < sh ? src[y * sw + x] : 0];
			byte* out = rgba + 4 * (y * *w + x);
			out[0] = c[0];
			out[1] = c[1];
			out[2] = c[2];
			out[3] = 255;
		}
	}
	Q_free(pcx);
	return rgba;
}

// The skin tinted in rgb, mode the way (r_skincolormode), as Skin_ApplyRGBColor does.
static void QWLM_Tint(byte* rgba, int n, const byte* rgb, int mode)
{
	int i, k;
	for (i = 0; i < n; ++i, rgba += 4) {
		for (k = 0; k < 3; ++k) {
			switch (mode) {
				case 0: rgba[k] = rgb[k]; break;                                   // solid
				case 1: case 3: break;                                             // none
				case 2: rgba[k] = (byte)(rgb[k] * (255 - rgba[k]) / 255); break;   // blend
				case 4: rgba[k] = (byte)min(255, rgba[k] + rgb[k]); break;         // add
				default: rgba[k] = (byte)(rgb[k] * rgba[k] / 255); break;          // multiplied
			}
		}
	}
}

// An .mdl surface's skin as the pose dresses it (qwl_model_pose_t: which skin,
// its colours, a tint), as the game dresses a player. Made on the first ask,
// then kept (qwlm_pskins).
static texture_ref QWLM_PlayerSkin(const qwlm_model_t* m, const qwlm_surface_t* surf, const qwl_model_pose_t* pose)
{
	static const byte none[3];
	qwlm_pskin_t* p = &qwlm_pskins[0];
	const char* name = pose && pose->player_skin && pose->player_skin[0] ? pose->player_skin : "base";
	int top = pose && pose->colours ? bound(0, pose->top, 16) : 1, bottom = pose && pose->colours ? bound(0, pose->bottom, 16) : 6;   // 1 and 6: as it is
	qbool tint = pose && pose->tint;
	const byte* rgb = tint ? pose->tint_rgb : none;
	int mode = tint ? pose->tint_mode : 0, i, w, h;
	byte* rgba;

	for (i = 0; i < QWLM_PLAYER_SKINS; ++i) {
		qwlm_pskin_t* q = &qwlm_pskins[i];
		if (q->surf == surf && !strcmp(q->skin, name) && q->top == top && q->bottom == bottom && q->tint == tint &&
			!memcmp(q->rgb, rgb, 3) && q->mode == mode && R_TextureReferenceIsValid(q->tex)) {
			q->used = curtime;
			return q->tex;
		}
	}
	for (i = 0; i < QWLM_PLAYER_SKINS && R_TextureReferenceIsValid(p->tex); ++i) {   // an empty slot, else the least lately drawn
		qwlm_pskin_t* q = &qwlm_pskins[i];
		if (!R_TextureReferenceIsValid(q->tex) || q->used < p->used) p = q;
	}
	if (R_TextureReferenceIsValid(p->tex)) R_DeleteTexture(&p->tex);

	rgba = QWLM_SkinPixels(surf, name, top, bottom, &w, &h);
	if (tint) QWLM_Tint(rgba, w * h, rgb, mode);
	p->surf = surf;
	strlcpy(p->skin, name, sizeof(p->skin));
	p->top = top;
	p->bottom = bottom;
	p->tint = tint;
	memcpy(p->rgb, rgb, 3);
	p->mode = mode;
	p->used = curtime;
	p->tex = R_LoadTexture(va("qwl:%s:%d", m->path, (int)(p - qwlm_pskins)), w, h, rgba, QWLM_TEXMODE, 4);   // its slot's: one texture each
	Q_free(rgba);
	if (R_TextureReferenceIsValid(p->tex)) QWLM_TextureFilter(p->tex);
	return p->tex;
}

// The surface's maps, asked for (now: by a draw, which also hurries any
// prefetched); true when none is still on its way.
static qbool QWLM_SurfaceMaps(const qwlm_model_t* m, qwlm_surface_t* surf, qbool now)
{
	if (surf->skin8) {   // an .mdl's: its skin is coloured when drawn (QWLM_PlayerSkin), it has no maps
		surf->maps = true;
		surf->tex = surf->norm = surf->spec = -1;
		return true;
	}
	if (!surf->maps) {
		surf->maps = true;
		surf->tex = QWLM_Texture(m, surf, "", false, now);
		surf->norm = QWLM_Texture(m, surf, "_norm", true, now);
		surf->spec = QWLM_Texture(m, surf, "_spec", true, now);
	}
	else if (now) {
		if (surf->tex >= 0) QWLM_TextureAsk(&qwlm_tex[surf->tex], true);
		if (surf->norm >= 0) QWLM_TextureAsk(&qwlm_tex[surf->norm], true);
		if (surf->spec >= 0) QWLM_TextureAsk(&qwlm_tex[surf->spec], true);
	}
	return (surf->tex < 0 || qwlm_tex[surf->tex].state != QWLM_TEX_LOADING) &&
		(surf->norm < 0 || qwlm_tex[surf->norm].state != QWLM_TEX_LOADING) &&
		(surf->spec < 0 || qwlm_tex[surf->spec].state != QWLM_TEX_LOADING);
}

static qwlm_state_t QWLM_State(const qwlm_model_t* m)
{
	qwlm_state_t state;
	if (qwlm_mx) SDL_LockMutex(qwlm_mx);
	state = m->state;
	if (qwlm_mx) SDL_UnlockMutex(qwlm_mx);
	return state;
}

// A model the worker is done with, joined to the shared buffers (they're
// uploaded again on the next draw); one prefetched has its textures asked for.
static void QWLM_Join(qwlm_model_t* m)
{
	qwlm_state_t state = QWLM_State(m);
	int s;

	if (state == QWLM_READING || state == QWLM_READY) {
		return;
	}
	if (m->error[0]) {
		Con_Printf("&cf00qwl model&r: %s\n", m->error);
		m->error[0] = 0;
	}
	if (state == QWLM_PARSED) {
		m->vbase = qwlm_num_floats;
		qwlm_verts = Q_realloc(qwlm_verts, sizeof(float) * (qwlm_num_floats + m->num_floats));
		memcpy(qwlm_verts + qwlm_num_floats, m->verts, sizeof(float) * m->num_floats);
		qwlm_num_floats += m->num_floats;
		for (s = 0; s < m->num_surfaces; ++s) {
			m->surfaces[s].idx_first += qwlm_num_index;
		}
		qwlm_index = Q_realloc(qwlm_index, sizeof(unsigned int) * (qwlm_num_index + m->num_index));
		memcpy(qwlm_index + qwlm_num_index, m->index, sizeof(unsigned int) * m->num_index);
		qwlm_num_index += m->num_index;
		qwlm_uploaded = false;
		m->state = QWLM_READY;   // the worker's done with it: the main thread's alone now
		if (m->prefetched) {
			for (s = 0; s < m->num_surfaces; ++s) {
				QWLM_SurfaceMaps(m, &m->surfaces[s], false);
			}
		}
	}
	free(m->verts);   // (the parser's malloc)
	free(m->index);
	m->verts = NULL;
	m->index = NULL;
	m->num_floats = m->num_index = 0;
}

static qwlm_model_t* QWLM_Find(const char* path)
{
	qwlm_model_t* m;
	int i;

	if (qwlm_restart != vid_restart_count) {
		// a vid_restart dropped the buffer, the vertex array and the textures
		qwlm_restart = vid_restart_count;
		qwlm_uploaded = false;
		qwlm_num_tex = 0;
		memset(qwlm_pskins, 0, sizeof(qwlm_pskins));
		for (i = 0; i < qwlm_num_models; ++i) {
			int s;
			if (QWLM_State(&qwlm_models[i]) != QWLM_READY) continue;   // a worker may have it: no maps asked yet anyway
			for (s = 0; s < qwlm_models[i].num_surfaces; ++s) {
				qwlm_surface_t* surf = &qwlm_models[i].surfaces[s];
				surf->maps = false;
				surf->skin[0] = 0;
				surf->skin_tex = -1;
			}
		}
	}
	for (i = 0; i < qwlm_num_models; ++i) {
		if (!strcmp(qwlm_models[i].path, path)) {
			m = &qwlm_models[i];
			QWLM_Join(m);
			return QWLM_State(m) == QWLM_FAILED ? NULL : m;
		}
	}
	if (qwlm_num_models >= QWLM_MODELS) {
		QWL_TableFull("models (QWLM_MODELS)", QWLM_MODELS);
		return NULL;
	}
	m = &qwlm_models[qwlm_num_models++];
	memset(m, 0, sizeof(*m));
	strlcpy(m->path, path, sizeof(m->path));
	m->state = QWLM_READING;
	QWLM_StartReading(m);
	QWLM_Join(m);
	return QWLM_State(m) == QWLM_FAILED ? NULL : m;
}

static qbool QWLM_Upload(void)
{
	if (!qwlm_uploaded || !R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data) || !R_BufferReferenceIsValid(r_buffer_qwl_model_index_data)) {
		int vsize = sizeof(float) * qwlm_num_floats, isize = sizeof(unsigned int) * qwlm_num_index;
		// no vertex array bound: creating an index buffer binds it into whichever is.
		// Nothing bound either: a resize deletes the buffer and makes it again, the
		// driver handing back the same name, which the bind cache takes for still
		// bound and skips binding, so the new storage would go to nothing
		R_BindVertexArray(vao_none);
		buffers.UnBind(buffertype_vertex);
		buffers.UnBind(buffertype_index);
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
	else if (R_VertexArrayCreated(vao_qwl_model)) {
		return true;
	}
	// a resize makes new GL buffers (another model loaded): the vertex array still
	// holds the old index buffer while the bind cache, by buffer id, takes the new
	// one for bound. So a fresh vertex array, its record of an index buffer
	// cleared, for QWLM_PointAttributes to bind the new one into for real
	if (qwlm_uploaded) {
		R_GenVertexArray(vao_qwl_model);
		R_BindVertexArrayElementBuffer(r_buffer_none);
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

// Whether surface `name` is drawn: a part (part-<slot>-<item>) only if `wear`
// (comma separated) lists its <slot>-<item>; anything else always.
static qbool QWLM_Worn(const char* name, const char* wear)
{
	size_t n;
	if (strncmp(name, "part-", 5)) return true;
	name += 5;
	n = strlen(name);
	while (wear && *wear) {
		const char* end = strchr(wear, ',');
		size_t len = end ? (size_t)(end - wear) : strlen(wear);
		if (len == n && !strncmp(wear, name, n)) return true;
		wear = end ? end + 1 : NULL;
	}
	return false;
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

void QWL_Model3D_Prefetch(const char* path)
{
	qwlm_model_t* m;
	int s;
	if (!R_UseModernOpenGL() || !(m = QWLM_Find(path))) {
		return;
	}
	m->prefetched = true;   // read by the worker still: its textures are asked for as it's joined
	if (QWLM_State(m) == QWLM_READY) {
		for (s = 0; s < m->num_surfaces; ++s) {
			QWLM_SurfaceMaps(m, &m->surfaces[s], false);
		}
	}
}

void QWL_Model3D_Pump(void)
{
	int i;
	for (i = 0; i < qwlm_num_models; ++i) {
		QWLM_Join(&qwlm_models[i]);
	}
}

// A perspective projection's matrix (R_Frustum's), into proj.
static void QWLM_Frustum(float* proj, float left, float right, float bottom, float top, float znear, float zfar)
{
	float saved[16];
	R_PushProjectionMatrix(saved);
	R_IdentityProjectionView();
	R_Frustum(left, right, bottom, top, znear, zfar);
	memcpy(proj, R_ProjectionMatrix(), 16 * sizeof(float));
	R_PopProjectionMatrix(saved);
}

qbool QWL_Model3D_Draw(const char* path, int width, int height, const qwl_model_view_t* view, mpic_t* pic, float* foot)
{
	qwlm_model_t* m = QWLM_Find(path);
	const char* wear = view->pose ? view->pose->wear : NULL;
	float proj[16], turn[16], mv[16], mvp[16], t[16], half_w, half_h, dist, zoom, centre;
	float foot_clip[4], foot_pt[4];
	float rim[4] = { view->light[0], view->light[1], view->light[2], bound(0, view->lit, 1) };
	unsigned int previous;
	int viewport[4], x, y, s;

	if (!R_UseModernOpenGL() || !m || QWLM_State(m) != QWLM_READY || width <= 0 || height <= 0 || !GLM_CompileQWLModelProgram() || !QWLM_Upload()) {
		return false;
	}
	{
		// not until every map of what it wears is in: no grey model, no look popping on
		qbool ready = true;
		for (s = 0; s < m->num_surfaces; ++s) {
			if (!QWLM_SurfaceMaps(m, &m->surfaces[s], true) && QWLM_Worn(m->surfaces[s].name, wear)) ready = false;
		}
		if (!ready) {
			return false;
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
	QWLM_Frustum(proj, -half_w / zoom / 4, half_w / zoom / 4, -half_h / zoom / 4, half_h / zoom / 4, dist / 4, dist * 4);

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
	if (view->mirror) {
		// the reflection: the same camera, the window moved down to start where the
		// foot lands (so the picture continues the model's own), the model mirrored
		// through the floor at its foot (z -> 2 mins - z)
		float fn = half_h / zoom / 4, ftop;
		foot_pt[0] = foot_pt[1] = 0; foot_pt[2] = m->mins[2]; foot_pt[3] = 1;
		R_MultiplyVector(mvp, foot_pt, foot_clip);
		ftop = foot_clip[3] > 0 ? foot_clip[1] / foot_clip[3] : -1;   // the foot, -1..1 down the picture
		QWLM_Frustum(proj, -half_w / zoom / 4, half_w / zoom / 4, (ftop - 2) * fn, ftop * fn, dist / 4, dist * 4);
		R_SetIdentityMatrix(t);
		t[10] = -1; t[14] = 2 * m->mins[2];
		QWLM_Mul(mv, t, mv);
		QWLM_Mul(proj, mv, mvp);
	}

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
		qwlm_surface_t* surf = &m->surfaces[s];
		texture_ref colour = QWLM_TextureRef(surf->tex), normal = QWLM_TextureRef(surf->norm), shine = QWLM_TextureRef(surf->spec), look;
		qbool norm = R_TextureReferenceIsValid(normal), spec = R_TextureReferenceIsValid(shine);
		const char* skin = view->pose && view->pose->skin ? view->pose->skin : "";
		if (!QWLM_Worn(surf->name, wear)) continue;
		if (strcmp(surf->skin, skin)) {
			// a new look asked for: its colour once (a surface without one keeps its own)
			strlcpy(surf->skin, skin, sizeof(surf->skin));
			surf->skin_tex = *skin ? QWLM_Texture(m, surf, skin, false, true) : -1;
		}
		else if (surf->skin_tex >= 0) {
			QWLM_TextureAsk(&qwlm_tex[surf->skin_tex], true);   // still on its way (or not yet queued)
		}
		look = QWLM_TextureRef(surf->skin_tex);   // its own colour until the skin's is in
		if (surf->skin8) {   // an .mdl: its skin as the pose dresses it
			look = QWLM_PlayerSkin(m, surf, view->pose);
			colour = look;
		}
		renderer.TextureUnitBind(0, R_TextureReferenceIsValid(look) ? look : colour);
		renderer.TextureUnitBind(1, norm ? normal : colour);
		renderer.TextureUnitBind(2, spec ? shine : colour);
		R_ProgramUniform1i(r_program_uniform_qwl_model_maps, (norm ? 1 : 0) | (spec ? 2 : 0) | (m->num_bones || surf->skin8 ? 4 : 0));   // 4: a character, lit as a figure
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
		*foot = view->mirror ? 0 : foot_clip[3] > 0 ? (1 - foot_clip[1] / foot_clip[3]) / 2 : 1;   // a reflection starts at it
	}
	return true;
}

#else // classic renderer only: there's no 3D picture, the caller draws its fallback

void QWL_Model3D_Prefetch(const char* path)
{
}

void QWL_Model3D_Pump(void)
{
}

void QWL_Model3D_Start(void)
{
}

void QWL_Model3D_TextureIn(const char* file, texture_ref tex)
{
}

qbool QWL_Model3D_Draw(const char* path, int width, int height, const qwl_model_view_t* view, mpic_t* pic, float* foot)
{
	return false;
}

#endif // RENDERER_OPTION_MODERN_OPENGL
