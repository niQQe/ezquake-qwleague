/*
QWLeague API client: the public interface's part for voice: a ticket for the
relay (qwl_api_voice.c). Part of qwl_api.h, which includes it (after what it
needs): include that, not this.
*/
#ifndef QWL_API_VOICE_H
#define QWL_API_VOICE_H

#ifndef QWL_API_H
#error "qwl_api_voice.h is a part of qwl_api.h: include that"
#endif

// ---- voice (qwl_api_voice.c; voice itself: qwl_voice.h)

typedef enum { QWL_VTICKET_NONE, QWL_VTICKET_BUSY, QWL_VTICKET_READY, QWL_VTICKET_FAILED } qwl_vticket_state_t;
typedef struct {
	qwl_vticket_state_t state;
	int gen;                    // bumped on every change
	int session_id;             // what was asked for: 0 the lab
	char host[128];             // host, ticket, key: qwlv_join_t's sizes (qwl_voice_internal.h; asserted in qwl_voice.c)
	int port;
	char ticket[1024 + 1];      // QWLV_TICKET_MAX + 1
	unsigned char key[16];
	char error[128];
} qwl_voice_ticket_t;
// A ticket for the lab (0) or a match; its answer as QWL_API_VoiceTicketResult.
void QWL_API_VoiceTicket(int session_id);
qwl_voice_ticket_t QWL_API_VoiceTicketResult(void);

#endif
