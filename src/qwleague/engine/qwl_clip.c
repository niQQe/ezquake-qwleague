/*
QWLeague clips, played in the engine — see qwl_clip.h.

The website plays a saved clip in its WebGL demo player; the client has the
real thing. Playing one:

  1. resolve (a job, qwl_pool.c): GET /api/matches/<id> for the map's demo
     (hub_demo_download_url) and its pregame offset; the session's
     highlights carry a better offset (and a local demo_url) when analysed.
  2. download the .mvd(.gz) into <gamedir>/demos/qwl/, unless it's there.
  3. playdemo it; once the demo is live, jump to offset + start and track
     the POV player (by name off the demo's roster, colours and case aside),
     reasserted until the camera holds — a jump can drop the lock.
  3b. (before 3) the models a KTX demo uses and the map, fetched from the
     QuakeWorld asset CDN when the game folder lacks them — the same files the
     website's player streams (frontend lib/fte/assets.ts).
  4. the replay runs under the QWLeague screen's replay controls (pause, seek,
     speed, whose eyes); at offset + end it pauses there. LEAVE / ESC
     disconnects and the screen returns to the page the clip was opened from.

The view is counted (POST /api/clips/<id>/view) once the demo is ready.
*/

#include "quakedef.h"
#include "menu.h"
#include "qwl_api.h"
#include "qwl_clip.h"
#include "vfs.h"
#include "qwl_pool.h"

#include <jansson.h>
#include <SDL_mutex.h>
#include <curl/curl.h>

#define CLIP_BUF      (256 * 1024)
#define CLIP_TRACK_EVERY 0.5   // seconds between camera reasserts
#define DL_STALL_BYTES 1L      // a download slower than this many bytes a second...
#define DL_STALL_SECS  20L     // ...for this long has stalled: it fails, saying so
#define DL_MAX_BYTES   ((curl_off_t)512 * 1024 * 1024)   // more than this is no demo or model: refused
#define DL_MIN_BYTES   64      // a 200 with less than this is no file (an empty answer): not kept

#define ASSET_CDN  "https://a.quake.world/fte/id1/"
#define MAP_CDN    "https://assets.quake.world/maps/"

// What a KTX demo may precache beyond the map (frontend lib/fte/assets.ts).
static const char *demo_assets[] = {
	"progs/player.mdl", "progs/eyes.mdl", "progs/h_player.mdl", "progs/gib1.mdl", "progs/gib2.mdl", "progs/gib3.mdl",
	"progs/armor.mdl", "progs/backpack.mdl", "progs/quaddama.mdl", "progs/invulner.mdl", "progs/suit.mdl",
	"progs/invisibl.mdl", "progs/flag.mdl", "progs/spawn.mdl", "progs/flame.mdl", "progs/flame2.mdl",
	"progs/v_axe.mdl", "progs/v_shot.mdl", "progs/v_shot2.mdl", "progs/v_nail.mdl", "progs/v_nail2.mdl",
	"progs/v_rock.mdl", "progs/v_rock2.mdl", "progs/v_light.mdl", "progs/vwplayer.mdl",
	"progs/w_axe.mdl", "progs/w_shot.mdl", "progs/w_shot2.mdl", "progs/w_nail.mdl", "progs/w_nail2.mdl",
	"progs/w_rock.mdl", "progs/w_rock2.mdl", "progs/w_light.mdl",
	"progs/s_bubble.spr", "progs/s_explod.spr", "progs/grenade.mdl", "progs/missile.mdl",
	"progs/s_spike.mdl", "progs/spike.mdl", "progs/bolt.mdl", "progs/bolt2.mdl", "progs/bolt3.mdl",
	"progs/lavaball.mdl", "progs/zom_gib.mdl", "progs/g_shot.mdl", "progs/g_nail.mdl", "progs/g_nail2.mdl",
	"progs/g_rock.mdl", "progs/g_rock2.mdl", "progs/g_light.mdl",
	"progs/end1.mdl", "progs/end2.mdl", "progs/end3.mdl", "progs/end4.mdl",
};
#define MAX_FETCH 64
// What one Assets_Job fetches: its own copy (Q_free'd by it), so a cancelled
// job still running never reads what the next one is handed.
typedef struct {
	int  gen, count;
	char list[MAX_FETCH][64];   // game paths
} fetch_t;

