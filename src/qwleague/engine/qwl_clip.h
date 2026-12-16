/*
QWLeague clips, played in the engine (qwl_clip.c): resolve the match's demo,
fetch it into <gamedir>/demos/qwl/, play it from the clip's start through the
POV player's eyes, and come back to the QWLeague screen at its end.

qwl_api.h includes this (the upstream callers reach it through that), and
this qwl_api.h for qwl_clip_t.
*/
#ifndef QWL_CLIP_H
#define QWL_CLIP_H

#include "qwl_api.h"

typedef enum { QWL_CLIP_IDLE, QWL_CLIP_RESOLVING, QWL_CLIP_DOWNLOADING, QWL_CLIP_STARTING, QWL_CLIP_PLAYING, QWL_CLIP_FAILED } qwl_clip_state_t;
typedef struct {
	qwl_clip_state_t state;
	qwl_clip_t clip;
	float progress;          // download 0..1, playback 0..1 through the clip
	float clip_time;         // seconds into the clip while playing
	qbool assets;            // DOWNLOADING the models / map the replay needs, not the demo
	float length;            // the clip's seconds
	float speed;             // 0 = paused
	qbool ended;             // reached its end: paused there
	qbool live;              // PLAYING and the demo is on screen (not loading / seeking)
	char  error[128];
} qwl_clip_play_t;
void QWL_Clip_Init(void);   // once, on the main thread before any of the rest (QWL_Host_Init); a failure said, the rest then doing nothing
void QWL_Clip_Play(const qwl_clip_t *clip);   // its demo fetched and played from start_s to end_s (bounded to a match's clock). Main thread
void QWL_Clip_Cancel(void);       // stop resolving / downloading / playing
void QWL_Clip_Dismiss(void);      // forget a failure
// Replay controls (while QWL_Clip_Active()).
void QWL_Clip_Seek(float t);          // to t seconds into the clip
void QWL_Clip_SetSpeed(float speed);  // 0 pauses
void QWL_Clip_Follow(int slot);       // watch through cl.players[slot]'s eyes
int  QWL_Clip_Following(void);        // that slot, -1 while unknown
qwl_clip_play_t QWL_Clip_Status(void);
// A match's demo fetched on its own, nothing played (the match's end: its play
// of the game): into the clips' cache, <gamedir>/demos/qwl/match-<id>.<ext>
// (READY at once when it's there). url: http(s), or the API's own path
// ("/api/matches/<id>/demo"). Asked again for the same match while it's on
// its way or there: nothing; no match, no url, or a url too long: nothing.
// The cache is pruned to its newest matches as a fetch starts. Main thread;
// the status a copy (IDLE before any fetch).
typedef enum { QWL_DEMO_IDLE, QWL_DEMO_FETCHING, QWL_DEMO_READY, QWL_DEMO_FAILED } qwl_demo_state_t;
typedef struct {
	qwl_demo_state_t state;
	int   match_id;
	float progress;          // FETCHING: 0..1
	char  path[MAX_OSPATH];  // READY: the file, for playdemo
	char  error[128];        // FAILED: why, for the player
} qwl_demo_fetch_t;
void QWL_Demo_Fetch(int match_id, const char *url);
void QWL_Demo_FetchCancel(void);
qwl_demo_fetch_t QWL_Demo_FetchStatus(void);

// Engine side: every frame (cl_main.c), and whether a replay is up (the
// QWLeague screen draws its controls over it then).
void  QWL_Clip_Frame(void);
qbool QWL_Clip_Active(void);

#endif
