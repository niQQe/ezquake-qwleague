/*
The import end to end (qwl_import.c with its POSIX half, qwl_import_os.c),
on the long-jobs pool as in the client, against an old install made here:
PICK counts each kind; COPY brings what's picked (the paks always), shares
what may be shared (a link: one file on disk), copies the config (never
shared, and brought as imported.cfg), leaves ours alone, and owes the paks
and packs a reload, held while in a game; a second COPY keeps what's there;
FIND sees an install in a usual place and never the game folder; the browse
lists folders and knows the Quake ones.
*/

#include "quakedef.h"
#include "qwl_import.h"
#include "qwl_pool.h"
#include "qwl_test.h"

#include <sys/stat.h>
#include <unistd.h>
#include <SDL.h>

#define WAIT_MS 10000   // a job's longest here

static char tmp[64], old[MAX_OSPATH], game[MAX_OSPATH];   // (tmp short: its children fit)

// The art the client ships, as qwl_pack.c would answer: everything under gfx/qwl.
qbool QWL_Pack_Has(const char *name);
qbool QWL_Pack_Has(const char *name)
{
	return !strncmp(name, "gfx/qwl/", 8);
}

static void Put(const char *root, const char *rel, const char *text)
{
	char path[MAX_OSPATH * 2], *slash;
	FILE *f;
	snprintf(path, sizeof(path), "%s/%s", root, rel);
	for (slash = path + 1; (slash = strchr(slash, '/')) != NULL; slash++) {
		*slash = '\0';
		mkdir(path, 0755);
		*slash = '/';
	}
	if ((f = fopen(path, "wb"))) {
		fputs(text, f);
		fclose(f);
	}
}

static qbool There(const char *rel, struct stat *st)
{
	char path[MAX_OSPATH * 2];
	snprintf(path, sizeof(path), "%s/%s", game, rel);
	return stat(path, st) == 0;
}

// The status once its state is past `busy` (or the wait's up).
static qwl_import_status_t Await(qwl_import_state_t busy)
{
	qwl_import_status_t st;
	Uint32 until = SDL_GetTicks() + WAIT_MS;
	do {
		SDL_Delay(5);
		QWL_Import_Status(&st);
	} while (st.state == busy && SDL_GetTicks() < until);
	return st;
}

