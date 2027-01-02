/*
QWLeague screen — over the game: who's talking in voice.

Over the game, the screen down (the engine's overlay hook: qwl_screen.c's
Menu_QWLeague_DrawOverlay), with voice on (and qwl_voice_hud): a pill for
everyone in your channel who's talking right now — you among them while
you're going out — and a standing line when you're muted, deafened or voice is
reconnecting, so a silent mic is never a mystery mid-fight. They stack in the
HUD's "voice" element (hud_voice_*: the HUD editor, or dragged on SETTINGS'
VOICE), from its top, or up from its foot low on the screen; in the HUD editor
a made-up team fills it, to be placed. On the
screen or over the game, someone coming into your channel or going sounds a
cue, as does your own coming in or leaving (who's there as you come in,
or your coming back after a drop, doesn't); qwl_mock voice's too (its bar's
LEAVE / JOIN, 5's teammate coming and going).

The voice itself: engine/qwl_voice.c; everything about it: the Voice Lab
(pages/qwl_page_settings_voicelab.c).
*/

#include "qwl_menu.h"
#include "qwl_match.h"
#include "qwl_voice.h"

#define VH_PILL_H  34
#define VH_LINE_H  26
#define VH_GAP     6
#define VH_W       240
#define VH_H       (VOICE_HUD_ROWS * (VH_PILL_H + VH_GAP) - VH_GAP)   // the element's room (more run on past it)
#define VH_ROSTER_EVERY 0.25   // who's who on the game server, told to voice this often (seconds)
#define VH_CUE_GAP 0.25  // a join's or leave's cue: one at most this often (a burst of them: one cue)

TRANSIENT static int    vh_uids[QWL_VOICE_PEERS];   // who else was in your channel last frame (their user ids)...
TRANSIENT static int    vh_n = -1;                  // ...how many (-1: you weren't in it: who's there as you come in is no news)
TRANSIENT static double vh_cue_at = -10;            // the last cue (curtime)
TRANSIENT static int    vh_self = -1;               // you in voice: 1 in, 0 out (-1: not looked yet)

// The element's box and where in it the next row goes.
typedef struct {
	qwl_rect_t box;
	float side;   // a row narrower than the box: 0 at its left, 1 its right, by the side of the screen it's on
	qbool up;     // low on the screen: from its foot up
	float y;      // the next row's top (up: its foot)
} vh_stack_t;

// The next row, w x h.
static qwl_rect_t VoiceHud_Row(vh_stack_t *s, float w, float h)
{
	float y = s->up ? s->y - h : s->y;
	s->y = s->up ? y - VH_GAP : y + h + VH_GAP;
	return Rect(s->box.x + (s->box.w - w) * s->side, y, w, h);
}

static void VoiceHud_Pill(vh_stack_t *s, const char *name, float level, qbool me)
{
	qwl_rect_t r = VoiceHud_Row(s, VH_W, VH_PILL_H);
	qwl_text_t t = TS(F_DISPLAY, 14, 0.02f, COL_WHITE);
	float cx = r.x + VH_PILL_H / 2, cy = r.y + VH_PILL_H / 2;
	UI_Card(r, COL_BG);
	UI_Circle(cx, cy, VH_PILL_H / 2 - 4 + 3 * level, COL_WIN);
	UI_Circle(cx, cy, VH_PILL_H / 2 - 7, me ? COL_ACCENT : COL_SURFACE_3);
	UI_TextFit(r.x + VH_PILL_H + 8, cy - UI_CapHeight(t) / 2, t, VH_W - VH_PILL_H - 16, name);
}

// A standing line (connecting, muted ...)
static void VoiceHud_Line(vh_stack_t *s, const char *text, color_t c)
{
	qwl_text_t t = TLabel(10, c);
	qwl_rect_t r = VoiceHud_Row(s, UI_TextWidth(t, text) + 28, VH_LINE_H);
	UI_Card(r, COL_BG);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, text);
}

qbool VoiceHud_Up(void)
{
	return qwl_voice_hud.integer && (QWL_Voice_Active() || QWL_Voice_HudPlacing());
}

