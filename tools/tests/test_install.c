/*
qwl_install.c's POSIX side: the game folder from $XDG_DATA_HOME, else
$HOME/.local/share, made owner-only with the folders above it; what it
refuses from the environment (relative, "..", control bytes); the home in
the game folder; the install (this test's own folder) and its Quake; a
temporary file (written, sought in, read back, closed).
*/

#include "quakedef.h"
#include "qwl_install.h"
#include "qwl_test.h"

#include <sys/stat.h>
#include <unistd.h>

static char tmp[MAX_OSPATH];

static qbool IsDirOwnerOnly(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 0777) == 0700;
}

static void DataDir(void)
{
	char dir[MAX_OSPATH], want[MAX_OSPATH * 2];
	snprintf(want, sizeof(want), "%s/xdg/deep", tmp);
	setenv("XDG_DATA_HOME", want, 1);
	setenv("HOME", tmp, 1);
	CHECK(QWL_Install_DataDir(dir, sizeof(dir)));
	snprintf(want, sizeof(want), "%s/xdg/deep/qwleague", tmp);
	CHECK_STR(dir, want);
	CHECK(IsDirOwnerOnly(want));                         // made, the folders above it too
	CHECK(QWL_Install_DataDir(dir, sizeof(dir)));        // ...and found again
	setenv("XDG_DATA_HOME", "relative/path", 1);         // not absolute: $HOME's
	CHECK(QWL_Install_DataDir(dir, sizeof(dir)));
	snprintf(want, sizeof(want), "%s/.local/share/qwleague", tmp);
	CHECK_STR(dir, want);
	setenv("XDG_DATA_HOME", "/a/../b", 1);               // "..": $HOME's
	CHECK(QWL_Install_DataDir(dir, sizeof(dir)));
	CHECK_STR(dir, want);
	unsetenv("XDG_DATA_HOME");
	setenv("HOME", "/tmp/..", 1);
	CHECK(!QWL_Install_DataDir(dir, sizeof(dir)) && !dir[0]);
	setenv("HOME", "/tmp/a\nb", 1);
	CHECK(!QWL_Install_DataDir(dir, sizeof(dir)) && !dir[0]);
	unsetenv("HOME");
	CHECK(!QWL_Install_DataDir(dir, sizeof(dir)) && !dir[0]);
	setenv("HOME", tmp, 1);
	CHECK(!QWL_Install_DataDir(dir, 8) && !dir[0]);      // won't fit
}

static void InstallAndHome(void)
{
	char install[MAX_OSPATH], self[MAX_OSPATH], want[MAX_OSPATH * 2];
	ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
	CHECK(n > 0);
	self[n > 0 ? n : 0] = '\0';
	*strrchr(self, '/') = '\0';
	CHECK(QWL_Install_Dir(install, sizeof(install)));
	CHECK_STR(install, self);                            // this test's folder, no slash at the end
	CHECK(!QWL_Install_Dir(install, 4) && !install[0]);
	strlcpy(com_basedir, "/games/qwl", sizeof(com_basedir));
	CHECK_STR(QWL_Install_Home(), "/games/qwl/home");
	snprintf(want, sizeof(want), "%s/id1", self);
	CHECK(QWL_Install_ShippedQuake() != NULL);
	CHECK_STR(QWL_Install_ShippedQuake(), want);
	strlcpy(com_basedir, self, sizeof(com_basedir));     // the install is the game folder: its id1 is both
	CHECK(QWL_Install_ShippedQuake() == NULL);
}

static void TempFile(void)
{
	static const char text[] = "a temporary file";
	char back[sizeof(text)] = { 0 };
	FILE *f = QWL_Install_TempFile();
	CHECK(f != NULL);
	if (!f) return;
	CHECK(fwrite(text, 1, sizeof(text), f) == sizeof(text));   // empty when made, "w+b": written...
	CHECK(fseek(f, 2, SEEK_SET) == 0);                        // ...sought in...
	CHECK(fread(back, 1, sizeof(text) - 2, f) == sizeof(text) - 2);   // ...and read back
	CHECK_STR(back, text + 2);
	CHECK(fclose(f) == 0);
}

int main(void)
{
	snprintf(tmp, sizeof(tmp), "/tmp/qwl-install-XXXXXX");
	if (!mkdtemp(tmp)) return 2;
	DataDir();
	InstallAndHome();
	TempFile();
	return QWL_TEST_END();
}
