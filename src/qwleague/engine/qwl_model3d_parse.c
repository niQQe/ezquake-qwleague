/*
QWLeague UI 3D models: the parsers. A model's file, an .md3 or a Quake .mdl,
and a character's .rig, read into a qwlm_model_t (qwl_model3d_internal.h)
with nothing of the renderer's: on a worker (qwl_model3d.c), and on its own
in tools/tests/ (known-answer files and hostile ones). Every offset and count
is checked against the file's length before it's read; every size is worked
out in 64 bits and capped (QWLM_MAX_FLOATS). Memory is malloc's: this runs
on a worker, where the engine's allocators must not end the game.
*/

#include "quakedef.h"
#include "qwl_host.h"
#include "qwl_model3d_internal.h"

// The vertex normals an .mdl's vertices index (r_aliasmodel.c; no header
// declares them): the engine's, or the test harness's.
extern float r_avertexnormals[QWLM_NORMALS][3];

#define MDL_GROUP_MAX  256    // an .mdl group's skins or frames at most
#define MDL_FRAMES_MAX 1024   // an .mdl's frames at most (its header's, and a group's each counted)

// size bytes for m's parse, or NULL with m->error said.
static void *Alloc(qwlm_model_t *m, size_t size)
{
	void *p = malloc(size);
	if (!p) snprintf(m->error, sizeof(m->error), "%s: out of memory", m->path);
	return p;
}

// The file's numbers, little-endian at any offset (a file's offsets needn't be aligned).
static int Int32(const byte *p) { int v; memcpy(&v, p, sizeof(v)); return LittleLong(v); }
static float Float32(const byte *p) { float v; memcpy(&v, p, sizeof(v)); return LittleFloat(v); }
static short Int16(const byte *p) { short v; memcpy(&v, p, sizeof(v)); return LittleShort(v); }

// size bytes at ofs are inside the file (size worked out in 64 bits: a
// crafted count can't wrap it).
static qbool InFile(int len, int ofs, long long size)
{
	return ofs >= 0 && size >= 0 && ofs <= len && size <= len - ofs;
}

// A fixed-width name field of the file (n bytes, NUL-padded, or not) into dst.
static void FieldName(char *dst, size_t dst_size, const byte *field, size_t n)
{
	size_t len = 0;
	while (len < n && len + 1 < dst_size && field[len]) ++len;
	memcpy(dst, field, len);
	dst[len] = 0;
}