// Made by the first QWL_Clip_Play (the main thread), before any job of ours
// can run; until then nothing has started and st stays idle.
static SDL_mutex      *mutex;
static qwl_clip_play_t st;           // guarded by mutex
static qbool           assets_checked;   // guarded by mutex
static char            demo_path[MAX_OSPATH];
static double          demo_offset;  // pregame seconds before the match clock's 0:00
static volatile int    cancel_gen;   // bumped by Cancel: a stale worker drops its result
static int             worker_gen;

// main-thread playback bookkeeping
static qbool  launched, jumped, viewed;
static double launched_at, last_track;
static char   follow[64];        // whose eyes: the clip's POV until the viewer picks
static float  speed = 1;         // what cl_demospeed is held at (0 = paused)

static qbool FileExists(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f) fclose(f);
	return f != NULL;
}

static void Lock(void)   { if (mutex) SDL_LockMutex(mutex); }
static void Unlock(void) { if (mutex) SDL_UnlockMutex(mutex); }

// A name fit for a path: letters, digits, _ and - (a map's, from the API).
static qbool SafeName(const char *s)
{
	if (!*s) return false;
	for (; *s; s++) {
		if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-') return false;
	}
	return true;
}

static void Fail(int gen, const char *msg)
{
	Lock();
	if (gen == cancel_gen) {
		st.state = QWL_CLIP_FAILED;
		strlcpy(st.error, msg, sizeof(st.error));
	}
	Unlock();
}

typedef struct { FILE *f; int gen; } dl_t;

static size_t Dl_Write(void *chunk, size_t size, size_t nmemb, void *p)
{
	return fwrite(chunk, size, nmemb, ((dl_t *)p)->f);
}

static int Dl_Progress(void *p, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un)
{
	dl_t *d = (dl_t *)p;
	if (d->gen != cancel_gen) return 1;   // aborts the transfer
	if (total > 0) {
		Lock();
		st.progress = (float)((double)now / (double)total);
		Unlock();
	}
	return 0;
}

// url into path, through <path>.part: only a whole, non-empty answer is put in
// place (FileExists skips a cached file for good after).
static qbool Download(int gen, const char *url, const char *path, char *err, size_t errn)
{
	char tmp[MAX_OSPATH];
	dl_t d;
	CURL *curl;
	CURLcode res;
	long status = 0;
	curl_off_t got = 0;   // bytes in: none, the host never answered; some, the transfer stalled
	qbool written;

	snprintf(tmp, sizeof(tmp), "%s.part", path);
	if (!(d.f = fopen(tmp, "wb"))) {
		strlcpy(err, "The demo couldn't be saved to disk. Is the drive full?", errn);
		return false;
	}
	d.gen = gen;
	if (!(curl = curl_easy_init())) {
		fclose(d.f);
		remove(tmp);
		strlcpy(err, "The download couldn't start. Try again in a moment.", errn);
		return false;
	}
	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");         // a URL off the API: the web only, no file:// or the like
	curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
	curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, DL_MAX_BYTES);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, Dl_Write);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &d);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, Dl_Progress);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &d);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);   // a public file: no session sent
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, DL_STALL_BYTES);   // a transfer gone quiet: given up, not waited on forever
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, DL_STALL_SECS);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "QWLeague-Client");
	res = curl_easy_perform(curl);
	if (res == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD_T, &got);
	curl_easy_cleanup(curl);
	written = fclose(d.f) == 0;
	if (res != CURLE_OK || status != 200 || !written || got < DL_MIN_BYTES) {
		remove(tmp);
		if (res == CURLE_ABORTED_BY_CALLBACK) strlcpy(err, "Cancelled.", errn);
		else if (res == CURLE_WRITE_ERROR || (res == CURLE_OK && status == 200 && !written)) strlcpy(err, "The demo couldn't be saved to disk. Is the drive full?", errn);
		else if (res == CURLE_FILESIZE_EXCEEDED) strlcpy(err, "The download is too big to be a demo.", errn);
		else if (res == CURLE_OPERATION_TIMEDOUT && !got) strlcpy(err, "The demo host didn't answer.", errn);
		else if (res == CURLE_OPERATION_TIMEDOUT) strlcpy(err, "The download stalled. The demo host stopped sending.", errn);
		else if (res == CURLE_COULDNT_CONNECT || res == CURLE_COULDNT_RESOLVE_HOST) strlcpy(err, "Couldn't reach the demo host. Check your connection.", errn);
		else if (res != CURLE_OK) snprintf(err, errn, "The download failed (%s).", curl_easy_strerror(res));
		else if (status == 404) strlcpy(err, "The demo isn't on the demo host any more.", errn);
		else if (status == 200) strlcpy(err, "The demo host sent an empty file.", errn);
		else snprintf(err, errn, "The demo host turned the download down (error %ld).", status);   // (not the API: its words don't fit)
		return false;
	}
	remove(path);
	if (rename(tmp, path)) {
		strlcpy(err, "The demo couldn't be moved into place on disk.", errn);
		return false;
	}
	return true;
}

