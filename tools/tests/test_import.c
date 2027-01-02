/*
qwl_import_parse.c against what the programs it reads write: a qw://
handler's command line (ezQuake's own, quoted and bare), Steam's
libraryfolders.vdf (its new format and its old), a .desktop file and a
mimeapps.list; the configs an old Quake's autoexec.cfg and cl_onload run;
then what each must refuse (relative paths, control bytes,
never-closed quotes, names outside their allowlist), and every truncation of
each under the sanitizers.
*/

#include "quakedef.h"
#include "qwl_import_internal.h"
#include "qwl_test.h"

static const char vdf_new[] =
	"\"libraryfolders\"\r\n{\r\n"
	"\t\"0\"\r\n\t{\r\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\r\n\t\t\"label\"\t\t\"\"\r\n"
	"\t\t\"apps\"\r\n\t\t{\r\n\t\t\t\"2310\"\t\t\"123\"\r\n\t\t}\r\n\t}\r\n"
	"\t\"1\"\r\n\t{\r\n\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\r\n\t}\r\n}\r\n";
static const char vdf_old[] =
	"\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1700000000\"\n\t\"1\"\t\t\"E:\\\\Games\\\\Steam\"\n}\n";
static const char desktop[] =
	"[Desktop Action Other]\nExec=/wrong/one\n"
	"[Desktop Entry]\nName=ezQuake\nType=Application\nExec=/opt/ezquake/ezquake-linux-x86_64 +qwurl %u\nMimeType=x-scheme-handler/qw;\n";
static const char mimeapps[] =
	"[Added Associations]\nx-scheme-handler/qw=other.desktop;\n"
	"[Default Applications]\ntext/html=firefox.desktop\nx-scheme-handler/qw=ezquake.desktop;qwlauncher.desktop;\n";

static qbool Program(const char *cmd, const char *want)
{
	char out[MAX_OSPATH];
	qbool ok = QWLI_CommandProgram(cmd, strlen(cmd), out, sizeof(out));
	return want ? ok && !strcmp(out, want) : !ok && !out[0];
}

static void Commands(void)
{
	CHECK(Program("\"C:\\nQuake\\ezquake.exe\" +qwurl \"%1\"", "C:\\nQuake\\ezquake.exe"));
	CHECK(Program("  C:/Quake/ezquake-gl.exe %1", "C:/Quake/ezquake-gl.exe"));
	CHECK(Program("/usr/bin/ezquake +qwurl %u", "/usr/bin/ezquake"));
	CHECK(Program("ezquake +qwurl %u", NULL));             // not absolute
	CHECK(Program("\"C:\\nQuake\\ezquake.exe +qwurl", NULL));   // never closed
	CHECK(Program("\"\"", NULL));
	CHECK(Program("", NULL));
	CHECK(Program("/a\x01" "b", NULL));
	CHECK(Program("C:nQuake\\ezquake.exe", NULL));
}

static void Steam(void)
{
	char libs[4][MAX_OSPATH];
	CHECK(QWLI_SteamLibraries(vdf_new, sizeof(vdf_new) - 1, libs, 4) == 2);
	CHECK_STR(libs[0], "C:\\Program Files (x86)\\Steam");
	CHECK_STR(libs[1], "D:\\SteamLibrary");
	CHECK(QWLI_SteamLibraries(vdf_new, sizeof(vdf_new) - 1, libs, 1) == 2);   // counted past max
	CHECK(QWLI_SteamLibraries(vdf_old, sizeof(vdf_old) - 1, libs, 4) == 1);
	CHECK_STR(libs[0], "E:\\Games\\Steam");
	CHECK(QWLI_SteamLibraries("\"path\" \"relative\\\\x\"\n", 20, libs, 4) == 0);
	CHECK(QWLI_SteamLibraries("\"path\" \"/never closed\n", 22, libs, 4) == 0);
}

