/*
qwl_model3d_parse.c: a known .md3, .mdl and .rig read to the numbers they
hold; then each cut short at every length and given lying counts and
offsets, which it must refuse without reading out of bounds (the sanitizers
watch) and leave nothing allocated.
*/

#include "quakedef.h"
#include "qwl_model3d_internal.h"
#include "qwl_test.h"
#include "model_files.h"

static void Fresh(qwlm_model_t *m, const char *path)
{
	memset(m, 0, sizeof(*m));
	strlcpy(m->path, path, sizeof(m->path));
}

static void Drop(qwlm_model_t *m)
{
	free(m->verts);
	free(m->index);
	free(m->surfaces[0].skin8);
	memset(m, 0, sizeof(*m));
}

static void KnownMd3(void)
{
	static unsigned char b[MD3_LEN], r[RIG_LEN];
	static qwlm_model_t m;
	float *f1;
	Fresh(&m, "models/test.md3");
	CHECK(QWLM_Parse(&m, b, Md3(b)));
	CHECK(m.num_surfaces == 1 && m.num_verts == 3 && m.num_frames == 2);
	CHECK(m.num_index == 3 && m.index[0] == 0 && m.index[1] == 1 && m.index[2] == 2);   // 7 clamped
	CHECK(m.num_floats == (2 + 4) * 3 + 2 * 3 * QWLM_FRAME_FLOATS);
	CHECK_STR(m.surfaces[0].name, "body");
	CHECK_STR(m.surfaces[0].texture, "models/test");
	CHECK(m.verts[0] == 0.25f && m.verts[1] == 0.5f);                  // uv of the first
	f1 = m.verts + (2 + 4) * 3 + 3 * QWLM_FRAME_FLOATS;                 // frame 1's first vertex
	CHECK(f1[0] == 2.0f && f1[1] == -4.0f && f1[2] == 1.0f);
	CHECK(m.mins[0] == 0.0f && m.mins[1] == -4.0f && m.mins[2] == -2.0f);
	CHECK(m.maxs[0] == 4.0f && m.maxs[1] == 6.0f && m.maxs[2] == 1.0f);

	QWLM_ParseRig(&m, r, Rig(r));
	CHECK(m.num_bones == 2);
	CHECK_STR(m.bone_name[1], "head");
	CHECK(m.bone_parent[0] == -1 && m.bone_parent[1] == 0 && m.bone_head[1][2] == 1.5f);
	CHECK(m.verts[2 * 3 + 4 * 2 + 1] == 1.0f);                          // bone 9 clamped to the rig's last
	Drop(&m);
}

static void KnownMdl(void)
{
	static unsigned char b[MDL_LEN];
	static qwlm_model_t m;
	Fresh(&m, "progs/test.mdl");
	CHECK(QWLM_Parse(&m, b, Mdl(b)));
	CHECK(m.num_surfaces == 1 && m.num_verts == 6 && m.num_frames == 1);   // each vertex twice (front, back)
	CHECK(m.num_index == 3);
	CHECK_STR(m.surfaces[0].texture, "progs/test");
	CHECK(m.surfaces[0].skin_w == 4 && m.surfaces[0].skin_h == 2);
	CHECK(m.surfaces[0].skin8 && m.surfaces[0].skin8[7] == 8);
	Drop(&m);
}

// Every length short of the whole: refused, nothing left allocated.
static void Truncated(int (*build)(unsigned char *), const char *path)
{
	static unsigned char b[1024];
	static qwlm_model_t m;
	int len = build(b), n;
	for (n = 0; n < len; n++) {
		unsigned char *cut = (unsigned char *)malloc(n ? n : 1);   // exactly n bytes: the sanitizer sees a read past them
		memcpy(cut, b, n);
		Fresh(&m, path);
		if (QWLM_Parse(&m, cut, n)) Drop(&m);   // (a prefix can still be a smaller model: fine, if read within it)
		else CHECK(m.verts == NULL && m.index == NULL && m.error[0]);
		free(cut);
	}
}

// One field at a time set to a lie: a count or an offset huge, negative or 0.
static void Lies(void)
{
	static const int at[] = { 76, 84, 100, 108 + 72, 108 + 80, 108 + 84, 108 + 88, 108 + 92, 108 + 96, 108 + 100, 108 + 104 };
	static const int32_t lie[] = { 0, -1, 0x7fffffff, (int32_t)0x80000000, 1 << 20, 4096 };
	static unsigned char b[MD3_LEN];
	static qwlm_model_t m;
	int i, j;
	for (i = 0; i < (int)(sizeof(at) / sizeof(at[0])); i++) for (j = 0; j < (int)(sizeof(lie) / sizeof(lie[0])); j++) {
		Md3(b);
		Put32(b + at[i], lie[j]);
		Fresh(&m, "lie.md3");
		if (QWLM_Parse(&m, b, MD3_LEN)) Drop(&m);
		else CHECK(m.verts == NULL && m.index == NULL);
	}
}

int main(void)
{
	KnownMd3();
	KnownMdl();
	Truncated(Md3, "cut.md3");
	Truncated(Mdl, "cut.mdl");
	Lies();
	return QWL_TEST_END();
}
