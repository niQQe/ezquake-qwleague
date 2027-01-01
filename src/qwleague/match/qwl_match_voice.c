/*
QWLeague match — your team's voice, as the match's views show it: the voice
itself is engine/qwl_voice.c (it joins your team's room by itself once the
ready check has passed, and stays through the series).

  the bar         in / out of it (JOIN, LEAVE), your mic and your ears (mute,
                  deafen: the same as their keys), how many of your side
                  are in (how you talk: SETTINGS > VOICE); and your team's
                  Discord channel, for who'd rather talk there
  a teammate      their portrait ringed in green while they talk (a thin line,
                  its frame's shape), a badge in its corner: their voice as
                  bars while they talk, else in voice, muted, deafened, not
                  in, muted by you
  their volume    a teammate's portrait pressed: their volume and a mute, yours
                  (kept across matches, by account), an admin's server mute

The room (qwl_match_room.c: the lobby's vote, PLAY while the game's on) has
all of it, the bar a box under your side; on other pages the queue box
(qwl_menu_shell.c) has the bar, while you're in a match.
*/

#include "qwl_match_internal.h"
#include "qwl_voice.h"

#define MV_BTN       40        // the bar's buttons, square (smaller in a short bar)...
#define MV_BTN_GAP   8
#define MV_PAD       16        // ...as far in from its edges as they're tall round them, up to this (at least MV_PAD_MIN)
#define MV_PAD_MIN   8
#define MV_JOIN_W    130       // ...out of the room, JOIN VOICE in their place, this wide
#define MV_MOCK_JOIN_S 1.5f    // (mock) joining takes this long
#define MV_MOCK_CHURN_S 3.0    // (mock, churning) your last teammate in this long, then out as long
#define MV_EM_DEEP   0.78f     // the bar's emblem in the room (or failed): its colour this far toward the ground
#define MV_POP_W     280       // a teammate's panel
#define MV_POP_H     150
#define MV_RING_OFF  3         // a talker's ring: this far round the portrait's frame, its shape...
#define MV_RING_A    0.55f     // ...this strong at least, full as they're loudest
#define MV_BARS      3         // a talker's badge: their voice as bars, each this wide (of the badge)...
#define MV_BAR_W     0.13f
#define MV_BAR_GAP   0.09f     // ...this far apart...
#define MV_BAR_MIN   0.18f     // ...this tall at the quietest, up to this much more at the loudest
#define MV_BAR_RISE  0.42f
#define MV_BADGE     0.3f      // a portrait's badge, of its side

TRANSIENT static qwl_voice_status_t mv;                        // this frame's...
TRANSIENT static double mv_at;                                 // ...(UI_Now it was read)
TRANSIENT static int mv_uid[QWL_MM_PLAYERS];                    // who each portrait is (by its roster slot)
TRANSIENT static qwl_rect_t mv_face[QWL_MM_PLAYERS];
TRANSIENT static int mv_open = -1;                             // the portrait whose panel is up (-1 none)
TRANSIENT static qwl_rect_t mv_track;                          // its slider
typedef enum { MV_MOCK_OFF, MV_MOCK_IN, MV_MOCK_OUT, MV_MOCK_JOINING } mv_mock_t;
static mv_mock_t mv_mock;                                      // qwl_mock voice (dev): your side in voice, made up, no relay (OUT: left it, the match's still on)...
static double mv_mock_joining;                                 // ...JOINING since when (UI_Now; 0: held there), in after MV_MOCK_JOIN_S...
static float mv_mock_vol[QWL_MM_PLAYERS];                       // ...each teammate's volume as you've set it, plus 1 (0: not set)...
static qbool mv_mock_mute[QWL_MM_PLAYERS];                      // ...whether you've muted them...
static qbool mv_mock_churn;                                    // ...and your last teammate dropping out and back (MV_MOCK_CHURN_S)

// ---- who's who