qbool VoiceHud_Spot(qwl_voice_spot_t *spot)
{
	return QWL_Voice_HudSpot(VH_W / CW, VH_H / CH, spot);
}

// Voice as it is: its standing lines, then who's talking.
static void VoiceHud_Live(vh_stack_t *s)
{
	qwl_voice_status_t st;
	int i;

	QWL_Voice_Status(&st);
	if (st.state == QWL_VOICE_LOST || st.state == QWL_VOICE_CONNECTING || st.state == QWL_VOICE_TICKET)
		VoiceHud_Line(s, "VOICE  -  CONNECTING", COL_GOLD);
	else if (st.state == QWL_VOICE_FAILED) VoiceHud_Line(s, "VOICE  -  OFFLINE", COL_LOSS);
	if (qwl_voice_deafen.integer) VoiceHud_Line(s, "DEAFENED", COL_LOSS);
	else if (qwl_voice_mute.integer) VoiceHud_Line(s, "MIC MUTED", COL_LOSS);
	for (i = 0; i < st.npeers; i++) {
		const qwl_voice_peer_t *p = &st.peers[i];
		if (p->talking && !strcmp(p->channel, st.channel)) VoiceHud_Pill(s, p->name, p->level, p->me);
	}
}

void VoiceHud_Draw(void)
{
	qwl_voice_spot_t at;
	vh_stack_t s;
	float mid, old;
	int i;

	if (!VoiceHud_Spot(&at)) return;
	mid = at.x + at.w / 2;
	s.box = Rect(at.x * CW, at.y * CH, VH_W, VH_H);
	s.side = mid < 1 / 3.0f ? 0 : mid > 2 / 3.0f ? 1 : 0.5f;
	s.up = at.y + at.h / 2 > 0.5f;
	s.y = s.up ? s.box.y + s.box.h : s.box.y;
	old = PushAlpha(at.alpha);
	if (QWL_Voice_HudPlacing()) {
		for (i = 0; i < VOICE_HUD_ROWS; i++) VoiceHud_Pill(&s, va("Player %d", i + 1), 0, i == 0);
	}
	else VoiceHud_Live(&s);
	PopAlpha(old);
}

// Whether uid is among n of ids.
static qbool VoiceHud_Has(const int *ids, int n, int uid)
{
	int i;
	for (i = 0; i < n; i++) if (ids[i] == uid) return true;
	return false;
}

// Your own way in or out: a cue as you come in (not back after a drop) or
// leave. Whether it sounded one.
static qbool VoiceHud_Self(qwl_voice_state_t state)
{
	qbool on = state == QWL_VOICE_ON, out = state == QWL_VOICE_OFF || state == QWL_VOICE_FAILED;
	qwl_snd_t cue = on && vh_self == 0 ? QWL_SND_VOICE_JOIN : QWL_SND_VOICE_LEAVE;
	qbool sound = (on && vh_self == 0) || (out && vh_self == 1 && state == QWL_VOICE_OFF);
	if (vh_self < 0) vh_self = on ? 1 : 0;   // (first look: where you stand isn't news)
	else if (on) vh_self = 1;
	else if (out) vh_self = 0;
	if (!sound) return false;
	Sound_Play(cue);
	vh_cue_at = curtime;
	return true;
}

// The slot's player on the end of peers (n so far): the match's p, or, not
// known which of them it is (NULL), by their name in the game, under a user
// id no account has. The new count.
static int VoiceHud_Put(qwl_voice_gpeer_t *peers, int n, int slot, const qwl_mm_player_t *p)
{
	if (n >= QWL_VOICE_PEERS) return n;
	peers[n].slot = slot;
	peers[n].uid = p ? p->user_id : -(slot + 1);
	peers[n].me = p && p->me;
	strlcpy(peers[n].name, p ? p->name : QwPlain(cl.players[slot].name), sizeof(peers[n].name));
	return n + 1;
}

