/*
A fuzz target's driver when libFuzzer isn't there (gcc builds): every file in
the corpus folders named on the command line, as it is, then QWL_FUZZ_RUNS
mutations of them (default 20000) from a fixed seed, so a run repeats. Not
coverage-guided, as libFuzzer is (CI runs that); under the sanitizers it
still finds what a hostile file reaches. A sanitizer's crash leaves the input
that made it in fuzz-crash.bin.
*/

#include <dirent.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#define FUZZ_MAX   (1 << 20)   // an input's bytes at most
#define CORPUS_MAX 512

static uint8_t *corpus[CORPUS_MAX];
static size_t corpus_len[CORPUS_MAX];
static int corpus_n;
static uint32_t rng = 0x9e3779b9u;

static uint32_t Rand(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng;
}

// The input running now, written out if a sanitizer stops the run.
static const uint8_t *cur;
static size_t cur_n;
void __sanitizer_set_death_callback(void (*callback)(void)) __attribute__((weak));

static void Dump(void)
{
	FILE *f = fopen("fuzz-crash.bin", "wb");
	if (!f) return;
	if (fwrite(cur, 1, cur_n, f) != cur_n) fprintf(stderr, "fuzz: couldn't keep the input\n");
	fclose(f);
	fprintf(stderr, "fuzz: the input is in fuzz-crash.bin\n");
}

// An abort or a fault outside the sanitizers (glibc's own checks): the input
// kept the same way, then the signal's own end.
static void OnSignal(int sig)
{
	Dump();
	signal(sig, SIG_DFL);
	raise(sig);
}

static void Run(const uint8_t *data, size_t size)
{
	cur = data;
	cur_n = size;
	LLVMFuzzerTestOneInput(data, size);
}

static void Load(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char path[1024];
	if (!d) return;
	while ((e = readdir(d)) != NULL && corpus_n < CORPUS_MAX) {
		FILE *f;
		long n;
		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && n <= FUZZ_MAX && fseek(f, 0, SEEK_SET) == 0) {
			uint8_t *buf = (uint8_t *)malloc(n ? (size_t)n : 1);
			if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) {
				corpus[corpus_n] = buf;
				corpus_len[corpus_n++] = (size_t)n;
			}
			else free(buf);
		}
		fclose(f);
	}
	closedir(d);
}

// A mutation of one corpus input into out: flipped bits, bytes set to edge
// values, cut short, a run duplicated or spliced from another input.
static size_t Mutate(uint8_t *out)
{
	int k = corpus_n ? (int)(Rand() % corpus_n) : -1, edits = 1 + Rand() % 8, i;
	size_t n = k >= 0 ? corpus_len[k] : Rand() % 64;
	if (k >= 0) memcpy(out, corpus[k], n);
	else for (i = 0; i < (int)n; i++) out[i] = (uint8_t)Rand();
	for (i = 0; i < edits && n; i++) {
		static const uint8_t edge[] = { 0x00, 0x01, 0x7f, 0x80, 0xff, '"', '\\', '{', '}', '[', ']', ',', ':', '-', '9' };
		size_t at = Rand() % n;
		switch (Rand() % 6) {
		case 0: out[at] ^= (uint8_t)(1u << (Rand() % 8)); break;
		case 1: out[at] = edge[Rand() % sizeof(edge)]; break;
		case 2: n = at; break;                                          // cut short
		case 3: if (n + 16 < FUZZ_MAX) { memmove(out + at + 16, out + at, n - at); n += 16; } break;   // a run doubled
		case 4: {                                                        // four bytes of a big number
			uint32_t v = Rand() & 1 ? 0x7fffffffu : 0xffffffffu;
			if (at + 4 <= n) memcpy(out + at, &v, 4);
			break;
		}
		default:                                                         // spliced from another input
			if (corpus_n) {
				int o = (int)(Rand() % corpus_n);
				size_t take = corpus_len[o] ? Rand() % corpus_len[o] : 0;
				if (at + take < FUZZ_MAX) { memcpy(out + at, corpus[o], take); if (at + take > n) n = at + take; }
			}
			break;
		}
	}
	return n;
}

int main(int argc, char **argv)
{
	static uint8_t buf[FUZZ_MAX];
	const char *env = getenv("QWL_FUZZ_RUNS");
	long runs = env ? strtol(env, NULL, 10) : 20000, r;
	int i;
	if (__sanitizer_set_death_callback) __sanitizer_set_death_callback(Dump);
	signal(SIGABRT, OnSignal);
	signal(SIGSEGV, OnSignal);
	for (i = 1; i < argc; i++) Load(argv[i]);
	for (i = 0; i < corpus_n; i++) Run(corpus[i], corpus_len[i]);
	for (r = 0; r < runs; r++) Run(buf, Mutate(buf));
	printf("fuzz: %d corpus inputs, %ld mutations, no crash\n", corpus_n, runs);
	return 0;
}