// The voice's status, read once a frame whoever asks first.
// qwl_mock voice's: your side in your channel — you, then one talking, one
// muted, one deafened, the rest just in — their volumes and mutes yours to
// set, as a relay's would be; churning, your last teammate gone every
// other MV_MOCK_CHURN_S.
static void MatchVoice_MockStatus(void)
{
	const qwl_roster_t *ro = Match_Roster();
	qbool gone = mv_mock_churn && fmod(UI_AnimTime(), 2 * MV_MOCK_CHURN_S) >= MV_MOCK_CHURN_S;   // (a loop: the clock the shots freeze)
	int i;
	memset(&mv, 0, sizeof(mv));
	if (mv_mock == MV_MOCK_JOINING && mv_mock_joining && UI_Now() - mv_mock_joining >= MV_MOCK_JOIN_S) mv_mock = MV_MOCK_IN;
	if (mv_mock == MV_MOCK_JOINING) mv.state = QWL_VOICE_CONNECTING;
	if (mv_mock != MV_MOCK_IN) return;   // (left it, or joining: no one heard yet, as the voice has it)
	mv.state = QWL_VOICE_ON;
	strlcpy(mv.channel, "team1", sizeof(mv.channel));
	for (i = 0; i < ro->n_us && mv.npeers < QWL_VOICE_PEERS; i++) {
		qwl_voice_peer_t *p;
		if (gone && i == ro->n_us - 1 && !ro->p[i].me) continue;
		p = &mv.peers[mv.npeers++];
		p->sid = i + 1;
		p->uid = ro->p[i].uid;
		p->me = ro->p[i].me;
		strlcpy(p->name, ro->p[i].name, sizeof(p->name));
		strlcpy(p->channel, mv.channel, sizeof(p->channel));
		p->talking = i == 1;
		p->level = p->talking ? Clamp01(0.35f + 0.3f * (float)sin(UI_AnimTime() * 7.3) + 0.25f * (float)sin(UI_AnimTime() * 13.1 + 1)
		                                 + 0.2f * (float)sin(UI_AnimTime() * 3.7 + 2)) : 0;   // (speech-like: syllables over phrases)
		p->self_mute = i == 2;
		p->self_deaf = i == 3;
		p->volume = mv_mock_vol[i] > 0 ? mv_mock_vol[i] - 1 : 1;
		p->local_mute = mv_mock_mute[i];
	}
}

static void MatchVoice_Fresh(void)
{
	if (mv_at == UI_Now()) return;
	if (mv_mock != MV_MOCK_OFF) MatchVoice_MockStatus();
	else QWL_Voice_Status(&mv);
	mv_at = UI_Now();
}

// In your match's voice, or on the way in (the mock's too): the lab's
// isn't your team's.
static qbool MatchVoice_In(void)
{
	int match = QWL_Voice_Match(NULL);
	if (mv_mock != MV_MOCK_OFF) return mv_mock == MV_MOCK_IN || mv_mock == MV_MOCK_JOINING;
	MatchVoice_Fresh();
	return match > 0 && QWL_Voice_Active() && mv.session_id == match;
}

// Your match's voice failed (refused, unreachable): its reason in mv.error.
static qbool MatchVoice_Failed(void)
{
	if (mv_mock != MV_MOCK_OFF) return false;
	MatchVoice_Fresh();
	return mv.state == QWL_VOICE_FAILED && mv.session_id == QWL_Voice_Match(NULL);
}

// A team match is on (voice is a team's: a duel has none, unless you're in
// it, qwl_voice_auto 2), or its series' minute after while you're still in
// it (your mic's live: the bar says so, and has LEAVE); the mock's.
qbool MatchVoice_Shown(void)
{
	qbool team;
	if (mv_mock != MV_MOCK_OFF) return true;
	return QWL_Voice_Match(&team) > 0 && ((team && QWL_Voice_GraceLeft() < 0) || MatchVoice_In());
}

float MatchVoice_Grace(void)
{
	return mv_mock == MV_MOCK_OFF && MatchVoice_In() ? QWL_Voice_GraceLeft() : -1;
}

float MatchVoice_Volume(float u)
{
	float v = 2 * Clamp01(u);
	if (fabsf(v - 1) < 0.06f) v = 1;   // a notch at their own volume
	return floorf(v * 100 + 0.5f) / 100;
}

void MatchVoice_Mock(qbool on)
{
	mv_mock = on ? MV_MOCK_IN : MV_MOCK_OFF;
	mv_mock_churn = false;
	mv_at = 0;
}

void MatchVoice_MockChurn(void)
{
	mv_mock = MV_MOCK_IN;
	mv_mock_churn = true;
	mv_at = 0;
}

