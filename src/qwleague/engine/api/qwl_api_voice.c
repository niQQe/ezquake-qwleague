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
		// a ticket too long for its buffer would be cut, and the relay would refuse it as forged; the
		// host is resolved and sent to: letters, digits, '.' and '-' only (c-standard §12)
		if (QWLA_Chars(t.host, ".-") && json_string_length(json_object_get(root, "host")) < sizeof(t.host) && t.ticket[0]
		    && json_string_length(json_object_get(root, "ticket")) < sizeof(t.ticket)
		    && t.port > 0 && t.port <= 65535 && B64Decode(key, t.key, sizeof(t.key)) == 16) {
			t.state = QWL_VTICKET_READY;
		}
		else {
			strlcpy(t.error, "The voice server's answer didn't make sense.", sizeof(t.error));
		}
		json_decref(root);
	}
	else if (status > 0) {
		QWLA_Error(status, buf, t.error, sizeof(t.error));
	}
	else {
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
	free(req);
	return 0;
}

// The request's JSON into dst: a match's voice, or the Voice Lab's room.
// False: none could be made (out of memory, or more than dst holds).
static qbool VoiceTicket_Body(int session_id, char *dst, size_t n)
{
	json_t *o = session_id > 0 ? json_pack("{si}", "session_id", session_id) : json_pack("{ss}", "room", "lab");
	char *body = o ? json_dumps(o, JSON_COMPACT) : NULL;
	qbool ok = body && strlcpy(dst, body, n) < n;
	if (o) json_decref(o);
	free(body);
	return ok;
}

// No ticket for session_id, and why (an answer still on its way for an
// earlier ask: dropped). Main thread.
static void VoiceTicket_Failed(int session_id, const char *why)
{
	SDL_LockMutex(qwla_mutex);
	++vticket_seq;
	vticket.session_id = session_id;
	vticket.state = QWL_VTICKET_FAILED;
	strlcpy(vticket.error, why, sizeof(vticket.error));
	vticket.gen++;
	SDL_UnlockMutex(qwla_mutex);
}

void QWL_API_VoiceTicket(int session_id)
{
	vticket_req_t *req = (vticket_req_t *)malloc(sizeof(*req));   // (the job's, freed on its worker: malloc's)
	if (!req || !VoiceTicket_Body(session_id, req->body, sizeof(req->body))) {
		free(req);
		VoiceTicket_Failed(session_id, "The client couldn't ask for voice. Try again.");
		return;
	}
	req->session_id = session_id;
	SDL_LockMutex(qwla_mutex);
	req->seq = ++vticket_seq;
	vticket_sess = qwla_session_gen;
	vticket.state = QWL_VTICKET_BUSY;
	vticket.session_id = session_id;
	vticket.gen++;
	SDL_UnlockMutex(qwla_mutex);
	if (!QWLA_Submit(VoiceTicket_Job, req)) {
		free(req);
		VoiceTicket_Failed(session_id, "Busy - try again.");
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
