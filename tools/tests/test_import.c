/*
qwl_import_parse.c against what the programs it reads write: a qw://
handler's command line (ezQuake's own, quoted and bare), Steam's
libraryfolders.vdf (its new format and its old), a .desktop file and a
mimeapps.list; then what each must refuse (relative paths, control bytes,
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

// Each text cut at every length: nothing read past the cut (the sanitizers).
static void Truncations(void)
{
	const char *texts[] = { vdf_new, vdf_old, desktop, mimeapps };
	char libs[2][MAX_OSPATH], out[MAX_OSPATH], *copy;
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
	Truncations();
	return QWL_TEST_END();
}