qbool MatchVoice_MockPeers(qwl_voice_status_t *out)
{
	if (mv_mock == MV_MOCK_OFF) return false;
	MatchVoice_Fresh();
	*out = mv;
	return true;
}

void MatchVoice_MockJoining(void)
{
	mv_mock = MV_MOCK_JOINING;
	mv_mock_joining = 0;
	mv_at = 0;
}

void MatchVoice_Open(int slot)
{
	mv_open = slot;
}

void MatchVoice_Persist(qwl_persist_t *p)
{
	PERSIST(p, mv_mock);
	PERSIST(p, mv_mock_joining);
	PERSIST(p, mv_mock_vol);
	PERSIST(p, mv_mock_mute);
	PERSIST(p, mv_mock_churn);
}

static const qwl_voice_peer_t *MatchVoice_Peer(int uid, qbool me)
{
	int i;
	for (i = 0; i < mv.npeers; i++) {
		if (me ? mv.peers[i].me : uid && mv.peers[i].uid == uid) return &mv.peers[i];
	}
	return NULL;
}

// Your side, in your channel (in voice, so hearing you): how many, of how many.
static int MatchVoice_SideIn(int *of)
{
	const qwl_roster_t *ro = Match_Roster();
	int i, n = 0;
	for (i = 0; i < ro->n_us; i++) {
		const qwl_voice_peer_t *p = MatchVoice_Peer(ro->p[i].uid, ro->p[i].me);
		n += p && !strcmp(p->channel, mv.channel);
	}
	*of = ro->n_us;
	return n;
}

// A voice as bars in a tile (a talker's badge; the bar's emblem as you
// talk), centred, rising and falling with its level, each on a beat of its
// own (shuffled by who they are), so the row never repeats.
static void MatchVoice_Bars(qwl_rect_t badge, float level, int slot)
{
	static const float beat[MV_BARS] = { 7.1f, 11.3f, 8.7f };
	float b = badge.w, bw = b * MV_BAR_W, gap = b * MV_BAR_GAP, x = badge.x + (b - MV_BARS * bw - (MV_BARS - 1) * gap) / 2, cy = badge.y + b / 2;
	int i;
	for (i = 0; i < MV_BARS; i++, x += bw + gap) {
		float wob = 0.5f + 0.5f * (float)sin(UI_AnimTime() * beat[i] + slot * 1.7f + i * 2.1f);
		float h = b * (MV_BAR_MIN + MV_BAR_RISE * Clamp01(level) * (0.45f + 0.55f * wob));
		UI_Card(Rect(x, cy - h / 2, bw, h), COL_WHITE);
	}
}

// ---- the bar

// Your team's Discord channel (QWL_API_OpenDiscord's), when the match has one
// for you; "" none (the mock's: none to open, its button there all the same).
static const char *MatchVoice_Discord(void)
{
	const qwl_mm_t *mt = Match_Session();
	return mt ? mt->discord : "";
}

// The bar's buttons, btn square, from its right edge rx leftward, at by: in
// the room (or joining) the way out, your ears, your mic; out of it the way
// in (failed: again); then your team's Discord channel. Returns their left.
static float MatchVoice_Buttons(float rx, float by, float btn, qbool in, qbool failed)
{
	if (in) {
		float bx = rx - 3 * btn - 2 * MV_BTN_GAP;
		UI_IconButton(HIT_MV_MIC, Rect(bx, by, btn, btn), qwl_voice_mute.integer ? "icon-mic-off" : "icon-mic",
		              qwl_voice_mute.integer ? COL_LOSS : mv.transmitting ? COL_WIN : COL_SURFACE_3, COL_WHITE);
		UI_IconButton(HIT_MV_EARS, Rect(bx + btn + MV_BTN_GAP, by, btn, btn),
		              qwl_voice_deafen.integer ? "icon-headset-off" : "icon-headset",
		              qwl_voice_deafen.integer ? COL_LOSS : COL_SURFACE_3, COL_WHITE);
		UI_IconButton(HIT_MV_JOIN, Rect(bx + 2 * (btn + MV_BTN_GAP), by, btn, btn), "icon-voice-leave", COL_SURFACE_3, COL_LOSS);
		if (UI_Hover() == HIT_MV_MIC) UI_Tooltip(qwl_voice_mute.integer ? "Unmute your mic" : "Mute your mic");
		if (UI_Hover() == HIT_MV_EARS) UI_Tooltip(qwl_voice_deafen.integer ? "Hear your team again" : "Deafen: hear no one, and go quiet");
		if (UI_Hover() == HIT_MV_JOIN) UI_Tooltip("Leave team voice");
		rx = bx;
	}
	else {
		UI_Button(HIT_MV_JOIN, Rect(rx - MV_JOIN_W, by, MV_JOIN_W, btn), BTN_PRIMARY, failed ? "TRY AGAIN" : "JOIN VOICE", 0);
		rx -= MV_JOIN_W;
	}
	if (mv_mock != MV_MOCK_OFF || MatchVoice_Discord()[0]) {
		rx -= btn + MV_BTN_GAP;
		UI_IconButton(HIT_MV_DISCORD, Rect(rx, by, btn, btn), "icon-discord", COL_DISCORD, COL_WHITE);
		if (UI_Hover() == HIT_MV_DISCORD)
			UI_Tooltip(in ? "Talk on Discord instead (leaves this voice)" : "Join your team's channel on Discord");
	}
	return rx;
}