// Your side of the match mm in the game, into peers: how many. Each is in the
// slot that's theirs (Match_SlotPlayer). One with none (a server that doesn't
// say whose account is whose, a nick in the game) is the one slot of your
// team's left over; with more than one left, they're listed by their names in
// the game.
static int VoiceHud_Side(const qwl_mm_t *mm, qwl_voice_gpeer_t *peers)
{
	const qwl_mm_player_t *in[MAX_CLIENTS], *unfound = NULL;   // in: who's in each slot
	qbool taken[MAX_CLIENTS] = { false };
	int left[MAX_CLIENTS], nleft = 0, nunfound = 0, n = 0, i;
	char team[MAX_INFO_KEY];

	for (i = 0; i < MAX_CLIENTS; i++) in[i] = Match_SlotPlayer(mm, i);
	for (i = 0; i < mm->n_players; i++) {
		const qwl_mm_player_t *p = &mm->players[i];
		int slot = 0;
		if (p->team != mm->my_team) continue;
		while (slot < MAX_CLIENTS && in[slot] != p) slot++;
		if (slot == MAX_CLIENTS) {
			unfound = p;
			nunfound++;
			continue;
		}
		taken[slot] = true;
		n = VoiceHud_Put(peers, n, slot, p);
	}
	strlcpy(team, Info_ValueForKey(cl.players[cl.playernum].userinfo, "team"), sizeof(team));   // (a copy: it hands back rotating buffers)
	for (i = 0; i < MAX_CLIENTS; i++) {
		player_info_t *pi = &cl.players[i];   // (Info_ValueForKey takes no const)
		if (!taken[i] && pi->name[0] && !pi->spectator && !strcmp(Info_ValueForKey(pi->userinfo, "team"), team)) left[nleft++] = i;
	}
	for (i = 0; i < nleft; i++) n = VoiceHud_Put(peers, n, left[i], nleft == 1 && nunfound == 1 ? unfound : NULL);
	return n;
}

// Who your team is on the game server, told to voice (it knows slots, we know
// accounts), for as long as voice is open for the match (the minute after its
// series too). Main thread.
static void VoiceHud_Roster(void)
{
	static qwl_mm_t mm;   // (large: not on the stack)
	static double at;
	qwl_voice_gpeer_t peers[QWL_VOICE_PEERS];
	int match = QWL_Voice_Match(NULL), n = 0;

	if (curtime - at < VH_ROSTER_EVERY) return;
	at = curtime;
	if (match > 0 && cls.state == ca_active && cl.teamplay && !cl.spectator && cl.playernum >= 0 && cl.playernum < MAX_CLIENTS) {
		QWL_API_Matchmaking(&mm);
		if (mm.session_id == match) n = VoiceHud_Side(&mm, peers);
	}
	QWL_Voice_SetGameRoster(peers, n);
}

void VoiceHud_Think(void)
{
	qwl_voice_status_t st;
	int now[QWL_VOICE_PEERS], n = 0, i, came = 0, went = 0;

	VoiceHud_Roster();
	if (!MatchVoice_MockPeers(&st)) {   // (qwl_mock voice's, while it's on)
		if (QWL_Voice_Active()) QWL_Voice_Status(&st);
		else st.state = QWL_VOICE_OFF;
	}
	if (VoiceHud_Self(st.state) || st.state != QWL_VOICE_ON) {   // (connecting, or dropped: who's there when it's back isn't news)
		vh_n = -1;
		return;
	}
	for (i = 0; i < st.npeers && n < QWL_VOICE_PEERS; i++) {
		if (!st.peers[i].me && !strcmp(st.peers[i].channel, st.channel)) now[n++] = st.peers[i].uid;
	}
	if (vh_n >= 0) {
		for (i = 0; i < n; i++) came += !VoiceHud_Has(vh_uids, vh_n, now[i]);
		for (i = 0; i < vh_n; i++) went += !VoiceHud_Has(now, n, vh_uids[i]);
	}
	memcpy(vh_uids, now, n * sizeof(now[0]));
	vh_n = n;
	if ((!came && !went) || curtime - vh_cue_at < VH_CUE_GAP) return;
	Sound_Play(came ? QWL_SND_VOICE_JOIN : QWL_SND_VOICE_LEAVE);
	vh_cue_at = curtime;
}
