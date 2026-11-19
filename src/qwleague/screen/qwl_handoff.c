/*
QWLeague screen — the replay hand-off: a clip or a map's replay pressed (a
clip card, a match report's map), the modal over any page while its demo's
found and fetched (and the game's assets it lacks), then as the replay
starts; or why it can't play, with TRY AGAIN. The replay itself and its
controls: qwl_clip.c, qwl_replay.c.
*/

#include "qwl_menu.h"
#include "qwl_clip.h"

enum {
	HIT_HO_CANCEL = QWL_HITS_HANDOFF,   // cancel (failed: close)
	HIT_HO_RETRY                        // try again
};

TRANSIENT static float ho_k;   // how far in

// Up while a clip is on its way to playing, or failed to.
static qbool Handoff_Up(qwl_clip_state_t cs)
{
	return cs == QWL_CLIP_RESOLVING || cs == QWL_CLIP_DOWNLOADING || cs == QWL_CLIP_STARTING || cs == QWL_CLIP_FAILED;
}

void Draw_Handoff(float dt)
{
	qwl_clip_play_t ps = QWL_Clip_Status();
	qwl_dialog_btn_t btn[2];
	qwl_dialog_t d;
	qwl_rect_t card, art, room;
	float k;
	qbool failed = ps.state == QWL_CLIP_FAILED;
	k = ho_k = UI_Ease(ho_k, Handoff_Up(ps.state) ? 1.0f : 0.0f, dt, 12.0f);
	if (k < 0.01f) return;
	btn[0].id = HIT_HO_CANCEL; btn[0].label = failed ? "CLOSE" : "CANCEL"; btn[0].kind = BTN_MUTED;
	btn[1].id = HIT_HO_RETRY;  btn[1].label = "TRY AGAIN";                 btn[1].kind = BTN_PRIMARY;
	memset(&d, 0, sizeof(d));   // the client's dialog, headless: the clip's shot across its top, what's happening under it
	d.w = WP(520);
	d.tone = failed ? COL_LOSS : COL_ACCENT;
	d.shade = HIT_MODAL;   // (a click outside: nothing; CANCEL's the way out)
	d.btn = btn;
	d.n_btn = failed ? 2 : 1;
	d.h = WP(470) - Dialog_Chrome(&d);
	room = Dialog_Begin(&d, k);
	card = Dialog_Card();
	art = Rect(card.x, card.y, card.w, card.w * 9 / 16);
	UI_PicRoundedTintAt(card, art, ClipThumb(ps.clip.map, false), COL_WHITE, DIALOG_RADIUS, 1.0f);   // (cut to the card's corners)
	if (failed) UI_NineSlice(card, DIALOG_RADIUS, "rim-loss-soft", 0.6f);   // failed: its state, round it
	{
		float x = room.x, y = art.y + art.h + WP(22), bw = room.w;
		qwl_text_t kk = TLabel(WP(9), failed ? COL_LOSS : COL_ACCENT), t = THead(WP(18), COL_WHITE);
		// (failed: a whole map's replay, the match report's, has no clip id)
		const char *what = failed ? (ps.clip.id ? "COULDN'T PLAY THIS CLIP" : "COULDN'T PLAY THIS REPLAY")
		                 : ps.state == QWL_CLIP_RESOLVING ? "FINDING THE DEMO"
		                 : ps.state == QWL_CLIP_DOWNLOADING ? va(ps.assets ? "FETCHING GAME ASSETS  %d%%" : "DOWNLOADING DEMO  %d%%",
		                                                         (int)(ps.progress * 100))
		                 : "STARTING REPLAY";
		kk.track = 0.35f;
		UI_TextAt(x, y, kk, what);
		UI_TextFit(x, y + WP(20), t, bw, UI_Upper(ps.clip.title));
		if (failed) {
			UI_ClipBegin(Rect(x, y + WP(48), bw, WP(40)));
			UI_Paragraph(x, y + WP(52), TBody(WP(12), COL_FG_2), bw, WP(17), ps.error);
			UI_ClipEnd();
		}
		else {
			qwl_rect_t bar = Rect(x, y + WP(56), bw, WP(6));
			UI_NineSlice(bar, WP(3), "rr-bg", 1.0f);
			if (ps.state == QWL_CLIP_DOWNLOADING && ps.progress > 0) {
				UI_NineSlice(Rect(bar.x, bar.y, max(WP(6), bar.w * ps.progress), bar.h), WP(3), "rr-accent", 1.0f);
			}
			else {
				// not measurable yet: a light travelling the track
				UI_ProgressSweep(bar, WP(3));
			}
			UI_TextAt(x, y + WP(76), TBody(WP(11), COL_FG_DIM),
			          va("POV %s  -  %s  -  %s", ps.clip.perspective, ps.clip.map, FmtClock(ps.clip.end_s - ps.clip.start_s)));
		}
	}
	Dialog_End();
}

qbool Handoff_Click(int id)
{
	if (id == HIT_HO_CANCEL) {
		if (QWL_Clip_Status().state == QWL_CLIP_FAILED) QWL_Clip_Dismiss();
		else QWL_Clip_Cancel();
		Sound_Play(QWL_SND_BACK);
	}
	else if (id == HIT_HO_RETRY) {   // the same clip (or map) again, from the start
		qwl_clip_t again = QWL_Clip_Status().clip;
		QWL_Clip_Play(&again);
		Sound_Play(QWL_SND_CONFIRM);
	}
	else return false;
	return true;
}

qbool Handoff_Key(int key)
{
	qwl_clip_state_t cs = QWL_Clip_Status().state;
	if (!Handoff_Up(cs)) return false;
	if (key == K_ESCAPE || key == K_BACKSPACE) Handoff_Click(HIT_HO_CANCEL);
	else if (cs == QWL_CLIP_FAILED && key == K_ENTER) Handoff_Click(HIT_HO_RETRY);
	return true;
}