// The bar: an emblem, TEAM VOICE and how it stands under it; at its right,
// in the room, your mic, your ears and the way out; out of it, the way in;
// beside them, your team's Discord channel (MatchVoice_Buttons).
//   in       the emblem green (your voice going out: its level, as bars),
//            how many of your side are in
//   joining  the spinner in the emblem, CONNECTING (the buttons: you can leave)
//   out      the emblem grey, NOT IN THE ROOM, JOIN VOICE
//   failed   the emblem red, why, TRY AGAIN
void MatchVoice_Bar(qwl_rect_t r)
{
	qbool in, on, failed;
	qwl_text_t tt = THead(17, COL_WHITE), st = TLabel(10, COL_FG_2);
	float pad = bound((float)MV_PAD_MIN, (r.h - MV_BTN) / 2, (float)MV_PAD), btn = min((float)MV_BTN, r.h - 2 * pad);   // the same padding all round
	float cy = r.y + r.h / 2, x = r.x + pad, rx = r.x + r.w - pad, by = cy - btn / 2, ty;
	qwl_rect_t em = Rect(x, cy - btn / 2, btn, btn);
	const char *sub;
	int of, n;

	MatchVoice_Fresh();
	failed = MatchVoice_Failed();   // (the reason, and TRY AGAIN in place of its buttons)
	in = MatchVoice_In() && !failed;
	on = in && mv.state == QWL_VOICE_ON;
	tt.track = 0.04f; st.track = 0.25f;
	UI_Box(r, COL_ROW);

	// the emblem: how it stands at a glance
	if (on) {
		UI_Card(em, mv.transmitting ? COL_WIN : HexMix(QWL_HEX_WIN, QWL_HEX_BG, MV_EM_DEEP));
		if (mv.transmitting) MatchVoice_Bars(em, mv.mic_level, 0);
		else UI_PicTint(RCentered(em, btn * 0.5f, btn * 0.5f), "icon-headset", COL_WIN, 1.0f);
	}
	else if (in) {   // joining
		UI_Card(em, COL_SURFACE_3);
		Draw_Spinner(em.x + btn / 2, cy, btn * 0.28f);
	}
	else {
		UI_Card(em, failed ? HexMix(QWL_HEX_LOSS, QWL_HEX_BG, MV_EM_DEEP) : COL_SURFACE_3);
		UI_PicTint(RCentered(em, btn * 0.5f, btn * 0.5f), failed ? "icon-alert" : "icon-headset-off", failed ? COL_LOSS : COL_FG_2, 1.0f);
	}
	x = em.x + btn + 12;

	rx = MatchVoice_Buttons(rx, by, btn, in, failed);

	// TEAM VOICE, how it stands under it
	if (on) {
		n = MatchVoice_SideIn(&of);
		sub = va("%d OF %d IN", n, of);
		st.color = COL_WIN;
	}
	else if (in) { sub = "CONNECTING..."; st.color = COL_GOLD; }
	else if (failed) { sub = mv.error[0] ? mv.error : "COULDN'T CONNECT"; st.color = COL_LOSS; }
	else sub = "NOT IN THE ROOM";
	ty = cy - (UI_CapHeight(tt) + 8 + UI_CapHeight(st)) / 2;
	UI_TextFit(x, ty, tt, rx - 12 - x, "TEAM VOICE");
	ty += UI_CapHeight(tt) + 8;
	UI_TextFit(x, ty, st, rx - 12 - x, UI_Upper(sub));
}

