/*
The API client's network and session, faked for the tests (fake_api.c), so
its real cache, parsers and workers run without a server: every request is
answered from fixtures/api/ by its path, or (fuzzing) with the bytes given.
*/

#ifndef QWL_TEST_FAKE_API_H
#define QWL_TEST_FAKE_API_H

#include <stddef.h>

// Jobs queued and run by Fake_Drain (threads 0: one at a time, in order),
// or on a pool of that many workers (the cache under the thread sanitizer).
void Fake_Start(int threads);

// Runs the jobs queued so far, and those they queue, as a worker would:
// after their submit has returned (threads 0 only).
void Fake_Drain(void);

// Every request from now on answered with these bytes (NULL: by fixture),
// as a 200; Fake_AnswerStatus after it, as another status.
void Fake_Answer(const char *body, size_t len);
void Fake_AnswerStatus(long status);

// Requests answered so far.
int Fake_Requests(void);

// The last request's JSON body ("" none); threads 0 only.
const char *Fake_LastBody(void);
const char *Fake_LastPath(void);   // ...and its path

#endif // QWL_TEST_FAKE_API_H
