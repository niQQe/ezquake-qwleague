/*
QWLeague API client: runes, what the player owns, buying and equipping. The client's shape and
the shared machinery: qwl_api_internal.h.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

#define SHOP_OWNED_MAX 512
static int    shop_runes = -1;                 // guarded by mutex
static char   shop_owned[SHOP_OWNED_MAX][40];
static int    shop_owned_n;
static int    shop_gen;                        // bumped whenever shop_owned comes back
static double shop_at = -1000;
static qbool  shop_busy;
static qwl_act_state_t act_state;
static char   act_msg[128];

static int Balance_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	json_error_t jerr;
	json_t *root = NULL;
	long status = QWLA_Request("GET", "/api/shop/balance", NULL, true, &out, NULL, err, sizeof(err));
	(void)p;
	if (status == 200) root = json_loads(buf, 0, &jerr);
	SDL_LockMutex(qwla_mutex);
	if (root) {
		json_t *owned = json_object_get(root, "owned"), *v;
		size_t i;
		shop_runes = (int)json_integer_value(json_object_get(root, "runes"));
		shop_owned_n = 0;
		json_array_foreach(owned, i, v) {
			if (shop_owned_n < SHOP_OWNED_MAX && json_is_string(v)) strlcpy(shop_owned[shop_owned_n++], json_string_value(v), sizeof(shop_owned[0]));
		}
		shop_gen++;
	}
	shop_at = Sys_DoubleTime();
	shop_busy = false;
	SDL_UnlockMutex(qwla_mutex);
	if (root) json_decref(root);
	return 0;
}

static void Balance_Fetch(qbool force)
{
	SDL_LockMutex(qwla_mutex);
	if (!shop_busy && qwla_session[0] && (force || Sys_DoubleTime() - shop_at > 30)) {
		if (QWLA_Submit(Balance_Job, NULL)) shop_busy = true;
	}
	SDL_UnlockMutex(qwla_mutex);
}

int QWL_API_Runes(void)
{
	int r;
	Balance_Fetch(false);
	SDL_LockMutex(qwla_mutex);
	r = shop_runes;
	SDL_UnlockMutex(qwla_mutex);
	return r;
}

qbool QWL_API_Owns(const char *id)
{
	int i;
	qbool yes = false;
	if (!id || !id[0]) return false;
	if (!strncmp(id, "default-", 8)) return true;               // the free starters
	Balance_Fetch(false);                                         // what's owned, fresh (the Shop isn't the only one asking)
	SDL_LockMutex(qwla_mutex);
	for (i = 0; i < shop_owned_n && !yes; i++) yes = !strcmp(shop_owned[i], id);
	SDL_UnlockMutex(qwla_mutex);
	return yes;
}

int QWL_API_OwnedGen(void)
{
	int g;
	Balance_Fetch(false);
	SDL_LockMutex(qwla_mutex);
	g = shop_gen;
	SDL_UnlockMutex(qwla_mutex);
	return g;
}

static void Act_Done(qwl_act_state_t st, const char *msg)
{
	SDL_LockMutex(qwla_mutex);
	act_state = st;
	strlcpy(act_msg, msg, sizeof(act_msg));
	SDL_UnlockMutex(qwla_mutex);
}

static int Buy_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160], body[96];
	long status;
	snprintf(body, sizeof(body), "{\"cosmetic_id\":\"%s\"}", (const char *)p);
	free(p);
	status = QWLA_Request("POST", "/api/shop/spend", body, true, &out, NULL, err, sizeof(err));
	if (status == 200) Act_Done(QWL_ACT_OK, "Purchased");
	else if (status == 402) Act_Done(QWL_ACT_FAILED, "Not enough Runes");
	else if (status == 409) Act_Done(QWL_ACT_FAILED, "You already own this");
	else {
		char e[128];
		if (status > 0) QWLA_Error(status, buf, e, sizeof(e)); else strlcpy(e, err, sizeof(e));
		Act_Done(QWL_ACT_FAILED, e);
	}
	Balance_Fetch(true);
	return 0;
}

static int Equip_Job(void *p)
{
	static char buf[QWLA_RESP_MAX];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	char err[160];
	long status = QWLA_Request("POST", "/api/me/cosmetics", (const char *)p, true, &out, NULL, err, sizeof(err));
	qwl_me_t result;
	free(p);
	memset(&result, 0, sizeof(result));
	if (status == 200 && QWLA_ParseMe(buf, &result)) {
		SDL_LockMutex(qwla_mutex);
		result.career_wins = qwla_me.career_wins;
		qwla_me = result;
		SDL_UnlockMutex(qwla_mutex);
		Act_Done(QWL_ACT_OK, "Equipped");
	}
	else {
		char e[128];
		if (status > 0) QWLA_Error(status, buf, e, sizeof(e)); else strlcpy(e, err, sizeof(e));
		Act_Done(QWL_ACT_FAILED, e);
	}
	return 0;
}

static qbool Act_Start(SDL_ThreadFunction fn, char *arg)
{
	SDL_LockMutex(qwla_mutex);
	if (act_state == QWL_ACT_BUSY) { SDL_UnlockMutex(qwla_mutex); free(arg); return false; }
	act_state = QWL_ACT_BUSY;
	act_msg[0] = '\0';
	SDL_UnlockMutex(qwla_mutex);
	if (QWLA_Submit(fn, arg)) return true;
	free(arg);
	Act_Done(QWL_ACT_FAILED, "couldn't start a request");
	return false;
}

void QWL_API_Buy(const char *id)
{
	Act_Start(Buy_Job, strdup(id));
}

void QWL_API_Equip(const char *avatar_id, const char *cover_id, const char *frame_id)
{
	qwl_me_t m;
	json_t *o;
	char *body;
	SDL_LockMutex(qwla_mutex);
	m = qwla_me;
	SDL_UnlockMutex(qwla_mutex);
	o = json_pack("{ss ss ss ss}",
	              "avatar_id", avatar_id ? avatar_id : m.avatar_id,
	              "cover_id", cover_id ? cover_id : m.cover_id,
	              "frame_id", frame_id ? frame_id : m.frame_id,
	              "title_id", m.title_id);
	body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	if (o) json_decref(o);
	if (body) {
		char *copy = strdup(body);
		free(body);
		Act_Start(Equip_Job, copy);
	}
}

qwl_act_state_t QWL_API_Action(char *msg, size_t n)
{
	qwl_act_state_t s;
	SDL_LockMutex(qwla_mutex);
	s = act_state;
	if (msg) strlcpy(msg, act_msg, n);
	SDL_UnlockMutex(qwla_mutex);
	return s;
}

void QWL_API_ActionClear(void)
{
	SDL_LockMutex(qwla_mutex);
	if (act_state != QWL_ACT_BUSY) act_state = QWL_ACT_IDLE;
	SDL_UnlockMutex(qwla_mutex);
}

// ---------------------------------------------------------------------------