// ---- a teammate's portrait

// Your side's portrait in roster slot `slot`, while you're in voice: a thin
// green ring round its frame as they talk, a badge in its corner (their voice
// as bars, else how they stand: not in, deafened, muted, muted by you); a
// teammate's pressed, their volume (MatchVoice_Popup).
void MatchVoice_Face(qwl_rect_t face, int slot)
{
	const qwl_roster_t *ro = Match_Roster();
	const qwl_voice_peer_t *p;
	float b = face.w * MV_BADGE;
	qwl_rect_t badge = Rect(face.x + face.w - b * 0.8f, face.y + face.h - b * 0.8f, b, b);
	const char *icon = "icon-mic";
	color_t fill = COL_SURFACE_3, ink = COL_WHITE;
	qbool talking = false;

	if (slot < 0 || slot >= ro->n_us || slot >= QWL_MM_PLAYERS || !MatchVoice_In()) return;   // your side, while you're in voice
	MatchVoice_Fresh();
	p = MatchVoice_Peer(ro->p[slot].uid, ro->p[slot].me);
	mv_uid[slot] = ro->p[slot].uid;
	mv_face[slot] = face;

	if (p && p->talking && !p->local_mute)   // a thin ring round the frame, its shape, brighter as they're louder
		UI_NineSliceTint(RInset(face, -MV_RING_OFF), MatchFx_KitRadius(face) + MV_RING_OFF, "rim-white", COL_WIN, MV_RING_A + (1 - MV_RING_A) * Clamp01(p->level));
	if (!p || strcmp(p->channel, mv.channel)) { icon = "icon-voice-leave"; ink = COL_FG_2; fill = COL_ROW; }   // not in (or not hearing you)
	else if (p->self_deaf) { icon = "icon-headset-off"; fill = COL_LOSS; }
	else if (p->self_mute || p->srv_mute) { icon = "icon-mic-off"; fill = COL_LOSS; }
	else if (p->local_mute) { icon = "icon-mic-off"; fill = COL_FG_FAINT; }   // muted by you
	else if (p->talking) { fill = COL_WIN; talking = true; }
	UI_Circle(badge.x + b / 2, badge.y + b / 2, b / 2 + 2, COL_BG);
	UI_Circle(badge.x + b / 2, badge.y + b / 2, b / 2, fill);
	if (talking) MatchVoice_Bars(badge, p->level, slot);   // talking: their voice, not the mic
	else UI_PicTint(RCentered(badge, b * 0.6f, b * 0.6f), icon, ink, 1.0f);
	if (p && !p->me) {   // a teammate in voice: pressed, their volume
		UI_Region(HIT_MV_FACE0 + slot, face);
		if (UI_Hover() == HIT_MV_FACE0 + slot) UI_Tooltip(va("%s: their volume", QwPlain(ro->p[slot].name)));
	}
}

// ---- their volume

void MatchVoice_Popup(void)
{
	const qwl_roster_t *ro = Match_Roster();
	const qwl_voice_peer_t *p;
	qwl_rect_t r, f;
	float x, y;

	MatchVoice_Fresh();
	if (mv_open < 0 || mv_open >= ro->n_us || !(p = MatchVoice_Peer(mv_uid[mv_open], false))) {
		mv_open = -1;
		return;
	}
	f = mv_face[mv_open];
	r = Rect(f.x + f.w + 16, f.y + f.h / 2 - MV_POP_H / 2, MV_POP_W, mv.admin ? MV_POP_H + 44 : MV_POP_H);
	UI_Region(HIT_MV_BACK, Rect(0, 0, CW, CH));   // outside it: closes it
	UI_Drop(r, 18, 0.7f);
	UI_Box(r, COL_ROW_HOT);
	UI_Region(HIT_MV_POPUP, r);
	x = r.x + 20;
	y = r.y + 20;
	UI_TextFit(x, y + 4, TS(F_DISPLAY, 18, 0.02f, COL_WHITE), r.w - 40, QwPlain(ro->p[mv_open].name));
	y += 38;
	UI_TextAt(x, y, TLabel(9, COL_FG_2), va("THEIR VOLUME  %d%%", (int)(p->volume * 100 + 0.5f)));
	mv_track = Rect(x, y + 16, r.w - 40, 6);
	UI_SliderTrack(mv_track, p->volume / 2, UI_Hover() == HIT_MV_VOL, p->local_mute);
	UI_Region(HIT_MV_VOL, Rect(mv_track.x - 10, mv_track.y - 12, mv_track.w + 20, 30));
	y += 40;
	UI_Button(HIT_MV_PMUTE, Rect(x, y, r.w - 40, 36), p->local_mute ? BTN_PRIMARY : BTN_DANGER, p->local_mute ? "UNMUTE" : "MUTE FOR ME", 0);
	if (mv.admin) UI_Button(HIT_MV_SMUTE, Rect(x, y + 44, r.w - 40, 36), p->srv_mute ? BTN_PRIMARY : BTN_DANGER, p->srv_mute ? "SERVER UNMUTE" : "SERVER MUTE", 0);
}

