/*
QWLeague API client: notifications: the bell's list, read and dismissed; the site's broadcast; the changelog. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_host.h"

static void Parse_Notifs(json_t *r, void *out)
{
	qwl_notifs_t *N = (qwl_notifs_t *)out;
	json_t *e;
	size_t i;
	json_array_foreach(json_object_get(r, "items"), i, e) {
		qwl_notif_t *o;
		json_t *d = json_object_get(e, "data"), *v;
		if (N->count >= QWL_NOTIF_MAX) { QWL_TableFull("notifications (QWL_NOTIF_MAX)", QWL_NOTIF_MAX); break; }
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
		if (o->tslug[0] && !QWLA_Chars(o->tslug, "-_")) o->tslug[0] = '\0';   // (it reaches a URL: a slug's bytes only)
		v = json_object_get(d, "scheduled_at");
		o->scheduled_at = json_is_number(v) ? json_number_value(v) : 0;
	}
}

static qwla_cache_t kc_notifs = QWLA_CACHE_ME(qwl_notifs_t, Parse_Notifs, 30);

void QWL_API_Notifs(qwl_notifs_t *out)
{
	QWLA_CacheGet(&kc_notifs, "me", "/api/notifications", out);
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
	QWLA_Fire(method, path, &kc_notifs, "me");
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

// {"message": null} or {"message": {"text", "level", "id"}}: an unknown
// level is info, a message without text or id is none.
static void Parse_SysMsg(json_t *r, void *out)
{
	qwl_sysmsg_t *M = (qwl_sysmsg_t *)out;
	json_t *m = json_object_get(r, "message");
	const char *lv;
	if (!json_is_object(m)) return;
	QWLA_CopyStr(m, "text", M->text, sizeof(M->text));
	M->id = QWLA_JInt(m, "id");
	if (!M->text[0] || M->id <= 0) { M->text[0] = '\0'; M->id = 0; return; }
	lv = json_string_value(json_object_get(m, "level"));
	M->level = lv && !strcmp(lv, "critical") ? QWL_SYSMSG_CRITICAL : lv && !strcmp(lv, "warning") ? QWL_SYSMSG_WARNING : QWL_SYSMSG_INFO;
}

static qwla_cache_t kc_sysmsg = QWLA_CACHE_LIVE(qwl_sysmsg_t, Parse_SysMsg, 30);

void QWL_API_SystemMessage(qwl_sysmsg_t *out)
{
	QWLA_CacheGet(&kc_sysmsg, "site", "/api/system-message", out);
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

// ---- the changelog

static void Parse_Changes(json_t *r, void *out)
{
	qwl_changes_t *C = (qwl_changes_t *)out;
	json_t *e, *v;
	size_t i;
	json_array_foreach(json_object_get(r, "entries"), i, e) {
		qwl_change_t *o;
		if (C->count >= QWL_CHANGES_MAX) { QWL_TableFull("patch notes entries (QWL_CHANGES_MAX)", QWL_CHANGES_MAX); break; }
		o = &C->items[C->count++];
		o->version = QWLA_JInt(e, "version");
		v = json_object_get(e, "published_at");
		o->published_at = json_is_number(v) ? json_number_value(v) : 0;
		QWLA_CopyStr(e, "title", o->title, sizeof(o->title));
		QWLA_CopyStr(e, "body", o->body, sizeof(o->body));
	}
}

static qwla_cache_t kc_changes = QWLA_CACHE_LIVE(qwl_changes_t, Parse_Changes, 600);

void QWL_API_Changes(qwl_changes_t *out)
{
	QWLA_CacheGet(&kc_changes, "all", "/api/changelog/all", out);
}

static void Parse_ChangesSeen(json_t *r, void *out)
{
	qwl_changes_seen_t *S = (qwl_changes_seen_t *)out;
	S->version = QWLA_JInt(r, "version");
	S->seen = QWLA_JInt(r, "seen");
}

static qwla_cache_t kc_changes_seen = QWLA_CACHE_ME(qwl_changes_seen_t, Parse_ChangesSeen, 600);

void QWL_API_ChangesSeen(qwl_changes_seen_t *out)
{
	QWLA_CacheGet(&kc_changes_seen, "me", "/api/changelog", out);
}

void QWL_API_ChangesRead(void)
{
	qwla_slot_t *s;
	SDL_LockMutex(qwla_mutex);
	if ((s = QWLA_CacheFind(&kc_changes_seen, "me")) != NULL) {
		qwl_changes_seen_t *S = (qwl_changes_seen_t *)s->data;
		S->seen = S->version;
		QWLA_CacheEdited(s, false);
	}
	SDL_UnlockMutex(qwla_mutex);
	QWLA_Fire("POST", "/api/changelog/seen", &kc_changes_seen, "me");
}
