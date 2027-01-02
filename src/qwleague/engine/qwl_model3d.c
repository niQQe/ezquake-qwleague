/*
QWLeague UI 3D models: a static .md3 drawn live into a picture for the 2D
layer. What it is and the files a model needs: qwl_model3d.h.

How: the model is read once, every frame of it, by a worker (ModelRead), then
joined on the main thread into one vertex buffer and one index buffer shared
by every model (a model's block: its texture coords, its skin, then each
frame's positions and normals); its textures are kept in one table shared
by every model (textures), loaded by qwl_picload.c; each draw points the attributes at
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
#include "qwl_pack.h"

#include <SDL_mutex.h>
#include <SDL_thread.h>

// The parser's copies of the formats' marks are the engine's.
typedef char qwlm_formats_match[(QWLM_MDL_IDENT == IDPOLYHEADER && QWLM_MDL_VERSION == ALIAS_VERSION
                                 && QWLM_MD3_IDENT == MD3_IDENT && QWLM_NORMALS == NUMVERTEXNORMALS) ? 1 : -1];

#define QWLM_MODELS     80     // loaded at once (SHOOTING's eight weapons, the players; qwl_trophy.c's TROPHY_MAX, 48)
#define QWLM_ATLAS_W    4096   // the offscreen atlas
#define QWLM_ATLAS_H    2048


static qwlm_model_t models[QWLM_MODELS];
static int num_models;
static float *verts;      // every model's block, as uploaded
static int num_floats;
static unsigned int *tri_index;   // every surface's triangles, surface-local
static int num_tri_index;
static qbool uploaded;
static int restart_seen = -1;
static SDL_mutex *jobs_mx;
static SDL_cond *jobs_cv;
static qwlm_model_t *jobs[QWLM_MODELS];   // waiting for the worker
static int num_jobs;
static qbool started;     // QWL_Model3D_Start ran
static qbool worker;      // it started (else models are read on the main thread)
// Model textures, shared (a helmet's maps are the character's part and its
// own preview's): our own .png (qwl_pack.c) are read off the main thread
// (qwl_picload.c), so a model's first draw never stalls on its maps — it's
// drawn once they're in.
#define QWLM_TEXTURES   96     // (ours, and three each for qwl_trophy.c's TROPHY_HELD)
typedef enum { QWLM_TEX_LOADING, QWLM_TEX_IN, QWLM_TEX_NONE } qwlm_tex_state_t;
typedef struct {
	char name[MAX_QPATH];      // its path, no extension
	texture_ref tex;
	qwlm_tex_state_t state;
	int mode;                  // its TEX_*
	qbool soon;                // LOADING: asked for as wanted on screen (else prefetched, or the queue was full)
} qwlm_tex_t;
static qwlm_tex_t textures[QWLM_TEXTURES];
static int num_textures;

// An .mdl's skin as a pose dresses it (which skin, its colours, a tint), made
// when first asked for: a few kept (a teammate and an enemy on one screen, the
// last few looks picked), the least lately drawn making way.
#define QWLM_PLAYER_SKINS 8
typedef struct {
	const qwlm_surface_t *surf;
	char skin[32];
	int top, bottom;
	qbool tint;
	byte rgb[3];
	int mode;
	texture_ref tex;
	double used;
} qwlm_pskin_t;
static qwlm_pskin_t pskins[QWLM_PLAYER_SKINS];

static double atlas_frame = -1; // the atlas is refilled each frame: shelves packed from the bottom
static int shelf_x, shelf_y, shelf_h;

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

// Our own <path> whole (qwl_pack.c; any thread; free it), else NULL (none,
// unread, or no memory).
static byte *ReadModelFile(const char *path, int *len)
{
	size_t n;
	byte *data = QWL_Pack_Read(path, &n);
	if (data && n > INT_MAX) {   // (QWL_PACK_READ_MAX keeps it under: the parser takes an int)
		free(data);
		return NULL;
	}
	if (data) *len = (int)n;
	return data;
}

// The model and its rig, parsed: our own (qwl_pack.c: a worker), else by the
// filesystem's search (the player's paks; the main thread: FS_LoadGameTempFile
// isn't safe off it).
static void ModelRead(qwlm_model_t *m, qbool ours)
{
	char rig_path[MAX_QPATH];
	byte *data, *rig;
	int len = 0;
	qbool ok;

	data = ours ? ReadModelFile(m->path, &len) : FS_LoadGameTempFile(m->path, &len);
	ok = QWLM_Parse(m, data, len);
	if (ours) free(data);   // (a pak's is the filesystem's temp buffer: not ours)
	if (ok) {
		COM_StripExtension(m->path, rig_path, sizeof(rig_path));
		strlcat(rig_path, ".rig", sizeof(rig_path));
		len = 0;
		rig = ours ? ReadModelFile(rig_path, &len) : FS_LoadGameTempFile(rig_path, &len);
		if (rig) QWLM_ParseRig(m, rig, len);
		if (ours) free(rig);
	}
	if (jobs_mx) SDL_LockMutex(jobs_mx);
	m->state = ok ? QWLM_PARSED : QWLM_FAILED;
	if (jobs_mx) SDL_UnlockMutex(jobs_mx);
}

static int ReadWorker(void *unused)
{
	SDL_LockMutex(jobs_mx);
	for (;;) {
		qwlm_model_t *m;
		while (!num_jobs) SDL_CondWait(jobs_cv, jobs_mx);
		m = jobs[0];
		memmove(jobs, jobs + 1, --num_jobs * sizeof(jobs[0]));
		SDL_UnlockMutex(jobs_mx);
		ModelRead(m, true);
		SDL_LockMutex(jobs_mx);
	}
	return 0;
}

void QWL_Model3D_Start(void)
{
	SDL_Thread *t;
	if (started) {
		return;
	}
	started = true;
	if (!(jobs_mx = SDL_CreateMutex()) || !(jobs_cv = SDL_CreateCond())) {
		Com_Printf("qwl models: no worker thread (%s)\n", SDL_GetError());   // read on the main thread then
		return;
	}
	if ((t = SDL_CreateThread(ReadWorker, "QWLeague models", NULL)) != NULL) {
		SDL_DetachThread(t);
		worker = true;
	}
	else Com_Printf("qwl models: no worker thread (%s)\n", SDL_GetError());
}

// Our own model goes to the worker; the player's (or with no worker) is read
// here and now.
static void StartReading(qwlm_model_t *m)
{
	qbool ours = QWL_Pack_Has(m->path);
	QWL_Model3D_Start();
	if (!ours || !worker) {
		ModelRead(m, ours);
		return;
	}
	SDL_LockMutex(jobs_mx);
	jobs[num_jobs++] = m;   // one job a model at most: QWLM_MODELS is room enough
	SDL_CondSignal(jobs_cv);
	SDL_UnlockMutex(jobs_mx);
}

// The surface's texture: its shader name, else that name beside the model. Full
// size and smoothly filtered whatever gl_picmip / gl_texturemode say: those are
// for the world, and a packed atlas shrunk 2^picmip times is noise.
#define QWLM_TEXMODE (TEX_MIPMAP | TEX_NOSCALE | TEX_NO_TEXTUREMODE)

static void TextureFilter(texture_ref tex)
{
	renderer.TextureSetFiltering(tex, texture_minification_linear_mipmap_linear, texture_magnification_linear);
}

// Asks the loader (qwl_picload.c) for a texture on its way: now (a draw
// wants it) ahead of what's prefetched. Not queued (full): asked again on the
// next draw.
static void TextureAsk(qwlm_tex_t *t, qbool now)
{
	char file[MAX_QPATH];
	if (t->state != QWLM_TEX_LOADING || t->soon) return;
	snprintf(file, sizeof(file), "%s.png", t->name);
	if (now) t->soon = QWL_PicLoad_Request(QWL_PIC_FILE, file, t->mode);
	else QWL_PicLoad_Prefetch(QWL_PIC_FILE, file, t->mode);
}

// Its index in textures (-1: no room). Our own .png (qwl_pack.c) is asked of
// the loader (now: wanted on screen, ahead of prefetches); anything else (the
// player's, another format, the old gamma) is loaded here, the usual way.
static int Texture(const qwlm_model_t *m, const qwlm_surface_t *surf, const char *suffix, qbool data, qbool now)
{
	// the normal / shine maps are data: no gamma, no lossy compression
	int mode = QWLM_TEXMODE | (data ? TEX_LUMA | TEX_NOCOMPRESS : 0), i, c;
	const char *slash = strrchr(m->path, '/');
	int dir_len = slash ? (int)(slash - m->path) : 0;
	char path[2][MAX_QPATH];
	qwlm_tex_t *t;
	int slot;

	snprintf(path[0], sizeof(path[0]), "%s%s", surf->texture, suffix);
	snprintf(path[1], sizeof(path[1]), "%.*s%s%s%s", dir_len, m->path, dir_len ? "/" : "", COM_SkipPath(surf->texture), suffix);
	for (c = 0; c < 2; ++c) {
		for (i = 0; i < num_textures; ++i) {
			if (!strcmp(textures[i].name, path[c])) return i;
		}
	}
	for (slot = 0; slot < num_textures && textures[slot].name[0]; ++slot) {}   // one let go (QWL_Model3D_Drop), else a new one
	if (slot >= QWLM_TEXTURES) {
		QWL_TableFull("model textures (QWLM_TEXTURES)", QWLM_TEXTURES);
		return -1;
	}
	num_textures = max(num_textures, slot + 1);
	t = &textures[slot];
	memset(t, 0, sizeof(*t));
	t->state = QWLM_TEX_NONE;
	strlcpy(t->name, path[0], sizeof(t->name));
	t->mode = mode;
	for (c = 0; c < 2; ++c) {
		qbool png = QWL_Pack_Has(va("%s.png", path[c]));
		qbool other = QWL_Pack_Has(va("%s.avif", path[c])) || QWL_Pack_Has(va("%s.jpg", path[c]));   // (a release's; a trophy's)
		if ((png && !R_OldGammaBehaviour()) || (other && !png)) {   // (old gamma: upstream's loader, its gamma; it finds no other)
			strlcpy(t->name, path[c], sizeof(t->name));
			t->state = QWLM_TEX_LOADING;
			TextureAsk(t, now);
			return slot;
		}
	}
	for (c = 0; c < 2 && t->state == QWLM_TEX_NONE; ++c) {
		t->tex = R_LoadTextureImage(path[c], path[c], 0, 0, mode);
		if (R_TextureReferenceIsValid(t->tex)) {
			strlcpy(t->name, path[c], sizeof(t->name));
			t->state = QWLM_TEX_IN;
			TextureFilter(t->tex);
		}
	}
	return slot;
}

// Texture i let go, its slot free. One still loading is dropped as it comes
// in (QWL_Model3D_TextureIn finds no one asking).
static void TextureDrop(int i)
{
	if (i < 0 || i >= QWLM_TEXTURES) return;
	if (R_TextureReferenceIsValid(textures[i].tex)) R_DeleteTexture(&textures[i].tex);
	memset(&textures[i], 0, sizeof(textures[i]));
	textures[i].state = QWLM_TEX_NONE;
}

void QWL_Model3D_TextureIn(const char *file, texture_ref tex)
{
	char name[MAX_QPATH];
	int i;
	COM_StripExtension(file, name, sizeof(name));
	for (i = 0; i < num_textures; ++i) {
		qwlm_tex_t *t = &textures[i];
		if (t->state == QWLM_TEX_LOADING && !strcmp(t->name, name)) {
			t->tex = tex;
			t->state = R_TextureReferenceIsValid(tex) ? QWLM_TEX_IN : QWLM_TEX_NONE;
			if (t->state == QWLM_TEX_IN) TextureFilter(tex);
			return;
		}
	}
	if (R_TextureReferenceIsValid(tex)) R_DeleteTexture(&tex);   // asked for before a vid_restart, or let go since: no one's now
}

// The texture to bind for textures index i (invalid: none).
static texture_ref TextureRef(int i)
{
	static const texture_ref none;
	return i >= 0 && textures[i].state == QWLM_TEX_IN ? textures[i].tex : none;
}

// Shade i (0-15) of player colour c's palette row, as R_TranslatePlayerSkin
// swaps it in: the rows from 8 on run backwards, as their art does. 16 has no
// row of its own (black on the scoreboard): the darkest greys.
static byte ColourShade(int c, int i)
{
	if (c >= 16) return (byte)(i / 4);
	return (byte)(c < 8 ? 16 * c + i : 16 * c + 15 - i);
}

// The skin's pixels, RGBA, *w x *h, as the game finds skins/<name> (skin.c
// Skin_PixelsLoad): a 32-bit picture first, kept as it is; else a classic
// .pcx, else the model's own, their shirt (palette 16-31) and pants (96-111)
// rows swapped for colours top / bottom (R_TranslatePlayerSkin), on the
// model's skin size (a .pcx is 320 x 200, its top left the model's). Q_free it.
static byte *SkinPixels(const qwlm_surface_t *surf, const char *name, int top, int bottom, int *w, int *h)
{
	byte translate[256], *rgba, *pcx = NULL;
	const byte *src;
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
		translate[16 + i] = ColourShade(top, i);
		translate[96 + i] = ColourShade(bottom, i);
	}
	*w = surf->skin_w;
	*h = surf->skin_h;
	rgba = Q_malloc(4 * *w * *h);
	for (y = 0; y < *h; ++y) {
		for (x = 0; x < *w; ++x) {
			const byte *c = host_basepal + 3 * translate[x < sw && y < sh ? src[y * sw + x] : 0];
			byte *out = rgba + 4 * (y * *w + x);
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
static void Tint(byte *rgba, int n, const byte *rgb, int mode)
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
// then kept (pskins).
static texture_ref PlayerSkin(const qwlm_model_t *m, const qwlm_surface_t *surf, const qwl_model_pose_t *pose)
{
	static const byte none[3];
	qwlm_pskin_t *p = &pskins[0];
	const char *name = pose && pose->player_skin && pose->player_skin[0] ? pose->player_skin : "base";
	int top = pose && pose->colours ? bound(0, pose->top, 16) : 1, bottom = pose && pose->colours ? bound(0, pose->bottom, 16) : 6;   // 1 and 6: as it is
	qbool tint = pose && pose->tint;
	const byte *rgb = tint ? pose->tint_rgb : none;
	int mode = tint ? pose->tint_mode : 0, i, w, h;
	byte *rgba;

	for (i = 0; i < QWLM_PLAYER_SKINS; ++i) {
		qwlm_pskin_t *q = &pskins[i];
		if (q->surf == surf && !strcmp(q->skin, name) && q->top == top && q->bottom == bottom && q->tint == tint &&
			!memcmp(q->rgb, rgb, 3) && q->mode == mode && R_TextureReferenceIsValid(q->tex)) {
			q->used = curtime;
			return q->tex;
		}
	}
	for (i = 0; i < QWLM_PLAYER_SKINS && R_TextureReferenceIsValid(p->tex); ++i) {   // an empty slot, else the least lately drawn
		qwlm_pskin_t *q = &pskins[i];
		if (!R_TextureReferenceIsValid(q->tex) || q->used < p->used) p = q;
	}
	if (R_TextureReferenceIsValid(p->tex)) R_DeleteTexture(&p->tex);

	rgba = SkinPixels(surf, name, top, bottom, &w, &h);
	if (tint) Tint(rgba, w * h, rgb, mode);
	p->surf = surf;
	strlcpy(p->skin, name, sizeof(p->skin));
	p->top = top;
	p->bottom = bottom;
	p->tint = tint;
	memcpy(p->rgb, rgb, 3);
	p->mode = mode;
	p->used = curtime;
	p->tex = R_LoadTexture(va("qwl:%s:%d", m->path, (int)(p - pskins)), w, h, rgba, QWLM_TEXMODE, 4);   // its slot's: one texture each
	Q_free(rgba);
	if (R_TextureReferenceIsValid(p->tex)) TextureFilter(p->tex);
	return p->tex;
}

// The surface's maps, asked for (now: by a draw, which also hurries any
// prefetched); true when none is still on its way.
static qbool SurfaceMaps(const qwlm_model_t *m, qwlm_surface_t *surf, qbool now)
{
	if (surf->skin8) {   // an .mdl's: its skin is coloured when drawn (PlayerSkin), it has no maps
		surf->maps = true;
		surf->tex = surf->norm = surf->spec = -1;
		return true;
	}
	if (!surf->maps) {
		surf->maps = true;
		surf->tex = Texture(m, surf, "", false, now);
		surf->norm = Texture(m, surf, "_norm", true, now);
		surf->spec = Texture(m, surf, "_spec", true, now);
	}
	else if (now) {
		if (surf->tex >= 0) TextureAsk(&textures[surf->tex], true);
		if (surf->norm >= 0) TextureAsk(&textures[surf->norm], true);
		if (surf->spec >= 0) TextureAsk(&textures[surf->spec], true);
	}
	return (surf->tex < 0 || textures[surf->tex].state != QWLM_TEX_LOADING) &&
		(surf->norm < 0 || textures[surf->norm].state != QWLM_TEX_LOADING) &&
		(surf->spec < 0 || textures[surf->spec].state != QWLM_TEX_LOADING);
}

static qwlm_state_t ModelState(const qwlm_model_t *m)
{
	qwlm_state_t state;
	if (jobs_mx) SDL_LockMutex(jobs_mx);
	state = m->state;
	if (jobs_mx) SDL_UnlockMutex(jobs_mx);
	return state;
}

// A model the worker is done with, joined to the shared buffers (they're
// uploaded again on the next draw); one prefetched has its textures asked for.
static void ModelJoin(qwlm_model_t *m)
{
	qwlm_state_t state = ModelState(m);
	int s;

	if (state == QWLM_READING || state == QWLM_READY) {
		return;
	}
	if (m->error[0]) {
		Con_Printf("&cf00qwl model&r: %s\n", m->error);
		m->error[0] = 0;
	}
	if (state == QWLM_PARSED) {
		m->vbase = num_floats;
		verts = Q_realloc(verts, sizeof(float) * (num_floats + m->num_floats));
		memcpy(verts + num_floats, m->verts, sizeof(float) * m->num_floats);
		num_floats += m->num_floats;
		for (s = 0; s < m->num_surfaces; ++s) {
			m->surfaces[s].idx_first += num_tri_index;
		}
		tri_index = Q_realloc(tri_index, sizeof(unsigned int) * (num_tri_index + m->num_index));
		memcpy(tri_index + num_tri_index, m->index, sizeof(unsigned int) * m->num_index);
		num_tri_index += m->num_index;
		uploaded = false;
		m->state = QWLM_READY;   // the worker's done with it: the main thread's alone now
		if (m->prefetched) {
			for (s = 0; s < m->num_surfaces; ++s) {
				SurfaceMaps(m, &m->surfaces[s], false);
			}
		}
	}
	free(m->verts);   // (the parser's malloc)
	free(m->index);
	m->verts = NULL;
	m->index = NULL;
	m->num_floats = m->num_index = 0;
}

static qwlm_model_t *ModelFind(const char *path)
{
	qwlm_model_t *m;
	int i;

	if (restart_seen != vid_restart_count) {
		// a vid_restart dropped the buffer, the vertex array and the textures
		restart_seen = vid_restart_count;
		uploaded = false;
		num_textures = 0;
		memset(pskins, 0, sizeof(pskins));
		for (i = 0; i < num_models; ++i) {
			int s;
			if (ModelState(&models[i]) != QWLM_READY) continue;   // a worker may have it: no maps asked yet anyway
			for (s = 0; s < models[i].num_surfaces; ++s) {
				qwlm_surface_t *surf = &models[i].surfaces[s];
				surf->maps = false;
				surf->skin[0] = 0;
				surf->skin_tex = -1;
			}
		}
	}
	for (i = 0; i < num_models; ++i) {
		if (!strcmp(models[i].path, path)) {
			m = &models[i];
			ModelJoin(m);
			return ModelState(m) == QWLM_FAILED ? NULL : m;
		}
	}
	if (num_models >= QWLM_MODELS) {
		QWL_TableFull("models (QWLM_MODELS)", QWLM_MODELS);
		return NULL;
	}
	m = &models[num_models++];
	memset(m, 0, sizeof(*m));
	strlcpy(m->path, path, sizeof(m->path));
	m->state = QWLM_READING;
	StartReading(m);
	ModelJoin(m);
	return ModelState(m) == QWLM_FAILED ? NULL : m;
}

static qbool ModelsUpload(void)
{
	if (!uploaded || !R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data)
	    || !R_BufferReferenceIsValid(r_buffer_qwl_model_index_data)) {
		int vsize = sizeof(float) * num_floats, isize = sizeof(unsigned int) * num_tri_index;
		// no vertex array bound: creating an index buffer binds it into whichever is.
		// Nothing bound either: a resize deletes the buffer and makes it again, the
		// driver handing back the same name, which the bind cache takes for still
		// bound and skips binding, so the new storage would go to nothing
		R_BindVertexArray(vao_none);
		buffers.UnBind(buffertype_vertex);
		buffers.UnBind(buffertype_index);
		if (R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data)) {
			buffers.Resize(r_buffer_qwl_model_vertex_data, vsize, verts);
		}
		else {
			buffers.Create(r_buffer_qwl_model_vertex_data, buffertype_vertex, "qwl-models", vsize, verts, bufferusage_constant_data);
		}
		if (R_BufferReferenceIsValid(r_buffer_qwl_model_index_data)) {
			buffers.Resize(r_buffer_qwl_model_index_data, isize, tri_index);
		}
		else {
			buffers.Create(r_buffer_qwl_model_index_data, buffertype_index,
		               "qwl-models-index", isize, tri_index, bufferusage_constant_data);
		}
		uploaded = R_BufferReferenceIsValid(r_buffer_qwl_model_vertex_data) && R_BufferReferenceIsValid(r_buffer_qwl_model_index_data);
	}
	else if (R_VertexArrayCreated(vao_qwl_model)) {
		return true;
	}
	// a resize makes new GL buffers (another model loaded): the vertex array still
	// holds the old index buffer while the bind cache, by buffer id, takes the new
	// one for bound. So a fresh vertex array, its record of an index buffer
	// cleared, for PointAttributes to bind the new one into for real
	if (uploaded) {
		R_GenVertexArray(vao_qwl_model);
		R_BindVertexArrayElementBuffer(r_buffer_none);
		R_BindVertexArray(vao_none);
	}
	return uploaded && R_VertexArrayCreated(vao_qwl_model);
}

// The vertex array pointed at model m blending frames f0 -> f1: attributes 0 / 1
// its position / normal in f0, 3 / 4 in f1, 2 its texture coords, 5 its skin.
static void PointAttributes(const qwlm_model_t *m, int f0, int f1)
{
	GLsizei stride = sizeof(float) * QWLM_FRAME_FLOATS;
	uintptr_t base = sizeof(float) * m->vbase, skin = base + sizeof(float) * 2 * m->num_verts, frames = base + sizeof(float) * 6 * m->num_verts;
	uintptr_t a = frames + (uintptr_t)f0 * m->num_verts * stride, b = frames + (uintptr_t)f1 * m->num_verts * stride;

	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 0, 3, GL_FLOAT, GL_FALSE, stride, (void *)a, 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 1, 3,
	                                 GL_FLOAT, GL_FALSE, stride, (void *)(a + sizeof(float) * 3), 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 2, 2,
	                                 GL_FLOAT, GL_FALSE, sizeof(float) * 2, (void *)base, 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 3, 3, GL_FLOAT, GL_FALSE, stride, (void *)b, 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 4, 3,
	                                 GL_FLOAT, GL_FALSE, stride, (void *)(b + sizeof(float) * 3), 0);
	GLM_ConfigureVertexAttribPointer(vao_qwl_model, r_buffer_qwl_model_vertex_data, 5, 4,
	                                 GL_FLOAT, GL_FALSE, sizeof(float) * 4, (void *)skin, 0);
	buffers.Bind(r_buffer_qwl_model_index_data);   // bound with the vertex array bound: it keeps it
}

// Whether surface `name` is drawn: a part (part-<slot>-<item>) only if `wear`
// (comma separated) lists its <slot>-<item>; anything else always.
static qbool Worn(const char *name, const char *wear)
{
	size_t n;
	if (strncmp(name, "part-", 5)) return true;
	name += 5;
	n = strlen(name);
	while (wear && *wear) {
		const char *end = strchr(wear, ',');
		size_t len = end ? (size_t)(end - wear) : strlen(wear);
		if (len == n && !strncmp(wear, name, n)) return true;
		wear = end ? end + 1 : NULL;
	}
	return false;
}

// Column-major 4x4: out = a * b
static void MatMul(const float *a, const float *b, float *out)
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

static void Rotation(float *m, float degrees, int axis)
{
	float c = cosf((float)DEG2RAD(degrees)), s = sinf((float)DEG2RAD(degrees));
	int a = (axis + 1) % 3, b = (axis + 2) % 3;
	R_SetIdentityMatrix(m);
	m[a * 4 + a] = c; m[a * 4 + b] = s;
	m[b * 4 + a] = -s; m[b * 4 + b] = c;
}

static void Translation(float *m, float x, float y, float z)
{
	R_SetIdentityMatrix(m);
	m[12] = x; m[13] = y; m[14] = z;
}

// The rig posed: each bone's matrix (column-major, model space), parents
// first: its parent's, then turned about its pivot by the pose (x, then y,
// then z). Returns how many.
static int PoseBones(const qwlm_model_t *m, const qwl_model_pose_t *pose, float *out)
{
	int b, i;
	for (b = 0; b < m->num_bones; ++b) {
		float local[16], r[16], t[16];
		const float *h = m->bone_head[b];
		const float *rot = NULL;
		for (i = 0; pose && i < pose->bone_count; ++i) {
			if (pose->bones[i].bone && !strcmp(pose->bones[i].bone, m->bone_name[b])) rot = pose->bones[i].rot;
		}
		Translation(local, h[0], h[1], h[2]);
		if (rot) {
			Rotation(r, rot[2], 2); MatMul(local, r, local);
			Rotation(r, rot[1], 1); MatMul(local, r, local);
			Rotation(r, rot[0], 0); MatMul(local, r, local);
		}
		Translation(t, -h[0], -h[1], -h[2]);
		MatMul(local, t, local);
		if (m->bone_parent[b] >= 0) MatMul(out + 16 * m->bone_parent[b], local, out + 16 * b);
		else memcpy(out + 16 * b, local, sizeof(local));
	}
	return m->num_bones;
}

// Whether a model other than m draws texture i (Texture shares one by its
// name, across models): it isn't let go then.
static qbool TextureShared(int i, const qwlm_model_t *m)
{
	int k, s;
	if (i < 0) return false;
	for (k = 0; k < num_models; ++k) {
		const qwlm_model_t *o = &models[k];
		if (o == m || ModelState(o) != QWLM_READY) continue;   // (one a worker has asked for none)
		for (s = 0; s < o->num_surfaces; ++s) {
			const qwlm_surface_t *surf = &o->surfaces[s];
			if (surf->skin_tex == i || (surf->maps && (surf->tex == i || surf->norm == i || surf->spec == i))) return true;
		}
	}
	return false;
}

// Texture i of model m let go, unless another model draws it too.
static void TextureDropOf(int i, const qwlm_model_t *m)
{
	if (!TextureShared(i, m)) TextureDrop(i);
}

void QWL_Model3D_Drop(const char *path)
{
	qwlm_model_t *m;
	int i, s;
	if (restart_seen != vid_restart_count) return;   // (they went with the restart: ModelFind clears the table)
	for (i = 0; i < num_models && strcmp(models[i].path, path); ++i) {}
	if (i == num_models || ModelState(&models[i]) != QWLM_READY) return;
	m = &models[i];
	for (s = 0; s < m->num_surfaces; ++s) {
		qwlm_surface_t *surf = &m->surfaces[s];
		if (!surf->maps) continue;
		TextureDropOf(surf->tex, m);
		TextureDropOf(surf->norm, m);
		TextureDropOf(surf->spec, m);
		TextureDropOf(surf->skin_tex, m);
		surf->tex = surf->norm = surf->spec = surf->skin_tex = -1;
		surf->skin[0] = 0;   // (a skin asked for again is loaded again)
		surf->maps = false;
	}
}

void QWL_Model3D_Prefetch(const char *path)
{
	qwlm_model_t *m;
	int s;
	if (!R_UseModernOpenGL() || !(m = ModelFind(path))) {
		return;
	}
	m->prefetched = true;   // read by the worker still: its textures are asked for as it's joined
	if (ModelState(m) == QWLM_READY) {
		for (s = 0; s < m->num_surfaces; ++s) {
			SurfaceMaps(m, &m->surfaces[s], false);
		}
	}
}

void QWL_Model3D_Pump(void)
{
	int i;
	for (i = 0; i < num_models; ++i) {
		ModelJoin(&models[i]);
	}
}

// A perspective projection's matrix (R_Frustum's), into proj.
static void Frustum(float *proj, float left, float right, float bottom, float top, float znear, float zfar)
{
	float saved[16];
	R_PushProjectionMatrix(saved);
	R_IdentityProjectionView();
	R_Frustum(left, right, bottom, top, znear, zfar);
	memcpy(proj, R_ProjectionMatrix(), 16 * sizeof(float));
	R_PopProjectionMatrix(saved);
}

qbool QWL_Model3D_Draw(const char *path, int width, int height, const qwl_model_view_t *view, mpic_t *pic, float *foot)
{
	qwlm_model_t *m = ModelFind(path);
	const char *wear = view->pose ? view->pose->wear : NULL;
	float proj[16], turn[16], mv[16], mvp[16], t[16], half_w, half_h, dist, zoom, centre;
	float foot_clip[4], foot_pt[4];
	float rim[4] = { view->light[0], view->light[1], view->light[2], bound(0, view->lit, 1) };
	unsigned int previous;
	int viewport[4], x, y, s;

	if (!R_UseModernOpenGL() || !m || ModelState(m) != QWLM_READY
	    || width <= 0 || height <= 0 || !GLM_CompileQWLModelProgram() || !ModelsUpload()) {
		return false;
	}
	{
		// not until every map of what it wears is in: no grey model, no look popping on
		qbool ready = true;
		for (s = 0; s < m->num_surfaces; ++s) {
			if (!SurfaceMaps(m, &m->surfaces[s], true) && Worn(m->surfaces[s].name, wear)) ready = false;
		}
		if (!ready) {
			return false;
		}
	}

	// room in this frame's atlas
	if (atlas_frame != curtime) {
		atlas_frame = curtime;
		shelf_x = shelf_y = shelf_h = 0;
	}
	{
		// on the current shelf, or a new one under it: wherever it shrinks least
		// (the atlas may be nearly full; smaller beats not drawn)
		float here = min(1.0f, min((QWLM_ATLAS_W - shelf_x) / (float)width, (QWLM_ATLAS_H - shelf_y) / (float)height));
		float below = min(1.0f, min((float)QWLM_ATLAS_W / width, (QWLM_ATLAS_H - shelf_y - shelf_h) / (float)height));
		if (below > here) {
			shelf_x = 0;
			shelf_y += shelf_h;
			shelf_h = 0;
			here = below;
		}
		if (here * height < 16 || here * width < 16) {
			return false;
		}
		width = (int)(width * here);
		height = (int)(height * here);
	}
	x = shelf_x;
	y = shelf_y;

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
	shelf_x += width;
	shelf_h = max(shelf_h, height);

	// the camera: at zoom 1 the model, turned any way, fits the picture with a margin
	zoom = max(0.05f, view->zoom);
	centre = (m->mins[2] + m->maxs[2]) / 2;
	half_h = max((m->maxs[2] - m->mins[2]) / 2, m->radius * height / (float)width) * 1.08f;
	half_w = half_h * width / (float)height;
	dist = 4 * max(half_h, m->radius);
	Frustum(proj, -half_w / zoom / 4, half_w / zoom / 4, -half_h / zoom / 4, half_h / zoom / 4, dist / 4, dist * 4);

	// turn = pitch * (quake z-up -> gl y-up) * yaw; mv = back off * turn * centre the model
	Rotation(turn, view->pitch, 0);
	Rotation(t, -90, 0);
	MatMul(turn, t, turn);
	Rotation(t, view->yaw, 2);
	MatMul(turn, t, turn);
	Translation(t, 0, 0, -dist);
	MatMul(t, turn, mv);
	Translation(t, 0, 0, -centre);
	MatMul(mv, t, mv);
	MatMul(proj, mv, mvp);
	if (view->mirror) {
		// the reflection: the same camera, the window moved down to start where the
		// foot lands (so the picture continues the model's own), the model mirrored
		// through the floor at its foot (z -> 2 mins - z)
		float fn = half_h / zoom / 4, ftop;
		foot_pt[0] = foot_pt[1] = 0; foot_pt[2] = m->mins[2]; foot_pt[3] = 1;
		R_MultiplyVector(mvp, foot_pt, foot_clip);
		ftop = foot_clip[3] > 0 ? foot_clip[1] / foot_clip[3] : -1;   // the foot, -1..1 down the picture
		Frustum(proj, -half_w / zoom / 4, half_w / zoom / 4, (ftop - 2) * fn, ftop * fn, dist / 4, dist * 4);
		R_SetIdentityMatrix(t);
		t[10] = -1; t[14] = 2 * m->mins[2];
		MatMul(mv, t, mv);
		MatMul(proj, mv, mvp);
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
		const qwl_model_pose_t *pose = view->pose;
		float fr = m->num_frames > 1 && pose ? (float)fmod(max(0.0f, pose->frame), (float)m->num_frames) : 0;
		int f0 = (int)fr, nb = pose && m->num_bones ? PoseBones(m, pose, bones) : 0;
		PointAttributes(m, f0, (f0 + 1) % m->num_frames);
		R_ProgramUniform1f(r_program_uniform_qwl_model_lerp, fr - f0);
		R_ProgramUniform1i(r_program_uniform_qwl_model_skinned, nb > 0);
		if (nb > 0) R_ProgramUniformMatrix4fv(r_program_uniform_qwl_model_bones, bones);
	}
	for (s = 0; s < m->num_surfaces; ++s) {
		qwlm_surface_t *surf = &m->surfaces[s];
		texture_ref colour = TextureRef(surf->tex), normal = TextureRef(surf->norm), shine = TextureRef(surf->spec), look;
		qbool norm = R_TextureReferenceIsValid(normal), spec = R_TextureReferenceIsValid(shine);
		const char *skin = view->pose && view->pose->skin ? view->pose->skin : "";
		if (!Worn(surf->name, wear)) continue;
		if (strcmp(surf->skin, skin)) {
			// a new look asked for: its colour once (a surface without one keeps its own)
			strlcpy(surf->skin, skin, sizeof(surf->skin));
			surf->skin_tex = *skin ? Texture(m, surf, skin, false, true) : -1;
		}
		else if (surf->skin_tex >= 0) {
			TextureAsk(&textures[surf->skin_tex], true);   // still on its way (or not yet queued)
		}
		look = TextureRef(surf->skin_tex);   // its own colour until the skin's is in
		if (surf->skin8) {   // an .mdl: its skin as the pose dresses it
			look = PlayerSkin(m, surf, view->pose);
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

void QWL_Model3D_Prefetch(const char *path)
{
}

void QWL_Model3D_Drop(const char *path)
{
}

void QWL_Model3D_Pump(void)
{
}

void QWL_Model3D_Start(void)
{
}

void QWL_Model3D_TextureIn(const char *file, texture_ref tex)
{
}

qbool QWL_Model3D_Draw(const char *path, int width, int height, const qwl_model_view_t *view, mpic_t *pic, float *foot)
{
	return false;
}

#endif // RENDERER_OPTION_MODERN_OPENGL
