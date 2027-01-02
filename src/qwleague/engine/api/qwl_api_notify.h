/*
QWLeague API client: the public interface's part for notifications, the
site's broadcast, the patch notes (qwl_api_notify.c). Part of qwl_api.h,
which includes it (after what it needs): include that, not this.
*/
#ifndef QWL_API_NOTIFY_H
#define QWL_API_NOTIFY_H

#ifndef QWL_API_H
#error "qwl_api_notify.h is a part of qwl_api.h: include that"
#endif

// Notifications: GET /api/notifications (the bell), newest first, refreshed
// every 30 s. Marking them read and dismissing one change the snapshot at
// once; the request goes in the background.
#define QWL_NOTIF_MAX 40
typedef struct {
	int    id;
	char   kind[40], title[120], body[240];
	qbool  read;
	double created_at;
	int    match_id;                   // match_invalidated, match_comment: its report, 0 = none
	char   tournament[64], tslug[64];  // the tournament it's about, "" = none (a slug: letters, digits, - and _)
	double scheduled_at;               // *_match_scheduled: kickoff, 0 = none
	int    session_id;                 // *_match_ready: the lobby, 0 = none
	int    peer_id;                    // dm (the client's own toast): whose conversation, 0 = none
	int    invite_id;                  // custom_invite (the client's own toast): the invite, 0 = none
} qwl_notif_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_notif_t items[QWL_NOTIF_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_notifs_t;
void QWL_API_Notifs(qwl_notifs_t *out);
void QWL_API_NotifsRead(void);          // POST /api/notifications/read
void QWL_API_NotifRead(int id);         // POST /api/notifications/<id>/read
void QWL_API_NotifDismiss(int id);      // DELETE /api/notifications/<id>

// The site's broadcast (an admin's banner: maintenance, an outage, news):
// GET /api/system-message, public, refreshed every 30 s. `id` changes when
// it's edited (a dismissed one shows again); none: id 0.
typedef enum { QWL_SYSMSG_INFO, QWL_SYSMSG_WARNING, QWL_SYSMSG_CRITICAL } qwl_sysmsg_level_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   id;
	qwl_sysmsg_level_t level;
	char  text[512];
	char  error[QWL_ERROR_LEN];
} qwl_sysmsg_t;
void QWL_API_SystemMessage(qwl_sysmsg_t *out);

// The changelog. GET /api/changelog/all, public: every entry published,
// newest first (the newest QWL_CHANGES_MAX here; the rest on the website).
// GET /api/changelog, signed in: `seen`, the newest version this player has
// acknowledged (POST /api/changelog/seen: all of them).
#define QWL_CHANGES_MAX 16
#define QWL_CHANGE_BODY 6144
typedef struct {
	int    version;
	double published_at;                // unix, 0 = unknown
	char   title[128];
	char   body[QWL_CHANGE_BODY];       // as written: the web's marks ("## ", "- ", **bold**...), cut if longer
} qwl_change_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   count;
	qwl_change_t items[QWL_CHANGES_MAX];
	char  error[QWL_ERROR_LEN];
} qwl_changes_t;
void QWL_API_Changes(qwl_changes_t *out);
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;
	int   version, seen;                // the newest published; the newest this player has read
	char  error[QWL_ERROR_LEN];
} qwl_changes_seen_t;
void QWL_API_ChangesSeen(qwl_changes_seen_t *out);
void QWL_API_ChangesRead(void);         // every entry read: so here at once, then told

#endif