static void Desktop(void)
{
	char out[MAX_OSPATH];
	CHECK(QWLI_DesktopProgram(desktop, sizeof(desktop) - 1, out, sizeof(out)));
	CHECK_STR(out, "/opt/ezquake/ezquake-linux-x86_64");
	CHECK(!QWLI_DesktopProgram("[Desktop Entry]\nName=x\n", 23, out, sizeof(out)) && !out[0]);
	CHECK(!QWLI_DesktopProgram("Exec=/no/section\n", 17, out, sizeof(out)));
	CHECK(QWLI_QwHandler(mimeapps, sizeof(mimeapps) - 1, out, sizeof(out)));
	CHECK_STR(out, "ezquake.desktop");                       // the default's, its first
	CHECK(!QWLI_QwHandler("[Default Applications]\nx-scheme-handler/qw=../evil.desktop\n", 60, out, sizeof(out)));
	CHECK(!QWLI_QwHandler("[Default Applications]\nx-scheme-handler/qw=ezquake.sh\n", 55, out, sizeof(out)));
	CHECK(!QWLI_QwHandler(mimeapps, sizeof(mimeapps) - 1, out, 8) && !out[0]);   // won't fit
}

static const char autoexec[] =
	"// exec commented.cfg\r\n"
	"exec configs/config.cfg\t\t// From ezquake/configs/\r\n"
	"if $_nquake_first_startup == 1 \"exec nquake_default.cfg\"\r\n"
	"alias later \"exec alias.cfg\"; bind f1 \"exec bind.cfg\"\r\n"
	"exec tp_binds.cfg\r\n"
	"  EXEC \"my tp.cfg\" ; clear;exec configs/servers // exec no.cfg\n"
	"exec ../out.cfg; exec /abs.cfg; exec C:/x.cfg; exec log.txt; exec a$b.cfg; exec autoexec; exec default.cfg\n"
	"exec last";

static void Execs(void)
{
	static const char onload[] = "cl_onload \"exec old.cfg\"\nsensitivity 3\ncl_onload   \"console; clear; exec klan_tp2.cfg\"\nexec own.cfg\n";
	char files[4][MAX_QPATH];
	CHECK(QWLI_ScriptExecs(autoexec, sizeof(autoexec) - 1, files, 4) == 4);
	CHECK_STR(files[0], "tp_binds.cfg");
	CHECK_STR(files[1], "my tp.cfg");
	CHECK_STR(files[2], "configs/servers.cfg");
	CHECK_STR(files[3], "last.cfg");
	CHECK(QWLI_ScriptExecs(autoexec, sizeof(autoexec) - 1, files, 1) == 4);   // counted past max
	CHECK(QWLI_OnloadExecs(onload, sizeof(onload) - 1, files, 4) == 1);       // the last one's, and only its
	CHECK_STR(files[0], "klan_tp2.cfg");
	CHECK(QWLI_OnloadExecs("cl_onload \"menu\"\n", 17, files, 4) == 0);
	CHECK(QWLI_ScriptExecs("exec", 4, files, 4) == 0);
	CHECK(QWLI_ScriptStartsOver(autoexec, sizeof(autoexec) - 1));
	CHECK(QWLI_ScriptStartsOver("clear; CFG_LOAD", 15) && QWLI_ScriptStartsOver("exec \"configs/config\"", 21));
	CHECK(!QWLI_ScriptStartsOver("bind f1 \"cfg_load x\"\nexec configs.cfg // cfg_load\n", 47));   // (a key's; another name; said)
	CHECK(QWLI_ScriptExecs("exec .cfg", 9, files, 4) == 0);
	CHECK(QWLI_ScriptExecs("exec \"\"\nexec .cfg/\n", 19, files, 4) == 0);
}

// Each text cut at every length: nothing read past the cut (the sanitizers).
static void Truncations(void)
{
	const char *texts[] = { vdf_new, vdf_old, desktop, mimeapps, autoexec };
	char libs[2][MAX_OSPATH], files[2][MAX_QPATH], out[MAX_OSPATH], *copy;
	size_t t, n, len;
	for (t = 0; t < sizeof(texts) / sizeof(texts[0]); t++) {
		len = strlen(texts[t]);
		for (n = 0; n <= len; n++) {
			copy = (char *)malloc(n ? n : 1);   // (exactly n: a read past it trips the sanitizer)
			memcpy(copy, texts[t], n);
			QWLI_SteamLibraries(copy, n, libs, 2);
			QWLI_DesktopProgram(copy, n, out, sizeof(out));
			QWLI_QwHandler(copy, n, out, sizeof(out));
			QWLI_CommandProgram(copy, n, out, sizeof(out));
			QWLI_ScriptExecs(copy, n, files, 2);
			QWLI_OnloadExecs(copy, n, files, 2);
			QWLI_ScriptStartsOver(copy, n);
			free(copy);
		}
	}
	CHECK(true);
}

int main(void)
{
	Commands();
	Steam();
	Desktop();
	Execs();
	Truncations();
	return QWL_TEST_END();
}
