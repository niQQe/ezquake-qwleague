/*
The import end to end (qwl_import.c with its POSIX half, qwl_import_os.c),
on the long-jobs pool as in the client, against an old install made here:
PICK counts each kind; COPY brings what's picked (the paks always), shares
what may be shared (a link: one file on disk), copies the configs (never
shared; their config.cfg the client's own, there being none, and put on with
the reload; never their autoexec.cfg), leaves ours alone, and owes the paks
and packs a reload, held while in a game; a second COPY meanwhile keeps
what's there, their config.cfg now coming as imported.cfg beside the one
here, and the first's config load still owed;
a frame mid-copy loses nothing owed; FIND sees an install in a usual place and never the game folder; the browse
lists folders and knows the Quake ones. Over another Quake's files, theirs win
when asked to, what would hide them moved out of the way whole. Teamsays kept
in files of their own come too, and run with the config brought; a charset comes
from wherever a Quake keeps one.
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

static SDL_sem      *held, *go_on;   // the copy held mid-way: told so, then let go (QWL_Pack_Has)
static SDL_atomic_t  hold;           // armed: the copy's look at the skin (after the configs) holds it

// The art the client ships, as qwl_pack.c would answer: everything under
// gfx/qwl. Armed, asked about the skin, it holds the copy (the job's thread)
// till the main thread has run a frame.
qbool QWL_Pack_Has(const char *name);
qbool QWL_Pack_Has(const char *name)
{
	if (!strcmp(name, "skins/base.pcx") && SDL_AtomicCAS(&hold, 1, 0)) {
		SDL_SemPost(held);
		SDL_SemWaitTimeout(go_on, WAIT_MS);
	}
	return !strncmp(name, "gfx/qwl/", 8);
}

// The config's load (qwl_config.c's: cfg_load, then its own vid_restart), noted.
qbool QWL_Config_LoadNow(const char *file);
qbool QWL_Config_LoadNow(const char *file)
{
	Cbuf_AddText("load ");
	Cbuf_AddText(file);
	Cbuf_AddText("\n");
	return true;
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
	CHECK(st.files[QWL_IMPORT_CONFIGS] == 2);                // config and lan: not autoexec
	CHECK(st.files[QWL_IMPORT_TEXTURES] == 1);           // a crosshair image
	CHECK(st.files[QWL_IMPORT_MAPS] == 1 && st.bytes[QWL_IMPORT_MAPS] == 7);
	CHECK(st.room != 0);

	want[QWL_IMPORT_SKINS] = want[QWL_IMPORT_CONFIGS] = want[QWL_IMPORT_HUD] = want[QWL_IMPORT_TEXTURES] = true;   // maps not wanted; the paks come anyway
	SDL_AtomicSet(&hold, 1);
	CHECK(QWL_Import_Copy(want, false));
	CHECK(SDL_SemWaitTimeout(held, WAIT_MS) == 0);       // the config in, the copy going on...
	QWL_Import_Frame();                                  // ...a frame meanwhile: nothing owed yet, nothing lost
	CHECK(qwl_test_reloads == 0 && !qwl_test_cbuf[0]);
	SDL_SemPost(go_on);
	st = Await(QWL_IMPORT_COPYING);
	CHECK(st.state == QWL_IMPORT_DONE);
	CHECK(st.failed == 0);
	CHECK(st.skipped == 1);                              // ours
	CHECK(There("id1/pak1.pak", &a) && There("qw/skins/base.pcx", &a) && There("qw/gfx/crosshairs/x.png", &a));
	CHECK(There("qw/crosshairs/c.png", &a));
	CHECK(!There("qw/maps/dm2.bsp", &a) && !There("qw/gfx/qwl/ours.png", &a));
	CHECK(There("ezquake/configs/config.cfg", &a) && !There("ezquake/configs/imported.cfg", &a) && There("ezquake/configs/lan.cfg", &a));
	CHECK(!There("ezquake/configs/autoexec.cfg", &a) && st.config_on);
	snprintf(path, sizeof(path), "%s/id1/pak0.pak", old);
	CHECK(stat(path, &b) == 0 && There("id1/pak0.pak", &a) && a.st_ino == b.st_ino);     // shared: one file
	snprintf(path, sizeof(path), "%s/ezquake/configs/config.cfg", old);
	CHECK(stat(path, &b) == 0 && There("ezquake/configs/config.cfg", &a) && a.st_ino != b.st_ino);   // a config: a copy
	cls.state = ca_active;                               // in a game: the reload waits
	QWL_Import_Frame();
	CHECK(qwl_test_reloads == 0 && !qwl_test_cbuf[0]);

	CHECK(QWL_Import_Copy(want, false));                 // again, the reload still owed: all there
	st = Await(QWL_IMPORT_COPYING);
	CHECK(st.state == QWL_IMPORT_DONE && st.kept == 6 && st.copied == 1 && st.linked == 0);   // 2 paks, a skin, 2 crosshairs, lan
	CHECK(There("ezquake/configs/imported.cfg", &a) && !st.config_on);   // their config beside the one here now

	cls.state = ca_disconnected;                         // ...out of the game: once, the first's config on, its restart after
	QWL_Import_Frame();
	QWL_Import_Frame();
	CHECK(qwl_test_reloads == 1 && !strcmp(qwl_test_cbuf, "load config.cfg\n"));   // the config's restart, not a second
}

// What the file at rel in the game folder says ("" when it isn't there).
static const char *Says(const char *rel)
{
	static char text[256];
	char path[MAX_OSPATH * 2];
	size_t n = 0;
	FILE *f;
	snprintf(path, sizeof(path), "%s/%s", game, rel);
	if ((f = fopen(path, "rb"))) {
		n = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
	}
	text[n] = '\0';
	return text;
}

// Another Quake's files here first, as an earlier import leaves them: theirs
// win only when asked to, and then what would hide them is out of the way,
// whole, under before_import; the packs not before the reload.
static void ImportOverAnother(void)
{
	qbool want[QWL_IMPORT_KINDS] = { false };
	qwl_import_status_t st;
	char aside[MAX_OSPATH];
	struct stat a;

	Put(old, "qw/textures/wad/inv_rlaunch.png", "their icon");
	Put(old, "qw/progs/v_rock2.mdl", "their model");
	Put(old, "qw/same.pk3", "their pack");
	Put(game, "qw/textures/wad/inv_rlaunch.tga", "another's icon");   // (the game takes it before a .png)
	Put(game, "qw/progs/v_rock2.mdl", "another's model");
	Put(game, "qw/models.pk3", "another's pack");
	Put(game, "qw/same.pk3", "another's same");
	Put(game, "qw/locs/dm2.loc", "a loc");
	Put(game, "id1/gpl_maps.pk3", "maps");
	Put(game, "qw/sound/x.wav", "a sound");               // (they have none: no look of theirs to hide)
	want[QWL_IMPORT_TEXTURES] = want[QWL_IMPORT_MODELS] = want[QWL_IMPORT_PACKS] = want[QWL_IMPORT_HUD] = want[QWL_IMPORT_SOUNDS] = true;

	CHECK(QWL_Import_Pick(old));
	st = Await(QWL_IMPORT_SCANNING);
	CHECK(st.state == QWL_IMPORT_SCANNED);
	CHECK(QWL_Import_Copy(want, false));                 // kept, all of it
	st = Await(QWL_IMPORT_COPYING);
	QWL_Import_Frame();
	CHECK(st.state == QWL_IMPORT_DONE && st.aside == 0 && qwl_test_unloads == 0);
	CHECK(!strcmp(Says("qw/progs/v_rock2.mdl"), "another's model") && There("qw/textures/wad/inv_rlaunch.tga", &a) && There("qw/models.pk3", &a));

	CHECK(QWL_Import_Copy(want, true));                  // theirs win
	st = Await(QWL_IMPORT_COPYING);
	CHECK(st.state == QWL_IMPORT_DONE && st.failed == 0 && st.aside == 2);
	snprintf(aside, sizeof(aside), "%s/qw/progs/v_rock2.mdl", st.aside_dir);
	CHECK(!strcmp(Says(aside), "another's model"));
	CHECK(!strcmp(Says("qw/progs/v_rock2.mdl"), "their model") && !strcmp(Says("qw/textures/wad/inv_rlaunch.png"), "their icon"));
	CHECK(!There("qw/textures/wad/inv_rlaunch.tga", &a));
	CHECK(There("qw/models.pk3", &a) && !strcmp(Says("qw/same.pk3"), "another's same"));   // (open till the reload)
	CHECK(QWL_Import_Copy(want, true));                  // again before it: the same packs wait, once each
	QWL_Import_Frame();                                  // (under way or just done: never half of them)
	st = Await(QWL_IMPORT_COPYING);
	CHECK(st.state == QWL_IMPORT_DONE && st.failed == 0);
	QWL_Import_Frame();
	QWL_Import_Status(&st);
	CHECK(qwl_test_unloads == 1 && st.aside == 2 && st.failed == 0);
	CHECK(!There("qw/models.pk3", &a) && !strcmp(Says("qw/same.pk3"), "their pack") && !There("qw/same.pk3.theirs", &a));
	CHECK(There("qw/locs/dm2.loc", &a) && There("id1/gpl_maps.pk3", &a) && There("qw/sound/x.wav", &a));
	snprintf(aside, sizeof(aside), "%s/qw/same.pk3", st.aside_dir);
	CHECK(!strcmp(Says(aside), "another's same"));

	CHECK(QWL_Import_Copy(want, true));                  // again: all theirs already, nothing moves
	st = Await(QWL_IMPORT_COPYING);
	QWL_Import_Frame();
	CHECK(st.state == QWL_IMPORT_DONE && st.aside == 0 && st.failed == 0 && st.copied == 0 && st.linked == 0 && qwl_test_unloads == 1);
}

// Teamsays kept beside the config, as players have them: the files come, and
// the config brought runs what their autoexec.cfg and cl_onload did.
static void Teamsays(void)
{
	qbool want[QWL_IMPORT_KINDS] = { false };
	const char *brought = "sensitivity 3\ncl_onload \"exec klan_tp2.cfg\""
	                      "\n// Run at the start by the Quake this came from (its autoexec.cfg, its cl_onload)\n"
	                      "cfg_save_aliases 1\ncfg_save_binds 1\n"
	                      "exec \"tp_binds.cfg\"\nexec \"klan_tp2.cfg\"\n";
	qwl_import_status_t st;
	struct stat a;

	Put(old, "qw/autoexec.cfg", "exec configs/config.cfg\nexec tp_binds.cfg\nexec round.cfg");
	Put(old, "id1/autoexec.cfg", "exec shadowed.cfg\n");       // (qw's is the one the game finds)
	Put(old, "qw/tp_binds.cfg", "bind c __dead\nexec tp_aliases.cfg");
	Put(old, "qw/tp_aliases.cfg", "alias __dead\n");
	Put(old, "qw/default.cfg", "unbindall\n");
	Put(old, "qw/server.cfg", "hostname x\n");
	Put(old, "qw/config.cfg", "an old one\n");
	Put(old, "qw/round.cfg", "exec round2");                  // (would load the config again, and again)
	Put(old, "ezquake/round2.cfg", "echo x; cfg_load config\n");
	Put(old, "ezquake/klan_tp2.cfg", "alias klan\n");
	Put(old, "ezquake/configs/config.cfg", "sensitivity 3\ncl_onload \"exec klan_tp2.cfg\"");
	// one brought before the import knew of teamsays, theirs to the byte: replaced
	Put(game, "ezquake/configs/imported.cfg", "sensitivity 3\ncl_onload \"exec klan_tp2.cfg\"");
	want[QWL_IMPORT_CONFIGS] = true;

	CHECK(QWL_Import_Pick(old));
	st = Await(QWL_IMPORT_SCANNING);
	CHECK(st.files[QWL_IMPORT_CONFIGS] == 7);                  // config, lan, qw's three, ezquake's two: none that runs itself
	CHECK(QWL_Import_Copy(want, true));
	st = Await(QWL_IMPORT_COPYING);
	QWL_Import_Frame();
	CHECK(st.state == QWL_IMPORT_DONE && st.failed == 0);
	CHECK(!strcmp(Says("qw/tp_binds.cfg"), "bind c __dead\nexec tp_aliases.cfg") && !strcmp(Says("qw/tp_aliases.cfg"), "alias __dead\n"));
	CHECK(There("ezquake/klan_tp2.cfg", &a) && !There("qw/config.cfg", &a));
	CHECK(!There("qw/autoexec.cfg", &a) && !There("id1/autoexec.cfg", &a) && !There("qw/default.cfg", &a) && !There("qw/server.cfg", &a));
	CHECK(!strcmp(Says("ezquake/configs/imported.cfg"), brought));
	CHECK(!strcmp(Says("ezquake/configs/config.cfg"), "sensitivity 3\n"));   // the client's own: as it was

	// again: all of it here already
	CHECK(QWL_Import_Copy(want, true));
	st = Await(QWL_IMPORT_COPYING);
	QWL_Import_Frame();
	CHECK(st.state == QWL_IMPORT_DONE && st.copied == 0 && st.aside == 0 && st.failed == 0);
}

// A charset, wherever a Quake keeps one: a loose picture, a pack of either
// kind, the wad's.
static void Charsets(void)
{
	static const char *const from[] = {
		"qw/textures/charsets/mine.png", "ezquake/textures/charsets/mine-cyr.tga", "id1/textures/charsets/sub/mine.png",
		"qw/pak0.pak", "ezquake/pak0.pak", "qw/fonts.pk3", "qw/gfx.wad", "ezquake/gfx.wad", "id1/gfx.wad", "id1/gfx/conchars-cyr.lmp"
	};
	const int n = sizeof(from) / sizeof(from[0]);
	qbool want[QWL_IMPORT_KINDS] = { false };
	qwl_import_status_t st;
	int i;

	for (i = 0; i < n; i++) Put(old, from[i], from[i]);
	Put(old, "qw/maps.wad", "a mapper's");
	want[QWL_IMPORT_TEXTURES] = want[QWL_IMPORT_HUD] = want[QWL_IMPORT_PACKS] = true;
	CHECK(QWL_Import_Pick(old));
	Await(QWL_IMPORT_SCANNING);
	CHECK(QWL_Import_Copy(want, true));
	st = Await(QWL_IMPORT_COPYING);
	QWL_Import_Frame();
	CHECK(st.state == QWL_IMPORT_DONE && st.failed == 0);
	for (i = 0; i < n; i++) CHECK_STR(Says(from[i]), from[i]);
	CHECK(!Says("qw/maps.wad")[0]);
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
	if (!mkdtemp(tmp) || SDL_Init(0) != 0 || !(held = SDL_CreateSemaphore(0)) || !(go_on = SDL_CreateSemaphore(0))) return 2;
	snprintf(old, sizeof(old), "%s/nquake", tmp);
	snprintf(game, sizeof(game), "%s/game", tmp);
	mkdir(game, 0755);
	Put(old, "id1/pak0.pak", "PACK0");
	Put(old, "id1/pak1.pak", "PACK1");
	Put(old, "qw/skins/base.pcx", "skin");
	Put(old, "qw/gfx/crosshairs/x.png", "cross");
	Put(old, "qw/crosshairs/c.png", "crosshair");
	Put(old, "qw/gfx/qwl/ours.png", "ours");
	Put(old, "qw/maps/dm2.bsp", "dm2.bsp");
	Put(old, "ezquake/configs/config.cfg", "sensitivity 3\n");
	Put(old, "ezquake/configs/lan.cfg", "name lan\n");
	Put(old, "ezquake/configs/autoexec.cfg", "exec lan.cfg\n");
	strlcpy(com_basedir, game, sizeof(com_basedir));
	QWL_Jobs_Start();
	QWL_Import_Init();
	PickAndCopy();
	ImportOverAnother();
	Teamsays();
	Charsets();
	FindAndList();
	return QWL_TEST_END();
}
