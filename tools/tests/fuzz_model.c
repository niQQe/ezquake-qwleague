/*
Fuzz target: a model file. The bytes as an .md3 or .mdl (QWLM_Parse picks
by the header), and, when they parse, as a .rig for the model they made, and
as a .rig for the known .md3 (model_files.h).
*/

#include "quakedef.h"
#include "qwl_model3d_internal.h"
#include "qwl_test.h"
#include "model_files.h"

static void Drop(qwlm_model_t *m)
{
	int s;
	free(m->verts);
	free(m->index);
	for (s = 0; s < m->num_surfaces; s++) free(m->surfaces[s].skin8);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static qwlm_model_t m;
	static unsigned char md3[MD3_LEN];
	int len = size > (1 << 20) ? 1 << 20 : (int)size;
	memset(&m, 0, sizeof(m));
	strlcpy(m.path, "fuzz.md3", sizeof(m.path));
	if (QWLM_Parse(&m, data, len)) {
		QWLM_ParseRig(&m, data, len);
		Drop(&m);
	}
	memset(&m, 0, sizeof(m));
	if (QWLM_Parse(&m, md3, Md3(md3))) {
		QWLM_ParseRig(&m, data, len);
		Drop(&m);
	}
	return 0;
}