static void PickAndCopy(void)
{
	qbool want[QWL_IMPORT_KINDS] = { false };
	qwl_import_status_t st;
	struct stat a, b;
	char path[MAX_OSPATH * 2];

	CHECK(!QWL_Import_Pick(game));                       // the client's own
	CHECK(!QWL_Import_Pick(tmp));                        // not a Quake
	CHECK(QWL_Import_Pick(old));
	st = Await(QWL_IMPORT_SCANNING);
	CHECK(st.state == QWL_IMPORT_SCANNED);
	CHECK(st.files[QWL_IMPORT_GAME] == 2);
	CHECK(st.files[QWL_IMPORT_SKINS] == 1);
	CHECK(st.files[QWL_IMPORT_HUD] == 1);                // its own crosshair, not our gfx/qwl picture
	CHECK(st.files[QWL_IMPORT_CONFIGS] == 2);
	CHECK(st.files[QWL_IMPORT_MAPS] == 1 && st.bytes[QWL_IMPORT_MAPS] == 7);
	CHECK(st.room != 0);

	want[QWL_IMPORT_SKINS] = want[QWL_IMPORT_CONFIGS] = want[QWL_IMPORT_HUD] = true;   // maps not wanted; the paks come anyway
	CHECK(QWL_Import_Copy(want, false));
	st = Await(QWL_IMPORT_COPYING);
	CHECK(st.state == QWL_IMPORT_DONE);
	CHECK(st.failed == 0);
	CHECK(st.skipped == 1);                              // ours
	CHECK(There("id1/pak1.pak", &a) && There("qw/skins/base.pcx", &a) && There("qw/gfx/crosshairs/x.png", &a));
	CHECK(!There("qw/maps/dm2.bsp", &a) && !There("qw/gfx/qwl/ours.png", &a));
	CHECK(There("ezquake/configs/imported.cfg", &a) && !There("ezquake/configs/config.cfg", &a) && There("ezquake/configs/lan.cfg", &a));
	snprintf(path, sizeof(path), "%s/id1/pak0.pak", old);
	CHECK(stat(path, &b) == 0 && There("id1/pak0.pak", &a) && a.st_ino == b.st_ino);     // shared: one file
	snprintf(path, sizeof(path), "%s/ezquake/configs/config.cfg", old);
	CHECK(stat(path, &b) == 0 && There("ezquake/configs/imported.cfg", &a) && a.st_ino != b.st_ino);   // a config: a copy
	cls.state = ca_active;                               // in a game: the reload waits
	QWL_Import_Frame();
	CHECK(qwl_test_reloads == 0 && !qwl_test_cbuf[0]);
	cls.state = ca_disconnected;                         // ...out of it: once, the video restarted after
	QWL_Import_Frame();
	QWL_Import_Frame();
	CHECK(qwl_test_reloads == 1 && !strcmp(qwl_test_cbuf, "vid_restart\n"));

	CHECK(QWL_Import_Copy(want, false));                 // again: all there
	st = Await(QWL_IMPORT_COPYING);
	CHECK(st.state == QWL_IMPORT_DONE && st.kept == 6 && st.copied == 0 && st.linked == 0);   // 2 paks, a skin, a crosshair, 2 configs
}

static void FindAndList(void)
{
	qwl_import_dir_t dirs[QWL_IMPORT_DIRS];
	qwl_import_status_t st;
	int i, n, quake = -1;
	setenv("HOME", tmp, 1);                              // old is tmp/nquake: a usual place
	QWL_Import_Find();
	st = Await(QWL_IMPORT_FINDING);
	CHECK(st.state == QWL_IMPORT_FOUND);
	for (i = 0; i < st.found_n && strcmp(st.found[i].path, old); i++) {
		CHECK(strcmp(st.found[i].path, game) != 0);      // never the client's own
	}
	CHECK(i < st.found_n);
	CHECK(i < st.found_n && st.found[i].registered && !strcmp(st.found[i].how, "USUAL PLACE"));
	n = QWL_Import_List(tmp, dirs, QWL_IMPORT_DIRS);
	CHECK(n == 2);                                       // game, nquake (by name)
	for (i = 0; i < n; i++) {
		if (!strcmp(dirs[i].name, "nquake")) quake = i;
	}
	CHECK(quake >= 0 && dirs[quake].quake);
}

int main(void)
{
	snprintf(tmp, sizeof(tmp), "/tmp/qwl-import-XXXXXX");
	if (!mkdtemp(tmp) || SDL_Init(0) != 0) return 2;
	snprintf(old, sizeof(old), "%s/nquake", tmp);
	snprintf(game, sizeof(game), "%s/game", tmp);
	mkdir(game, 0755);
	Put(old, "id1/pak0.pak", "PACK0");
	Put(old, "id1/pak1.pak", "PACK1");
	Put(old, "qw/skins/base.pcx", "skin");
	Put(old, "qw/gfx/crosshairs/x.png", "cross");
	Put(old, "qw/gfx/qwl/ours.png", "ours");
	Put(old, "qw/maps/dm2.bsp", "dm2.bsp");
	Put(old, "ezquake/configs/config.cfg", "sensitivity 3\n");
	Put(old, "ezquake/configs/lan.cfg", "name lan\n");
	strlcpy(com_basedir, game, sizeof(com_basedir));
	QWL_Jobs_Start();
	QWL_Import_Init();
	PickAndCopy();
	FindAndList();
	return QWL_TEST_END();
}
