/*
QWLeague match — the match's state (qwl_match_state.c), its way into the
game: when it runs (once a match, from the moment its game has loaded, the
screen up for it; not when you came in from elsewhere), each further map of
its series presented as it comes up after the switch (shorter: the map, its
name, no VS), a key cutting either short, and qwl_intro's own (either on its
own: dev, screenshots through it, held once it's all in). What draws it:
qwl_match_intro.c.
*/

#include "qwl_match_internal.h"

#define MI_SETTLE 2.0                       // qwl_intro from the command line: run once the screen's been up this long
#define MI_HOLD_LEAD 0.01f                  // qwl_mock intro hold: its clock held this short of where it goes, till a key lets it go

static int    intro_for;              // the match whose way in runs (its game loaded)...
static double intro_at;               // ...since when (UI_Now)
static int    intro_done_for;         // the match the way in has been shown for (the screen left once; 0: its next map's is owed)
static qbool  intro_switched;         // ...the one running is a further map of its series presented (qwl_intro map's too)
static double intro_preview_at;       // qwl_intro: the way into a game, on its own (dev), since when (UI_Now; 0: none)...
static qbool  intro_pending;          // ...asked for before the screen was up: from its first frames
static int    intro_shots = -1;       // ...the screenshots taken through it (-1: none wanted)...
static int    intro_mode = -1;        // ...as a match of this mode (qwl_modes; -1: the picked one)...
static qbool  intro_over_game;        // ...asked for in a game: the screen up over it for the way in, the game back after
static qbool  intro_hold;             // ...held once it's all in (its light still breathing) till a key lets it go

void Match_IntroBegin(int session, qbool seen)
{
	intro_for = session;
	intro_at = UI_Now();
	intro_switched = false;
	if (seen) intro_done_for = session;
}

void Match_IntroNextMap(void)
{
	intro_at = UI_Now();
	intro_done_for = 0;   // (no session's: this map's way in isn't shown yet)
	intro_switched = true;
}

qbool Match_IntroSwitched(void)
{
	return intro_switched;
}

// How long the one running lasts, and from when it goes (a further map's: shorter).
static float Intro_Secs(void)
{
	return Match_IntroSwitched() ? INTRO_MAP_SECS : INTRO_SECS;
}

static float Intro_OutAt(void)
{
	return Match_IntroSwitched() ? INTRO_MAP_OUT_AT : INTRO_OUT_AT;
}

// ...where qwl_mock intro hold holds its clock.
static float Intro_HoldAt(void)
{
	return Intro_OutAt() - MI_HOLD_LEAD;
}

// Started once the screen's up, screenshots through it ("shots"), done (the
// screen gone, once a match).
void Match_IntroThink(void)
{
	static const float shot_at[] = { 0.37f, 0.43f, 0.5f, 0.58f, 0.7f, 0.83f, 1.0f, 1.6f, 6.5f };
	float t;
	if (intro_pending && key_dest == key_menu) {   // asked for on the command line: once the screen's settled
		intro_pending = false;
		intro_preview_at = UI_Now() + MI_SETTLE;
	}
	if (intro_preview_at) {
		t = (float)(UI_Now() - intro_preview_at);
		if (intro_shots >= 0 && intro_shots < (int)(sizeof(shot_at) / sizeof(shot_at[0])) && t >= shot_at[intro_shots]) {
			Cbuf_AddText(va("screenshot qwl_intro_%d.png\n", intro_shots));
			intro_shots++;
		}
		if (intro_hold && t > Intro_HoldAt()) t = Intro_HoldAt();
		if (intro_over_game) Match_Want(t >= Intro_Secs() ? MATCH_WANT_GAME : MATCH_WANT_SCREEN);
		if (t >= Intro_Secs()) { intro_preview_at = 0; intro_over_game = false; }
		return;
	}
	if (Match_QueueState() == Q_INGAME && intro_for != intro_done_for && UI_Now() - intro_at >= Intro_Secs()) {
		intro_done_for = intro_for;
		Match_Want(MATCH_WANT_GAME);
	}
}

// The way into the game while it runs, *t seconds into it (the screen draws
// only it: Intro_Draw); qwl_intro's own too.
qbool Match_Intro(float *t)
{
	if (intro_preview_at) {
		*t = (float)(UI_Now() - intro_preview_at);
		if (intro_hold && *t > Intro_HoldAt()) *t = Intro_HoldAt();
		return *t >= 0 && *t < Intro_Secs();
	}
	*t = (float)(UI_Now() - intro_at);
	return Match_QueueState() == Q_INGAME && intro_for != intro_done_for && *t < Intro_Secs();
}

// A key while it runs: on to its end (it goes now).
qbool Match_IntroKey(int key)
{
	float t;
	if (!Match_Intro(&t)) return false;
	if ((key == K_ESCAPE || key == K_SPACE || key == K_ENTER || key == K_MOUSE1) && t < Intro_OutAt()) {
		if (intro_preview_at) { intro_preview_at = UI_Now() - Intro_OutAt(); intro_hold = false; }   // (held: let go)
		else intro_at = UI_Now() - Intro_OutAt();
	}
	return true;
}

qbool Match_Previewing(void)
{
	return intro_preview_at != 0;
}

int Match_IntroMode(void)
{
	return intro_preview_at ? intro_mode : -1;
}

// The way into a game on its own (in a game: over it, the game back after;
// asked for on the command line, nothing loaded yet: once the screen's up).
// The queue as it was.
void Match_IntroPreview(int mode, qbool shots, qbool hold)
{
	intro_over_game = cls.state == ca_active && !(key_dest == key_menu && m_state == m_qwleague);
	intro_pending = !intro_over_game && key_dest != key_menu;
	intro_preview_at = intro_pending ? 0 : UI_Now();
	intro_shots = shots ? 0 : -1;
	intro_mode = mode;
	intro_hold = hold;
	intro_switched = false;
	Match_NewMockMatch();   // its players afresh
	Match_Want(MATCH_WANT_SCREEN);
}

void Match_IntroPreviewMap(int mode, qbool hold)
{
	Match_IntroPreview(mode, false, hold);
	intro_switched = true;
}

void Match_IntroPersist(qwl_persist_t *p)
{
	PERSIST(p, intro_for);
	PERSIST(p, intro_at);
	PERSIST(p, intro_done_for);
	PERSIST(p, intro_switched);
	PERSIST(p, intro_preview_at);
	PERSIST(p, intro_pending);
	PERSIST(p, intro_shots);
	PERSIST(p, intro_mode);
	PERSIST(p, intro_over_game);
	PERSIST(p, intro_hold);
}
