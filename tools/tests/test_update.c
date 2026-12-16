/*
qwl_update_parse.c against what the API sends: a real manifest and the
index an install keeps (fixtures/update, captured from the API), read as
they are; then every rule the API itself holds a release to, broken one at a
time (paths that could leave the game folder, hashes, sizes, versions,
files_base not https, a path twice, too many files), each refused; every
truncation of the manifest under the sanitizers; and which files an update
needs (QWLU_Changed).

	test_update <fixtures/update>
*/

#include "quakedef.h"
#include "qwl_update_internal.h"
#include "qwl_test.h"

static qwlu_release_t r1, r2;

static char *Load(const char *dir, const char *name, size_t *len)
{
	char path[512];
	char *text;
	FILE *f;
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (!(f = fopen(path, "rb"))) return NULL;
	text = (char *)malloc(1 << 20);
	*len = fread(text, 1, 1 << 20, f);
	fclose(f);
	return text;
}

static qbool Parses(const char *json)
{
	char err[64];
	return QWLU_Parse(json, strlen(json), &r1, err, sizeof(err));
}

// A one-file release with field `field` as `value` (JSON), the rest good.
static qbool With(const char *field, const char *value)
{
	char json[1024];
	const char *base = !strcmp(field, "files_base") ? value : "\"https://dl.example/files\"";
	const char *version = !strcmp(field, "version") ? value : "\"2026.11.24-abc\"";
	const char *path = !strcmp(field, "path") ? value : "\"qwleague/qwl-ui.pk3\"";
	const char *sha = !strcmp(field, "sha256") ? value : "\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"";
	const char *size = !strcmp(field, "size") ? value : "1024";
	snprintf(json, sizeof(json), "{\"platform\":\"win64\",\"version\":%s,\"files_base\":%s,\"files\":[{\"path\":%s,\"sha256\":%s,\"size\":%s}]}",
	         version, base, path, sha, size);
	return Parses(json);
}

static void Real(const char *dir)
{
	char err[64];
	size_t len, n;
	char *text = Load(dir, "manifest.json", &len), *cut;
	CHECK(text != NULL);
	if (!text) return;
	CHECK(QWLU_Parse(text, len, &r1, err, sizeof(err)));
	CHECK_STR(r1.platform, "win64");
	CHECK_STR(r1.files_base, "https://dl.qwleague.com/files");
	CHECK(r1.n == 8);
	CHECK_STR(r1.files[1].path, "ezquake-qwleague.exe");
	for (n = 0; n < len; n++) {   // cut at every length: refused, nothing read past the cut
		cut = (char *)malloc(n ? n : 1);
		memcpy(cut, text, n);
		CHECK(!QWLU_Parse(cut, n, &r2, err, sizeof(err)) || n + 1 >= len);
		free(cut);
	}
	free(text);
	text = Load(dir, "index.json", &len);
	CHECK(text && QWLU_Parse(text, len, &r2, err, sizeof(err)) && !r2.files_base[0]);   // an install's index: no files_base
	free(text);
}

static void Rules(void)
{
	static const char *const bad_paths[] = {
		"\"../evil.exe\"", "\"a/../b\"", "\"/abs\"", "\"C:/x\"", "\"a\\\\b\"", "\".hidden\"", "\"a/.x\"", "\"a//b\"", "\"\"",
		"\"a b\"", "\"a/b/c/d/e/f/g/h/i\"", "1", "null",
	};
	size_t i;
	CHECK(With("path", "\"qwleague/qwl-ui.pk3\""));
	for (i = 0; i < sizeof(bad_paths) / sizeof(bad_paths[0]); i++) CHECK(!With("path", bad_paths[i]));
	CHECK(!With("sha256", "\"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\""));   // upper case
	CHECK(!With("sha256", "\"aaaa\""));
	CHECK(!With("size", "-1"));
	CHECK(!With("size", "8589934593"));
	CHECK(!With("size", "2147483649"));   // past the client's download cap (the API's limit too)
	CHECK(With("size", "2147483648"));
	CHECK(!With("size", "1.5"));
	CHECK(!With("size", "\"1\""));
	CHECK(!With("version", "\"../1\""));
	CHECK(!With("version", "\"\""));
	CHECK(!With("files_base", "\"http://dl.example/files\""));   // not https
	CHECK(!With("files_base", "\"https://dl.example/a b\""));
	CHECK(!With("files_base", "\"file:///etc\""));
	CHECK(!With("files_base", "\"https://\""));
	CHECK(With("files_base", "\"http://127.0.0.1:8791/files\""));   // a local stand-in
	CHECK(!Parses("{\"platform\":\"win64\",\"version\":\"1\",\"files\":[]}"));
	CHECK(!Parses("{\"platform\":\"win64\",\"version\":\"1\",\"files\":[{\"path\":\"A.pk3\",\"sha256\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\",\"size\":1},"
	              "{\"path\":\"a.pk3\",\"sha256\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\",\"size\":1}]}"));   // a path twice
	CHECK(!Parses("{\"platform\":\"win64\",\"platform\":\"x\",\"version\":\"1\",\"files\":[]}"));   // a key twice
	CHECK(!Parses("[]"));
	CHECK(!Parses("not json"));
}