// The demo's file in dir: named for the match, never after the URL (a name
// off a server could climb out of the folder, and goes into playdemo); its
// kind from the URL's extension when it's one playdemo reads, else a gzipped
// .mvd, as the hub's (a bare sha256) are.
static void DemoFile(const char *url, int match_id, const char *dir, char *file, size_t filen)
{
	static const char *const exts[] = { ".mvd.gz", ".qwd.gz", ".mvd", ".qwd" };
	char path[512];
	const char *ext = exts[0];
	size_t n, i, k;
	strlcpy(path, url, sizeof(path));
	path[strcspn(path, "?#")] = '\0';
	n = strlen(path);
	for (i = 0; i < sizeof(exts) / sizeof(exts[0]); i++) {
		k = strlen(exts[i]);
		if (n >= k && !strcasecmp(path + n - k, exts[i])) {
			ext = exts[i];
			break;
		}
	}
	snprintf(file, filen, "%s/match-%d%s", dir, match_id, ext);
}

static int Resolve_Job(void *p)
{
	int gen = (int)(intptr_t)p;
	char *buf = (char *)Q_malloc(CLIP_BUF), err[160], url[512] = "", path[256], file[MAX_OSPATH], dir[MAX_OSPATH];
	qwl_clip_t clip;
	double offset = 0;
	json_error_t jerr;
	json_t *root;
	long status;
	int session_id;

	Lock();
	clip = st.clip;
	Unlock();

	snprintf(path, sizeof(path), "/api/matches/%d", clip.match_id);
	status = QWL_API_Get(path, buf, CLIP_BUF, err, sizeof(err));
	if (status != 200 || !(root = json_loads(buf, 0, &jerr))) {
		char why[160];
		QWL_API_FailText(status, err, why, sizeof(why));
		Fail(gen, why);
		Q_free(buf);
		return 0;
	}
	{
		json_t *u = json_object_get(root, "hub_demo_download_url"), *o = json_object_get(root, "demo_offset");
		if (json_is_string(u)) strlcpy(url, json_string_value(u), sizeof(url));
		if (json_is_number(o)) offset = json_number_value(o);
		session_id = (int)json_integer_value(json_object_get(root, "session_id"));
	}
	json_decref(root);

	// the session's analysis: a local demo and the measured pregame offset
	if (session_id) {
		snprintf(path, sizeof(path), "/api/sessions/%d/highlights", session_id);
		if (QWL_API_Get(path, buf, CLIP_BUF, err, sizeof(err)) == 200 && (root = json_loads(buf, 0, &jerr))) {
			json_t *m;
			size_t i;
			json_array_foreach(json_object_get(root, "maps"), i, m) {
				json_t *u, *o;
				if ((int)json_integer_value(json_object_get(m, "match_id")) != clip.match_id) continue;
				u = json_object_get(m, "demo_url");
				o = json_object_get(m, "demo_offset_seconds");
				if (json_is_string(u)) {
					const char *s = json_string_value(u);
					if (s[0] == '/') snprintf(url, sizeof(url), "%s%s", QWL_API_Base(), s);
					else strlcpy(url, s, sizeof(url));
				}
				if (json_is_number(o)) offset = json_number_value(o);
			}
			json_decref(root);
		}
	}
	Q_free(buf);
	if (!url[0]) {
		Fail(gen, "This match has no demo to play.");
		return 0;
	}

	// cached by match
	snprintf(dir, sizeof(dir), "%s/demos", com_gamedir);
	Sys_mkdir(dir);
	strlcat(dir, "/qwl", sizeof(dir));
	Sys_mkdir(dir);
	DemoFile(url, clip.match_id, dir, file, sizeof(file));
	if (!FileExists(file)) {
		Lock();
		if (gen == cancel_gen) { st.state = QWL_CLIP_DOWNLOADING; st.progress = 0; }
		Unlock();
		if (!Download(gen, url, file, err, sizeof(err))) {
			Fail(gen, err);
			return 0;
		}
	}
	Lock();
	if (gen == cancel_gen) {
		strlcpy(demo_path, file, sizeof(demo_path));
		demo_offset = offset;
		st.state = QWL_CLIP_STARTING;
		st.progress = 0;
	}
	Unlock();
	return 0;
}