static void MatchVoice_VolumeAt(void)
{
	float v = MatchVoice_Volume((qwl_ui.mx - mv_track.x) / mv_track.w);
	if (mv_open < 0) return;
	if (mv_mock != MV_MOCK_OFF) mv_mock_vol[mv_open] = v + 1;
	else QWL_Voice_PeerVolume(mv_uid[mv_open], v);
}

// ---- pressed

// Your team's Discord channel instead: opened in its app, and out of your
// match's voice here, in the room or not yet, the game server's too (your
// mic's live in one place, not two); JOIN VOICE is the way back.
static void MatchVoice_ToDiscord(void)
{
	if (mv_mock != MV_MOCK_OFF) {
		mv_mock = MV_MOCK_OUT;
		mv_at = 0;
		return;
	}
	QWL_API_OpenDiscord(MatchVoice_Discord());
	QWL_Voice_Leave();
}

qbool MatchVoice_Click(int id)
{
	const qwl_voice_peer_t *p = mv_open >= 0 ? MatchVoice_Peer(mv_uid[mv_open], false) : NULL;
	int match;
	switch (id) {
		case HIT_MV_JOIN:
			match = QWL_Voice_Match(NULL);
			if (mv_mock != MV_MOCK_OFF) {   // the mock's: out of it (the bar stays: JOIN), or back in by way of joining, as the voice's
				mv_mock = mv_mock == MV_MOCK_OUT ? MV_MOCK_JOINING : MV_MOCK_OUT;
				mv_mock_joining = UI_Now();
				mv_at = 0;
			}
			else if (MatchVoice_In() && !MatchVoice_Failed()) QWL_Voice_Leave();
			else if (match) QWL_Voice_JoinSession(match);   // in, or again after a failure (TRY AGAIN)
			break;
		case HIT_MV_DISCORD: MatchVoice_ToDiscord(); break;
		case HIT_MV_MIC: Cvar_SetValue(&qwl_voice_mute, !qwl_voice_mute.integer); return true;     // (it ticks by itself)
		case HIT_MV_EARS: Cvar_SetValue(&qwl_voice_deafen, !qwl_voice_deafen.integer); return true;
		case HIT_MV_VOL: MatchVoice_VolumeAt(); return true;
		case HIT_MV_PMUTE:
			if (p && mv_mock != MV_MOCK_OFF) mv_mock_mute[mv_open] = !p->local_mute;
			else if (p) QWL_Voice_PeerMute(p->uid, !p->local_mute);
			break;
		case HIT_MV_SMUTE: if (p) QWL_Voice_Admin(p->sid, QWL_VOICE_ADMIN_MUTE); break;
		case HIT_MV_POPUP: return true;
		case HIT_MV_BACK: mv_open = -1; break;
		default:
			if (id < HIT_MV_FACE0 || id > HIT_MV_FACE_LAST) return false;
			mv_open = mv_open == id - HIT_MV_FACE0 ? -1 : id - HIT_MV_FACE0;
			break;
	}
	Sound_Play(QWL_SND_TICK);
	return true;
}

// their volume follows the pointer while the button's down
void MatchVoice_Mouse(const mouse_state_t *ms)
{
	if (ms->buttons[1] && UI_Hover() == HIT_MV_VOL) MatchVoice_VolumeAt();
}