// <model>.rig, if there is one (tools/blender/qwl_md3.py writes it): the bones,
// and each vertex's two bones and weights into the model's skin. A rig that
// doesn't match the mesh is left out (the model stands at rest).
void QWLM_ParseRig(qwlm_model_t *m, const byte *data, int len)
{
	int o = 12, b, s, nb;

	nb = len >= 12 ? Int32(data + 8) : 0;
	if (len < 12 || memcmp(data, "QWLR", 4) || Int32(data + 4) != 1 || nb < 1 || nb > QWLM_BONES || !InFile(len, o, 48 * nb + 4)) {
		snprintf(m->error, sizeof(m->error), "%s: its .rig isn't one this client reads", m->path);
		return;
	}
	for (b = 0; b < nb; ++b, o += 48) {
		FieldName(m->bone_name[b], sizeof(m->bone_name[b]), data + o, 32);
		m->bone_parent[b] = bound(-1, Int32(data + o + 32), b - 1);   // parents come first
		m->bone_head[b][0] = Float32(data + o + 36);
		m->bone_head[b][1] = Float32(data + o + 40);
		m->bone_head[b][2] = Float32(data + o + 44);
		if (!isfinite(m->bone_head[b][0]) || !isfinite(m->bone_head[b][1]) || !isfinite(m->bone_head[b][2])) {
			snprintf(m->error, sizeof(m->error), "%s: its .rig has a bone nowhere", m->path);
			return;
		}
	}
	if (Int32(data + o) != m->num_surfaces) {
		snprintf(m->error, sizeof(m->error), "%s: its .rig doesn't match it", m->path);
		return;
	}
	o += 4;
	for (s = 0; s < m->num_surfaces; ++s) {
		const qwlm_surface_t *surf = &m->surfaces[s];
		int nv, i, next = s + 1 < m->num_surfaces ? m->surfaces[s + 1].vert_base : m->num_verts;
		float *skin = m->verts + 2 * m->num_verts + 4 * surf->vert_base;

		if (!InFile(len, o, 4)) {
			snprintf(m->error, sizeof(m->error), "%s: its .rig doesn't match it", m->path);
			return;
		}
		nv = Int32(data + o);
		o += 4;
		if (nv != next - surf->vert_base || !InFile(len, o, 4LL * nv)) {
			snprintf(m->error, sizeof(m->error), "%s: its .rig doesn't match it", m->path);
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

// Parses an .md3 (every frame) into the model's own block and triangles
// (joined to qwl_model3d.c's verts / tri_index after: its ModelJoin), one surface per
// texture. Any thread. A model's block is its texture coordinates (2 floats a vertex), its
// skin (4: two bones, two weights), then each frame's positions and normals (6),
// so a draw blends two frames by pointing two sets of attributes into it.
// One .mdl frame's vertices (trivertx_t: x y z normal, a byte each) into frame
// f of the block, each vertex twice (see ParseMDL).
static void MDLFrame(qwlm_model_t *m, int f, int uv_floats, const byte *tv, int nv, const float *scale, const float *origin)
{
	int i, k, c;
	for (i = 0; i < nv; ++i, tv += 4) {
		const float *n = r_avertexnormals[min(tv[3], QWLM_NORMALS - 1)];
		for (c = 0; c < 2; ++c) {
			float *v = m->verts + uv_floats + (f * 2 * nv + c * nv + i) * QWLM_FRAME_FLOATS;
			for (k = 0; k < 3; ++k) {
				v[k] = tv[k] * scale[k] + origin[k];
				v[3 + k] = n[k];
				m->mins[k] = min(m->mins[k], v[k]);
				m->maxs[k] = max(m->maxs[k], v[k]);
			}
			m->radius = max(m->radius, sqrtf(v[0] * v[0] + v[1] * v[1]));
		}
	}
}

// An .mdl's frames from ofs, counted (a group's each) and checked against
// the file before they're read: how many, -1 when they don't fit it.
static int MDL_Frames(const byte *data, int len, int ofs, int nf, int nv)
{
	int o, f, frames = 0;
	for (o = ofs, f = 0; f < nf; ++f) {
		int n;
		if (!InFile(len, o, 8)) return -1;
		if (!Int32(data + o)) {
			o += 4 + 24 + 4 * nv;
			frames++;
			continue;
		}
		n = Int32(data + o + 4);
		if (n < 1 || n > MDL_GROUP_MAX) return -1;
		o += 4 + 12 + 4 * n + n * (24 + 4 * nv);
		frames += n;
	}
	return o > len || frames > MDL_FRAMES_MAX ? -1 : frames;
}

// An .mdl's nt triangles (tris) into m->index: a back one on the skin's seam
// takes the vertex's second copy (st: the texture coords, nv of them). False:
// no memory for them (m->error says so).
static qbool MDL_Triangles(qwlm_model_t *m, const byte *st, const byte *tris, int nt, int nv)
{
	int i, k;
	m->num_index = 3 * nt;
	if (!(m->index = (unsigned int *)Alloc(m, sizeof(unsigned int) * (size_t)m->num_index))) return false;
	for (i = 0; i < nt; ++i) {
		const byte *tri = tris + 16 * i;
		qbool front = Int32(tri) != 0;
		for (k = 0; k < 3; ++k) {
			int v = bound(0, Int32(tri + 4 + 4 * k), nv - 1);
			m->index[3 * i + k] = (unsigned int)(v + (!front && Int32(st + 12 * v) ? nv : 0));
		}
	}
	return true;
}

// A Quake alias model (.mdl, version 6: modelgen.h): one surface, its first
// skin's palette pixels kept to colour as asked (qwl_model3d.c's PlayerSkin), every frame
// (a group's each). Each vertex is there twice, the second's texture coords
// half the skin over: the back of the triangles on the skin's seam takes it.
static qbool ParseMDL(qwlm_model_t *m, const byte *data, int len)
{
	int w, h, nv, nt, nf, numskins, frames = 0, ofs = 84, o, i, k, f, uv_floats;
	const byte *skin = NULL, *st, *tris;
	float scale[3], origin[3];
	qwlm_surface_t *surf;

	if (len < 84 || Int32(data + 4) != QWLM_MDL_VERSION) goto bad;
	numskins = Int32(data + 48);
	w = Int32(data + 52);
	h = Int32(data + 56);
	nv = Int32(data + 60);
	nt = Int32(data + 64);
	nf = Int32(data + 68);
	if (numskins < 1 || w <= 0 || h <= 0 || w > 1024 || h > 1024) goto bad;   // (the skin's size)
	if (nv <= 0 || nv > 1 << 16 || nt <= 0 || nt > 1 << 17 || nf < 1 || nf > MDL_FRAMES_MAX) goto bad;
	for (k = 0; k < 3; ++k) {
		scale[k] = Float32(data + 8 + 4 * k);
		origin[k] = Float32(data + 20 + 4 * k);
		if (!isfinite(scale[k]) || !isfinite(origin[k])) goto bad;
	}

	// the skins (the first one's kept), then the texture coords and triangles
	for (i = 0; i < numskins; ++i) {
		int n = 1;
		if (!InFile(len, ofs, 8)) goto bad;
		if (Int32(data + ofs)) {   // a group: n of them, their intervals first
			n = Int32(data + ofs + 4);
			if (n < 1 || n > MDL_GROUP_MAX) goto bad;
			ofs += 4 + 4 * n;
		}
		if (!InFile(len, ofs + 4, n * w * h)) goto bad;
		if (!skin) skin = data + ofs + 4;
		ofs += 4 + n * w * h;
	}
	if (!InFile(len, ofs, 12 * nv + 16 * nt)) goto bad;
	st = data + ofs;
	tris = st + 12 * nv;
	ofs += 12 * nv + 16 * nt;

	if ((frames = MDL_Frames(data, len, ofs, nf, nv)) < 0) goto bad;
	if ((2LL + 4 + (long long)frames * QWLM_FRAME_FLOATS) * 2 * nv > QWLM_MAX_FLOATS) {
		snprintf(m->error, sizeof(m->error), "%s: too big a model (%d frames of %d vertices)", m->path, frames, nv);
		return false;
	}

	m->num_verts = 2 * nv;
	m->num_frames = frames;
	uv_floats = (2 + 4) * m->num_verts;   // as an .md3's: texture coords, then the skin (no rig)
	m->num_floats = uv_floats + frames * m->num_verts * QWLM_FRAME_FLOATS;
	if (!(m->verts = (float *)Alloc(m, sizeof(float) * (size_t)m->num_floats))) return false;
	VectorSet(m->mins, 9999, 9999, 9999);
	VectorSet(m->maxs, -9999, -9999, -9999);
	m->radius = 0;
	for (i = 0; i < nv; ++i) {
		const byte *sv = st + 12 * i;
		float s = (float)Int32(sv + 4), t = (Int32(sv + 8) + 0.5f) / h;
		float *uv = m->verts + 2 * i;
		float *rig = m->verts + 2 * m->num_verts + 4 * i;
		uv[0] = (s + 0.5f) / w;
		uv[1] = t;
		uv[2 * nv] = (s + w / 2 + 0.5f) / w;
		uv[2 * nv + 1] = t;
		rig[0] = rig[1] = rig[3] = rig[4 * nv] = rig[4 * nv + 1] = rig[4 * nv + 3] = 0;
		rig[2] = rig[4 * nv + 2] = 1;
	}
	for (o = ofs, f = 0, k = 0; k < nf; ++k) {
		if (!Int32(data + o)) {
			MDLFrame(m, f++, uv_floats, data + o + 4 + 24, nv, scale, origin);
			o += 4 + 24 + 4 * nv;
		}
		else {
			int n = Int32(data + o + 4), j;
			o += 4 + 12 + 4 * n;
			for (j = 0; j < n; ++j, o += 24 + 4 * nv) MDLFrame(m, f++, uv_floats, data + o + 24, nv, scale, origin);
		}
	}

	if (!MDL_Triangles(m, st, tris, nt, nv)) return false;

	surf = &m->surfaces[m->num_surfaces++];
	strlcpy(surf->name, "mdl", sizeof(surf->name));
	COM_StripExtension(m->path, surf->texture, sizeof(surf->texture));
	surf->vert_base = 0;
	surf->idx_first = 0;
	surf->idx_count = m->num_index;
	surf->skin_tex = -1;
	surf->skin_w = w;
	surf->skin_h = h;
	if (!(surf->skin8 = (byte *)Alloc(m, (size_t)w * h))) return false;
	memcpy(surf->skin8, skin, w * h);
	return true;

bad:
	snprintf(m->error, sizeof(m->error), "%s: not an .mdl this can read", m->path);
	return false;
}

// An .md3 as it's read: the file, how many frames, every surface's vertices
// in all and where the per-frame floats start.
typedef struct {
	const byte *data;
	int len, frames, nv, uv_floats;
} md3_t;

// The header: an .md3's identity, 1..256 frames and a surface at least (else
// false, why in m->error). Surfaces past QWLM_SURFACES are said and left.
static qbool MD3_Header(qwlm_model_t *m, const byte *data, int len, md3_t *d)
{
	int num_surfaces;
	memset(d, 0, sizeof(*d));
	if (!data || len < 108 || Int32(data) != QWLM_MD3_IDENT) {
		snprintf(m->error, sizeof(m->error), "can't read %s", m->path);
		return false;
	}
	d->data = data;
	d->len = len;
	d->frames = Int32(data + 76);
	num_surfaces = Int32(data + 84);
	if (d->frames < 1 || d->frames > 256 || num_surfaces < 1) {
		snprintf(m->error, sizeof(m->error), "%s: %d frames and %d surfaces isn't a model this reads", m->path, d->frames, num_surfaces);
		return false;
	}
	if (num_surfaces > QWLM_SURFACES) QWL_TableFull("model surfaces (QWLM_SURFACES)", QWLM_SURFACES);   // the first ones drawn
	return true;
}

// First the surfaces' sizes, to lay the block out: each surface checked
// against the file (every offset and count inside it), named, and placed
// (d->nv: the vertices before it). False, why in m->error, on one that lies.
static qbool MD3_Layout(qwlm_model_t *m, md3_t *d)
{
	int s, ofs_surf = Int32(d->data + 100), num_surfaces = Int32(d->data + 84), len = d->len;
	for (s = 0; s < num_surfaces && s < QWLM_SURFACES; ++s) {
		const byte *surf = d->data + ofs_surf;
		int nverts, ntris, ofs_tris, ofs_shaders, ofs_st, ofs_xyz, ofs_end;
		qwlm_surface_t *out;
		if (!InFile(len, ofs_surf, 108)) {
			snprintf(m->error, sizeof(m->error), "%s: surface %d is past its end", m->path, s);
			return false;
		}
		nverts = Int32(surf + 80);
		ntris = Int32(surf + 84);
		ofs_tris = Int32(surf + 88);
		ofs_shaders = Int32(surf + 92);
		ofs_st = Int32(surf + 96);
		ofs_xyz = Int32(surf + 100);
		ofs_end = Int32(surf + 104);
		if (nverts <= 0 || ntris <= 0 || nverts > 1 << 20 || ntris > 1 << 20 || Int32(surf + 72) != d->frames ||
			!InFile(len - ofs_surf, ofs_tris, 12LL * ntris) || !InFile(len - ofs_surf, ofs_shaders, 68) ||
			!InFile(len - ofs_surf, ofs_st, 8LL * nverts) || !InFile(len - ofs_surf, ofs_xyz, 8LL * nverts * d->frames) ||
			ofs_end <= 0 || ofs_end > len - ofs_surf) {
			snprintf(m->error, sizeof(m->error), "%s: surface %d is malformed", m->path, s);
			return false;
		}
		out = &m->surfaces[m->num_surfaces++];
		FieldName(out->texture, sizeof(out->texture), surf + ofs_shaders, 64);
		FieldName(out->name, sizeof(out->name), surf + 4, 64);
		COM_StripExtension(out->texture, out->texture, sizeof(out->texture));
		out->vert_base = d->nv;
		out->idx_count = 3 * ntris;
		out->skin_tex = -1;
		d->nv += nverts;
		ofs_surf += ofs_end;
	}
	return true;
}

// A surface's texture coords, and its skin with no rig (bone 0, no weight).
static void MD3_Coords(qwlm_model_t *m, const md3_t *d, const qwlm_surface_t *out, const byte *surf)
{
	int nverts = Int32(surf + 80), i;
	const byte *st = surf + Int32(surf + 96);
	float *uv = m->verts + 2 * out->vert_base, *skin = m->verts + 2 * d->nv + 4 * out->vert_base;
	for (i = 0; i < nverts; ++i) {
		uv[2 * i] = Float32(st + 8 * i);
		uv[2 * i + 1] = Float32(st + 8 * i + 4);
		if (!isfinite(uv[2 * i]) || !isfinite(uv[2 * i + 1])) uv[2 * i] = uv[2 * i + 1] = 0;   // (a broken one: the skin's corner)
		skin[4 * i] = skin[4 * i + 1] = 0;
		skin[4 * i + 2] = 1;
		skin[4 * i + 3] = 0;
	}
}

// One frame's vertex (x: its 8 bytes) into v: its position (1/64 units) and
// its normal (two angles packed in a short); the model's bounds grown to it.
static void MD3_Vertex(qwlm_model_t *m, const byte *x, float *v)
{
	unsigned short n = (unsigned short)Int16(x + 6);
	float lat = ((n >> 8) & 255) * (2 * (float)M_PI) / 255, lng = (n & 255) * (2 * (float)M_PI) / 255;
	int k;
	v[0] = Int16(x) / 64.0f;
	v[1] = Int16(x + 2) / 64.0f;
	v[2] = Int16(x + 4) / 64.0f;
	v[3] = cosf(lat) * sinf(lng);
	v[4] = sinf(lat) * sinf(lng);
	v[5] = cosf(lng);
	for (k = 0; k < 3; ++k) {
		m->mins[k] = min(m->mins[k], v[k]);
		m->maxs[k] = max(m->maxs[k], v[k]);
	}
	m->radius = max(m->radius, sqrtf(v[0] * v[0] + v[1] * v[1]));
}

// A surface's vertices in every frame.
static void MD3_Frames(qwlm_model_t *m, const md3_t *d, const qwlm_surface_t *out, const byte *surf)
{
	int nverts = Int32(surf + 80), f, i;
	const byte *xyz = surf + Int32(surf + 100);
	for (f = 0; f < d->frames; ++f) {
		float *v = m->verts + d->uv_floats + (f * d->nv + out->vert_base) * QWLM_FRAME_FLOATS;
		for (i = 0; i < nverts; ++i, v += QWLM_FRAME_FLOATS) MD3_Vertex(m, xyz + 8 * (f * nverts + i), v);
	}
}

// A surface's triangles onto the model's own index (each corner kept inside
// the surface's vertices). False, said in m->error, out of memory.
static qbool MD3_Triangles(qwlm_model_t *m, qwlm_surface_t *out, const byte *surf)
{
	int nverts = Int32(surf + 80), ntris = Int32(surf + 84), t, k;
	const byte *tris = surf + Int32(surf + 88);
	unsigned int *grown = (unsigned int *)realloc(m->index, sizeof(unsigned int) * (size_t)(m->num_index + out->idx_count));
	if (!grown) {
		snprintf(m->error, sizeof(m->error), "%s: out of memory", m->path);
		return false;
	}
	m->index = grown;
	out->idx_first = m->num_index;   // within the model's own, until joined
	for (t = 0; t < ntris; ++t) {
		for (k = 0; k < 3; ++k) m->index[m->num_index++] = (unsigned int)bound(0, Int32(tris + 12 * t + 4 * k), nverts - 1);
	}
	return true;
}

static qbool ParseModel(qwlm_model_t *m, const byte *data, int len)
{
	md3_t d;
	int s, ofs_surf;

	if (data && len >= 4 && Int32(data) == QWLM_MDL_IDENT) {
		return ParseMDL(m, data, len);
	}
	if (!MD3_Header(m, data, len, &d) || !MD3_Layout(m, &d)) return false;
	if ((2LL + 4 + (long long)d.frames * QWLM_FRAME_FLOATS) * d.nv > QWLM_MAX_FLOATS) {
		snprintf(m->error, sizeof(m->error), "%s: too big a model (%d frames of %d vertices)", m->path, d.frames, d.nv);
		return false;
	}

	m->num_verts = d.nv;
	m->num_frames = d.frames;
	d.uv_floats = (2 + 4) * d.nv;   // texture coords, then the skin (bone, bone, weight, weight)
	m->num_floats = d.uv_floats + d.frames * d.nv * QWLM_FRAME_FLOATS;
	if (!(m->verts = (float *)Alloc(m, sizeof(float) * (size_t)m->num_floats))) return false;
	VectorSet(m->mins, 9999, 9999, 9999);
	VectorSet(m->maxs, -9999, -9999, -9999);
	m->radius = 0;

	// then their texture coords, every frame's vertices and the triangles
	ofs_surf = Int32(data + 100);
	for (s = 0; s < m->num_surfaces; ++s) {
		const byte *surf = data + ofs_surf;
		MD3_Coords(m, &d, &m->surfaces[s], surf);
		MD3_Frames(m, &d, &m->surfaces[s], surf);
		if (!MD3_Triangles(m, &m->surfaces[s], surf)) return false;
		ofs_surf += Int32(surf + 104);
	}
	return m->num_surfaces > 0;
}

qbool QWLM_Parse(qwlm_model_t *m, const byte *data, int len)
{
	int s;
	if (ParseModel(m, data, len)) {
		if (isfinite(m->radius) && m->radius > 0) return true;   // (a scale huge enough overflows it: no size either)
		snprintf(m->error, sizeof(m->error), "%s: a model with no size", m->path);   // (no camera can frame it)
	}
	free(m->verts);   // (what a parse that failed part way left)
	free(m->index);
	for (s = 0; s < m->num_surfaces; s++) {   // (an .mdl's skin)
		free(m->surfaces[s].skin8);
		m->surfaces[s].skin8 = NULL;
	}
	m->verts = NULL;
	m->index = NULL;
	m->num_floats = m->num_index = 0;
	return false;
}