static void Changed(void)
{
	int out[8], n;
	CHECK(With("sha256", "\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\""));
	r2 = r1;
	CHECK(QWLU_Changed(&r2, &r1, out, 8) == 0);                                       // the same: nothing to fetch
	strlcpy(r2.files[0].sha256, "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", sizeof(r2.files[0].sha256));
	n = QWLU_Changed(&r2, &r1, out, 8);
	CHECK(n == 1 && out[0] == 0);                                                     // another hash: fetched
	strlcpy(r2.files[0].sha256, r1.files[0].sha256, sizeof(r2.files[0].sha256));
	strlcpy(r2.files[0].path, "QWLEAGUE/QWL-UI.PK3", sizeof(r2.files[0].path));
	CHECK(QWLU_Changed(&r2, &r1, out, 8) == 0);                                       // a path in another case: the same file
	r2.n = 0;
	CHECK(QWLU_Changed(&r2, &r1, out, 0) == 1);                                       // counted past max
	memset(&r2, 0, sizeof(r2));
	n = QWLU_Changed(&r2, &r1, out, 8);
	CHECK(n == r1.n && out[0] == 0);   // an index that couldn't be read (zeroed: Check_Job): every file, each then hashed
}

// Names the client keeps for itself, and that Windows can't hold: refused;
// names only close to them: kept.
static void Names(void)
{
	static const char *const bad[] = {
		"qwleague_install.json", "QWLeague_Install.JSON", "qwleague/a.pk3.new", "ezquake.exe.old", "a.part", "b.TMP",
		"con.pk3", "qwleague/nul", "id1/COM1.txt", "lpt9", "qwleague/foo.", "aux/x.pk3", "a./b", "Con",
	};
	static const char *const good[] = {
		"console.pk3", "qwleague/news.pk3", "com10.txt", "com0", "id1/pak0.pak", "a.newer", "x/qwleague_install.json.bak", "nul2",
	};
	size_t i;
	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) CHECK(!QWLU_PathOk(bad[i]));
	for (i = 0; i < sizeof(good) / sizeof(good[0]); i++) CHECK(QWLU_PathOk(good[i]));
}

// A build against the newest release, by their commits: another's, its own,
// or one of them naming none.
static void Commits(void)
{
	CHECK(QWLU_OtherCommit("2026.12.16-e223dd84", "9235~ee5114a30"));
	CHECK(!QWLU_OtherCommit("2026.12.16-e223dd84", "9383~e223dd84b"));   // (one commit, cut at two lengths)
	CHECK(!QWLU_OtherCommit("2026.12.16-e223dd84", "0~000000000"));      // (a build that knows none: nothing to say)
	CHECK(!QWLU_OtherCommit("2026.12.16", "9383~e223dd84b"));
	CHECK(!QWLU_OtherCommit("2026.12.16-e223dd84", ""));
	CHECK(!QWLU_OtherCommit("", ""));
}

// A release event's platform: ours, another's, or data that isn't one.
static void Event(void)
{
	CHECK(QWLU_ReleaseFor("{\"platform\":\"win64\",\"version\":\"2\"}", "win64"));
	CHECK(!QWLU_ReleaseFor("{\"platform\":\"linux-x86_64\",\"version\":\"2\"}", "win64"));
	CHECK(!QWLU_ReleaseFor("{\"version\":\"2\"}", "win64"));
	CHECK(!QWLU_ReleaseFor("{\"platform\":1}", "win64"));
	CHECK(!QWLU_ReleaseFor("[\"win64\"]", "win64"));
	CHECK(!QWLU_ReleaseFor("", "win64"));
	CHECK(!QWLU_ReleaseFor("{\"platform\":\"win64\",\"platform\":\"macos\"}", "win64"));   // twice: not one
}

int main(int argc, char **argv)
{
	if (argc != 2) return 2;
	Real(argv[1]);
	Rules();
	Changed();
	Names();
	Commits();
	Event();
	return QWL_TEST_END();
}
