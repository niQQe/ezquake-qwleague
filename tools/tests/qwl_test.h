/*
The tests' framework: CHECK a condition (the failure said with its file and
line, the test carrying on), and the end-of-run summary. A test file is a
main() that calls its cases and returns QWL_TEST_END(). Fuzz targets are
libFuzzer's (LLVMFuzzerTestOneInput), driven by fuzz_main.c when libFuzzer
isn't there (gcc), or by libFuzzer itself (clang -fsanitize=fuzzer, CI).
*/

#ifndef QWL_TEST_H
#define QWL_TEST_H

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

extern int qwl_test_failures, qwl_test_checks;
extern int qwl_test_table_full;   // QWL_TableFull calls the stub engine saw
extern double qwl_test_clock;     // seconds the stub engine's clock is put forward (the fuzzers make everything due)
extern int qwl_test_reloads;      // the stub engine's FS_ReloadPackFiles calls
extern int qwl_test_unloads;      // ...its FS_UnloadPackFiles calls
extern char qwl_test_cbuf[256];   // ...and what its Cbuf_AddText was given, in turn

#define CHECK(cond) do { \
	qwl_test_checks++; \
	if (!(cond)) { qwl_test_failures++; fprintf(stderr, "%s:%d: FAILED: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

#define CHECK_STR(got, want) do { \
	const char *g_ = (got), *w_ = (want); \
	qwl_test_checks++; \
	if (!g_ || strcmp(g_, w_)) { qwl_test_failures++; fprintf(stderr, "%s:%d: FAILED: %s is \"%s\", not \"%s\"\n", __FILE__, __LINE__, #got, g_ ? g_ : "(null)", w_); } \
} while (0)

#define QWL_TEST_END() (printf("%s: %d checks, %d failed\n", __FILE__, qwl_test_checks, qwl_test_failures), qwl_test_failures != 0)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#endif // QWL_TEST_H
