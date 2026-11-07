/*
QWLeague screen — over the game: who's talking in voice.

The engine's overlay hook (cl_screen.c) calls Menu_QWLeague_DrawOverlay while
the screen is down; with voice on (and qwl_voice_hud) it draws, down the left,
a pill for everyone in your channel who's talking right now — you among them
while you're going out — and a standing line when you're muted, deafened or
voice is reconnecting, so a silent mic is never a mystery mid-fight.

The voice itself: engine/qwl_voice.c; everything about it: the Voice Lab
(pages/qwl_page_settings_voicelab.c).
*/

#include "qwl_menu.h"
#include "qwl_voice.h"

#define VH_PILL_H  34
#define VH_LINE_H  26
#define VH_GAP     6
#define VH_W       240

static void VoiceHud_Pill(float x, float y, const char *name, float level, qbool me)
{
	qwl_rect_t r = Rect(x, y, VH_W, VH_PILL_H);
	qwl_text_t t = TS(F_DISPLAY, 14, 0.02f, COL_WHITE);
	float cx = x + VH_PILL_H / 2, cy = y + VH_PILL_H / 2;
	UI_Card(r, COL_BG);
	UI_Circle(cx, cy, VH_PILL_H / 2 - 4 + 3 * level, COL_WIN);
	UI_Circle(cx, cy, VH_PILL_H / 2 - 7, me ? COL_ACCENT : COL_SURFACE_3);
	UI_TextFit(x + VH_PILL_H + 8, cy - UI_CapHeight(t) / 2, t, VH_W - VH_PILL_H - 16, name);
}

// A standing line (connecting, muted ...); where the next thing goes.
static float VoiceHud_Line(float x, float y, const char *text, color_t c)
{
	qwl_text_t t = TLabel(10, c);
	qwl_rect_t r = Rect(x, y, UI_TextWidth(t, text) + 28, VH_LINE_H);
	UI_Card(r, COL_BG);
	UI_TextBox(r, t, HA_CENTER, VA_MIDDLE, text);
	return y + VH_LINE_H + VH_GAP;
}

void Menu_QWLeague_DrawOverlay(void)
{
	qwl_voice_status_t st;
	float x, y;
	int i;

	if (!QWL_Voice_Active() || !qwl_voice_hud.integer) return;
	QWL_Voice_Status(&st);
	UI_BeginFrame();
	x = 24;
	y = CH * 0.34f;
	if (st.state == QWL_VOICE_LOST || st.state == QWL_VOICE_CONNECTING || st.state == QWL_VOICE_TICKET) y = VoiceHud_Line(x, y, "VOICE  -  CONNECTING", COL_GOLD);
	else if (st.state == QWL_VOICE_FAILED) y = VoiceHud_Line(x, y, "VOICE  -  OFFLINE", COL_LOSS);
	if (qwl_voice_deafen.integer) y = VoiceHud_Line(x, y, "DEAFENED", COL_LOSS);
	else if (qwl_voice_mute.integer) y = VoiceHud_Line(x, y, "MIC MUTED", COL_LOSS);
	for (i = 0; i < st.npeers; i++) {
		const qwl_voice_peer_t *p = &st.peers[i];
		if (!p->talking || strcmp(p->channel, st.channel)) continue;
		VoiceHud_Pill(x, y, p->name, p->level, p->me);
		y += VH_PILL_H + VH_GAP;
	}
	UI_EndFrame();
	UI_FinishFrame();
}