// Fetches its list (a fetch_t, freed here) into <gamedir>/: models from the
// asset CDN, the map from the map CDN. Anything that fails is left to the
// engine (it plays on).
static int Assets_Job(void *p)
{
	fetch_t *job = (fetch_t *)p;
	int gen = job->gen, i;
	char err[160], url[256], path[MAX_OSPATH], dir[MAX_OSPATH];
	for (i = 0; i < job->count && gen == cancel_gen; i++) {
		const char *name = job->list[i];
		if (!strncmp(name, "maps/", 5)) snprintf(url, sizeof(url), MAP_CDN "%s", name + 5);
		else snprintf(url, sizeof(url), ASSET_CDN "%s", name);
		snprintf(dir, sizeof(dir), "%s/%s", com_gamedir, name);
		*strrchr(dir, '/') = '\0';
		Sys_mkdir(dir);
		snprintf(path, sizeof(path), "%s/%s", com_gamedir, name);
		Lock();
		if (gen == cancel_gen) st.progress = (float)i / job->count;
		Unlock();
		Download(gen, url, path, err, sizeof(err));
	}
	Lock();
	if (gen == cancel_gen) { st.state = QWL_CLIP_STARTING; st.progress = 1; assets_checked = true; }
	Unlock();
	Q_free(job);
	return 0;
}

static int View_Job(void *p)
{
	char buf[1024], err[128], path[64];
	snprintf(path, sizeof(path), "/api/clips/%d/view", (int)(intptr_t)p);
	QWL_API_Post(path, buf, sizeof(buf), err, sizeof(err));
	return 0;
}

void QWL_Clip_Play(const qwl_clip_t *clip)
{
	if (!mutex && !(mutex = SDL_CreateMutex())) {
		Com_Printf("qwl clip: no mutex (%s)\n", SDL_GetError());
		return;
	}
	QWL_Clip_Cancel();
	Lock();
	memset(&st, 0, sizeof(st));
	st.clip = *clip;
	st.state = QWL_CLIP_RESOLVING;
	worker_gen = ++cancel_gen;
	assets_checked = false;
	Unlock();
	launched = jumped = viewed = false;
	if (!QWL_Jobs_Run(Resolve_Job, (void *)(intptr_t)worker_gen)) Fail(worker_gen, "The download couldn't start. Try again in a moment.");
}

void QWL_Clip_Cancel(void)
{
	qbool was_playing;
	Lock();
	was_playing = launched && (st.state == QWL_CLIP_STARTING || st.state == QWL_CLIP_PLAYING);
	cancel_gen++;
	st.state = QWL_CLIP_IDLE;
	Unlock();
	if (was_playing && cls.demoplayback) {
		Cbuf_AddText("disconnect\n");
	}
	if (launched) Cvar_SetValue(&cl_demospeed, 1);
	launched = false;
}

