/*
QWLeague API client: voice — a ticket for the voice relay (a room you may
join, and the key the relay will expect). The client's shape and the shared machinery:
qwl_api_internal.h; voice itself: qwl_voice.c.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"

static qwl_voice_ticket_t vticket;   // qwla_mutex...
static int vticket_seq;              // ...the latest request's number: only its answer lands...
static int vticket_sess;             // ...and the account it's for (qwla_session_gen)

static int B64Decode(const char *s, unsigned char *out, int cap)
{
	static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	int n = 0, bits = 0;
	unsigned acc = 0;
	for (; *s && *s != '='; s++) {
		const char *p = strchr(a, *s);
		if (!p) return -1;
		acc = (acc << 6 | (unsigned)(p - a)) & 0xffffff;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			if (n >= cap) return -1;
			out[n++] = (unsigned char)(acc >> bits);
		}
	}
	return n;
}

typedef struct {
	int session_id;   // what this request is for: its answer is labelled with it, not with whatever was asked since
	int seq;          // vticket_seq when asked
	char body[64];
} vticket_req_t;

static int VoiceTicket_Job(void *p)
{
	vticket_req_t *req = (vticket_req_t *)p;
	char buf[4096], err[160], key[64];
	qwla_buf_t out = { buf, 0, sizeof(buf) };
	qwl_voice_ticket_t t;
	long status = QWLA_Request("POST", "/api/voice/join", req->body, true, &out, NULL, err, sizeof(err));
	json_t *root = status == 200 ? json_loads(buf, 0, NULL) : NULL;

	memset(&t, 0, sizeof(t));
	t.session_id = req->session_id;
	t.state = QWL_VTICKET_FAILED;
	if (root) {
		QWLA_CopyStr(root, "host", t.host, sizeof(t.host));
		QWLA_CopyStr(root, "ticket", t.ticket, sizeof(t.ticket));
		QWLA_CopyStr(root, "key", key, sizeof(key));
		t.port = QWLA_JInt(root, "port");
		// a ticket too long for its buffer would be cut, and the relay would refuse it as forged
		if (t.host[0] && t.ticket[0] && json_string_length(json_object_get(root, "ticket")) < sizeof(t.ticket)
		    && t.port > 0 && t.port <= 65535 && B64Decode(key, t.key, sizeof(t.key)) == 16) {
			t.state = QWL_VTICKET_READY;
		} else {
			strlcpy(t.error, "The voice server's answer didn't make sense.", sizeof(t.error));
		}
		json_decref(root);
	} else if (status > 0) {
		QWLA_Error(status, buf, t.error, sizeof(t.error));
	} else {
		strlcpy(t.error, err, sizeof(t.error));
	}
	SDL_LockMutex(qwla_mutex);
	if (req->seq == vticket_seq) {   // not overtaken by a later request (the API's workers finish in any order)
		if (vticket_sess != qwla_session_gen) {   // asked for by an account since gone: not this one's to join with
			memset(&t, 0, sizeof(t));
			t.session_id = req->session_id;
			t.state = QWL_VTICKET_FAILED;
			strlcpy(t.error, "You signed out.", sizeof(t.error));
		}
		t.gen = vticket.gen + 1;
		vticket = t;
	}
	SDL_UnlockMutex(qwla_mutex);
	Q_free(req);
	return 0;
}

void QWL_API_VoiceTicket(int session_id)
{
	vticket_req_t *req = (vticket_req_t *)Q_malloc(sizeof(*req));
	req->session_id = session_id;
	if (session_id > 0) snprintf(req->body, sizeof(req->body), "{\"session_id\":%d}", session_id);
	else strlcpy(req->body, "{\"room\":\"lab\"}", sizeof(req->body));
	SDL_LockMutex(qwla_mutex);
	req->seq = ++vticket_seq;
	vticket_sess = qwla_session_gen;
	vticket.state = QWL_VTICKET_BUSY;
	vticket.session_id = session_id;
	vticket.gen++;
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_Submit(VoiceTicket_Job, req)) {
		Q_free(req);
		SDL_LockMutex(qwla_mutex);
		vticket.state = QWL_VTICKET_FAILED;
		strlcpy(vticket.error, "Busy - try again.", sizeof(vticket.error));
		vticket.gen++;
		SDL_UnlockMutex(qwla_mutex);
	}
}

qwl_voice_ticket_t QWL_API_VoiceTicketResult(void)
{
	qwl_voice_ticket_t t;
	SDL_LockMutex(qwla_mutex);
	t = vticket;
	SDL_UnlockMutex(qwla_mutex);
	return t;
}
