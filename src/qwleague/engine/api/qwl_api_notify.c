/*
QWLeague API client: notifications: the bell's list, read and dismissed. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

static void Parse_Notifs(json_t *r, void *out)
{
	qwl_notifs_t *N = (qwl_notifs_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_notif_t *o;
		json_t *d = json_object_get(e, "data"), *v;
		if (N->count >= QWL_NOTIF_MAX) break;
		o = &N->items[N->count++];
		o->id = QWLA_JInt(e, "id");
		QWLA_CopyStr(e, "kind", o->kind, sizeof(o->kind));
		QWLA_CopyStr(e, "title", o->title, sizeof(o->title));
		QWLA_CopyStr(e, "body", o->body, sizeof(o->body));
		o->read = json_is_true(json_object_get(e, "read"));
		v = json_object_get(e, "created_at");
		o->created_at = json_is_number(v) ? json_number_value(v) : 0;
		if (!json_is_object(d)) continue;
		o->match_id = QWLA_JInt(d, "match_id");
		o->session_id = QWLA_JInt(d, "session_id");
		QWLA_CopyStr(d, "tournament_name", o->tournament, sizeof(o->tournament));
		QWLA_CopyStr(d, "tournament_slug", o->tslug, sizeof(o->tslug));
		v = json_object_get(d, "scheduled_at");
		o->scheduled_at = json_is_number(v) ? json_number_value(v) : 0;
	}
}

static qwla_cache_t kc_notifs = QWLA_CACHE_LIVE(qwl_notifs_t, Parse_Notifs, 30);

void QWL_API_Notifs(qwl_notifs_t *out)
{
	QWLA_CacheGet(&kc_notifs, "me", "/api/notifications", out);
}

// A change sent to the server whose answer nothing waits for; once it's in,
// the snapshot it changed (kc / key, when given) is fetched again.
typedef struct { char method[8], path[128], key[32]; qwla_cache_t *kc; } fire_t;

static int Fire_Job(void *p)
{
	fire_t *f = (fire_t *)p;
	char buf[512], err[160];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	qwla_slot_t *s;
	QWLA_Request(f->method, f->path, strcmp(f->method, "POST") ? NULL : "{}", true, &out, NULL, err, sizeof(err));
	if (f->kc) {
		SDL_LockMutex(qwla_mutex);
		if ((s = QWLA_CacheFind(f->kc, f->key)) != NULL) QWLA_CacheEdited(s, true);
		SDL_UnlockMutex(qwla_mutex);
	}
	free(f);
	return 0;
}

static void Fire(const char *method, const char *path, qwla_cache_t *kc, const char *key)
{
	fire_t *f = (fire_t *)calloc(1, sizeof(*f));
	if (!f) return;
	strlcpy(f->method, method, sizeof(f->method));
	strlcpy(f->path, path, sizeof(f->path));
	if (kc) strlcpy(f->key, key, sizeof(f->key));
	f->kc = kc;
	if (!QWLA_Submit(Fire_Job, f)) free(f);
}

// The bell's snapshot, changed in place: `edit` applied to it (when it's in),
// then the change sent. Under mutex: the edit.
static void Notifs_Change(void (*edit)(qwl_notifs_t *N, int id), int id, const char *method, const char *path)
{
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	if ((s = QWLA_CacheFind(&kc_notifs, "me")) != NULL) {
		edit((qwl_notifs_t *)s->data, id);
		QWLA_CacheEdited(s, false);
	}
	SDL_UnlockMutex(qwla_mutex);
	Fire(method, path, &kc_notifs, "me");
}

static void Notifs_ReadAll(qwl_notifs_t *N, int id)
{
	int i;
	for (i = 0; i < N->count; i++) N->items[i].read = true;
}

static void Notifs_ReadOne(qwl_notifs_t *N, int id)
{
	int i;
	for (i = 0; i < N->count; i++) if (N->items[i].id == id) N->items[i].read = true;
}

static void Notifs_Drop(qwl_notifs_t *N, int id)
{
	int i;
	for (i = 0; i < N->count && N->items[i].id != id; i++) {}
	if (i == N->count) return;
	memmove(&N->items[i], &N->items[i + 1], (N->count - i - 1) * sizeof(N->items[0]));
	N->count--;
}

void QWL_API_NotifsRead(void)
{
	Notifs_Change(Notifs_ReadAll, 0, "POST", "/api/notifications/read");
}

void QWL_API_NotifRead(int id)
{
	Notifs_Change(Notifs_ReadOne, id, "POST", va("/api/notifications/%d/read", id));
}

void QWL_API_NotifDismiss(int id)
{
	Notifs_Change(Notifs_Drop, id, "DELETE", va("/api/notifications/%d", id));
}