void QWL_Clip_Dismiss(void)
{
	Lock();
	if (st.state == QWL_CLIP_FAILED) st.state = QWL_CLIP_IDLE;
	Unlock();
}

qwl_clip_play_t QWL_Clip_Status(void)
{
	qwl_clip_play_t s;
	Lock();
	s = st;
	Unlock();
	return s;
}

qbool QWL_Clip_Active(void)
{
	qwl_clip_state_t s;
	if (!launched) return false;
	Lock();
	s = st.state;
	Unlock();
	return s == QWL_CLIP_STARTING || s == QWL_CLIP_PLAYING;
}

void QWL_Clip_Seek(float t)
{
	if (!QWL_Clip_Active() || !cls.demoplayback || cls.state < ca_active) return;
	t = bound(0.0f, t, (float)max(1, st.clip.end_s - st.clip.start_s) - 0.05f);
	CL_Demo_Jump(demo_offset + st.clip.start_s + t, 0, DST_SEEKING_NORMAL);
	last_track = -10;            // the jump can drop the camera: reassert at once
	Lock();
	st.ended = false;
	st.clip_time = t;
	Unlock();
	if (speed == 0) Cvar_SetValue(&cl_demospeed, 0);
}

void QWL_Clip_SetSpeed(float s)
{
	if (!QWL_Clip_Active()) return;
	speed = bound(0.0f, s, 8.0f);
	Lock();
	if (st.ended && speed > 0) {
		// play again from the top
		Unlock();
		QWL_Clip_Seek(0);
		Lock();
	}
	st.speed = speed;
	Unlock();
	Cvar_SetValue(&cl_demospeed, speed);
}

void QWL_Clip_Follow(int slot)
{
	if (slot < 0 || slot >= MAX_CLIENTS || !cl.players[slot].name[0]) return;
	strlcpy(follow, cl.players[slot].name, sizeof(follow));
	last_track = -10;
}

int QWL_Clip_Following(void)
{
	return cl.spec_locked ? cl.spec_track : -1;
}

// The demo roster's slot for the POV name: exact (colour bits and case
// aside), else the first name containing it.
static int FindPlayer(const char *want)
{
	int i, pass;
	char a[64], b[64];
	strlcpy(b, want, sizeof(b));
	for (i = 0; b[i]; i++) b[i] = tolower(b[i] & 127);
	for (pass = 0; pass < 2; pass++) {
		for (i = 0; i < MAX_CLIENTS; i++) {
			int k;
			if (!cl.players[i].name[0] || cl.players[i].spectator) continue;
			strlcpy(a, cl.players[i].name, sizeof(a));
			for (k = 0; a[k]; k++) a[k] = tolower(a[k] & 127);
			if (pass == 0 ? !strcmp(a, b) : strstr(a, b) != NULL) return i;
		}
	}
	return -1;
}

static void Finish(void)
{
	Lock();
	st.state = QWL_CLIP_IDLE;
	Unlock();
	launched = false;
	Cvar_SetValue(&cl_demospeed, 1);
	if (cls.demoplayback) Cbuf_AddText("disconnect\n");
	Cbuf_AddText("menu_qwleague\n");
}

