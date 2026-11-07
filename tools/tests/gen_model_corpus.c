/*
Writes the known model files (model_files.h) into the folder given, as
fuzz_model's seed corpus: test.md3, test.mdl, test.rig.
*/

#include <stdio.h>
#include "model_files.h"

static int Save(const char *dir, const char *name, int (*build)(unsigned char *))
{
	static unsigned char b[1024];
	char path[512];
	int n = build(b);
	FILE *f;
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (!(f = fopen(path, "wb"))) return 1;
	if (fwrite(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 1; }
	return fclose(f) != 0;
}

int main(int argc, char **argv)
{
	if (argc != 2) return 2;
	return Save(argv[1], "test.md3", Md3) | Save(argv[1], "test.mdl", Mdl) | Save(argv[1], "test.rig", Rig);
}