void QWL_Clip_Frame(void)
{
	qwl_clip_state_t s;
	qbool checked;
	double now;

	if (!mutex) return;
	Lock();
	s = st.state;
	checked = assets_checked;
	Unlock();

	if (s == QWL_CLIP_STARTING && !launched && !checked) {
		// what the game folder lacks (paks searched too), fetched before playing
		fetch_t *job = (fetch_t *)Q_malloc(sizeof(fetch_t));
		flocation_t loc;
		int i;
		job->gen = cancel_gen;
		job->count = 0;
		if (st.clip.map[0] && !SafeName(st.clip.map)) Com_Printf("qwl clip: the map's name isn't one: not fetched\n");
		else if (st.clip.map[0]) {
			char m[64];
			snprintf(m, sizeof(m), "maps/%s.bsp", st.clip.map);
			if (FS_FLocateFile(m, FSLFRT_LENGTH, &loc) < 0) strlcpy(job->list[job->count++], m, sizeof(job->list[0]));
		}
		for (i = 0; i < (int)(sizeof(demo_assets) / sizeof(demo_assets[0])) && job->count < MAX_FETCH; i++) {
			if (FS_FLocateFile(demo_assets[i], FSLFRT_LENGTH, &loc) < 0) strlcpy(job->list[job->count++], demo_assets[i], sizeof(job->list[0]));
		}
		Lock();
		if (!job->count) assets_checked = true;
		else {
			st.state = QWL_CLIP_DOWNLOADING;
			st.progress = 0;
			st.assets = true;
		}
		Unlock();
		if (!job->count) {
			Q_free(job);
		}
		else {
			Com_Printf("qwl clip: fetching %d game asset%s for the replay\n", job->count, job->count == 1 ? "" : "s");
			if (!QWL_Jobs_Run(Assets_Job, job)) {   // plays without them
				Q_free(job);
				Lock();
				assets_checked = true;
				if (st.state == QWL_CLIP_DOWNLOADING) st.state = QWL_CLIP_STARTING;
				Unlock();
			}
			return;
		}
	}
	if (s == QWL_CLIP_STARTING && !launched) {
		// leave the menu for the replay; the demo takes over the screen
		Cbuf_AddText(va("playdemo \"%s\"\n", demo_path));
		// the QWLeague screen stays up: over a replay it is the replay's controls
		key_dest = key_menu;
		m_state = m_qwleague;
		strlcpy(follow, st.clip.perspective, sizeof(follow));
		speed = 1;
		Cvar_SetValue(&cl_demospeed, 1);
		Lock();
		st.speed = 1;
		st.ended = false;
		st.length = (float)max(1, st.clip.end_s - st.clip.start_s);
		Unlock();
		launched = true;
		launched_at = curtime;
		jumped = false;
		last_track = -10;
		return;
	}
	if (!launched || (s != QWL_CLIP_STARTING && s != QWL_CLIP_PLAYING)) return;

	// the engine hands the keys to the game as a demo starts: the replay's
	// controls (the QWLeague screen) keep them, the console aside
	if (key_dest == key_game) {
		key_dest = key_menu;
		m_state = m_qwleague;
	}

	if (!cls.demoplayback) {
		// never started, or the demo ran out before the clip did
		if (curtime - launched_at > 8 || s == QWL_CLIP_PLAYING) {
			if (s == QWL_CLIP_STARTING) {
				launched = false;
				Fail(cancel_gen, "the demo would not play");
				Cbuf_AddText("menu_qwleague\n");
			}
			else Finish();
		}
		return;
	}
	if (cls.state < ca_active || demostarttime < 0) return;

	now = cls.demotime - demostarttime;
	if (!jumped) {
		CL_Demo_Jump(demo_offset + st.clip.start_s, 0, DST_SEEKING_NORMAL);
		jumped = true;
		Lock();
		st.state = QWL_CLIP_PLAYING;
		Unlock();
		if (!viewed && st.clip.id) {
			QWL_Jobs_Run(View_Job, (void *)(intptr_t)st.clip.id);   // counted or not, it plays
			viewed = true;
		}
		return;
	}
	Lock();
	st.live = !cls.demoseeking;
	Unlock();
	if (cls.demoseeking) return;

	// keep the camera on whoever is being watched
	if (curtime - last_track > CLIP_TRACK_EVERY) {
		int slot = FindPlayer(follow);
		last_track = curtime;
		if (slot >= 0 && (!cl.spec_locked || cl.spec_track != slot)) {
			Cbuf_AddText(va("track %d\n", cl.players[slot].userid));
		}
	}

	Lock();
	st.clip_time = (float)max(0.0, now - demo_offset - st.clip.start_s);
	st.progress = bound(0.0f, st.clip_time / (float)max(1, st.clip.end_s - st.clip.start_s), 1.0f);
	Unlock();
	if (now >= demo_offset + st.clip.end_s && !st.ended) {
		// the end: hold the last frame, the controls offer it again
		Lock();
		st.ended = true;
		st.clip_time = st.length;
		st.progress = 1;
		Unlock();
		speed = 0;
		Cvar_SetValue(&cl_demospeed, 0);
	}
}
