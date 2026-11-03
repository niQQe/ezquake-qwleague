/*
QWLeague UI host — cvars and console commands the UI uses, owned by the exe.
See qwl_host.h.
*/

#include "quakedef.h"
#include "menu.h"
#include "qsound.h"
#include "qwl_api.h"
#include "qwl_host.h"
#include "r_texture.h"
#include "qwl_model3d.h"
#include "qwl_picload.h"
#include "qwl_pool.h"
#include "qwl_stream.h"

cvar_t qwl_startui      = { "qwl_startui", "1" };
cvar_t qwl_font         = { "qwl_font", "qwleague" };
cvar_t qwl_autoshot     = { "qwl_autoshot", "0" };
cvar_t qwl_autoshot_only = { "qwl_autoshot_only", "" };
cvar_t qwl_tier_preview = { "qwl_tier_preview", "" };
cvar_t qwl_fxlab = { "qwl_fxlab", "0" };
cvar_t qwl_hexframe = { "qwl_hexframe", "0" };
cvar_t qwl_page_time    = { "qwl_page_time", "-1" };
cvar_t qwl_ui_scale     = { "qwl_ui_scale", "0.78" };

static const char *commands[] = {
	"menu_qwleague",  // open the screen
	"qwl_tab",        // qwl_tab home|play|ladder|shop|profile
	"qwl_mock",       // qwl_mock idle|search|found|ready|connecting
	"qwl_abort",      // the match you're in called off, wherever it's got to, and out of the queue (dev; an admin's)
	"qwl_intro",      // qwl_intro [mode] [shots] - the way into a game, on its own (dev; shots: screenshots through it)
	"qwl_splash",     // the start's splash again (to record it)
	"qwl_debug",      // dump layout dimensions
	"qwl_reload",     // re-read gfx/qwl pictures
	"qwl_match",      // qwl_match <id> - open a match report (dev)
	"qwl_tour",       // qwl_tour <slug> [tab] - open a tournament (dev)
	"qwl_clan",       // qwl_clan <n> - open the directory's n-th clan (dev)
	"qwl_profile",    // qwl_profile [name [tab]] - open a profile (dev)
	"qwl_scroll",     // qwl_scroll <units> - jump the page's scroll (dev: screenshots of a scrolled page)
	"qwl_mock_schedule", // qwl_mock_schedule [0|1] - example games in SCHEDULED GAMES (dev)
	"qwl_notify",        // qwl_notify [0|1] - the bell's side panel (dev: screenshots)
	"qwl_mock_notes",    // qwl_mock_notes [0|1] - example notifications in the bell (dev)
	"qwl_toast",         // qwl_toast <n> - toast the n-th example notification (dev: screenshots)
	"qwl_friends",       // qwl_friends [0|1] - the friends' side panel (dev: screenshots)
	"qwl_mock_friends",  // qwl_mock_friends [0|1] - example friends and a request in it (dev)
	"qwl_settings_tab",  // qwl_settings_tab <category> [group] - a settings category and group (dev: screenshots)
	"qwl_schedule_day",  // qwl_schedule_day <n> - pick SCHEDULED GAMES' day, 0 today (dev: screenshots)
	"qwl_mock_live",  // qwl_mock_live [0|1] - example live games atop ACTIVE GAMES (dev)
	"qwl_mock_feed",  // qwl_mock_feed [0|1] - example matches atop RECENT GAMES (dev: every format on screen)
};

static void Command_f(void)
{
	Menu_QWLeague_Command(Cmd_Argv(0));
}

qbool QWL_UI_NeutralGamma(void)
{
	// the engine applies gamma to the finished frame, the screen's controls with
	// it: over a replay too, neutral (the player's look would wash them out)
	return key_dest == key_menu && m_state == m_qwleague;
}

static int text_focus_frame = -10;

void QWL_Host_TextFocus(void)
{
	text_focus_frame = cls.framecount;
}

qbool QWL_Host_WantsText(void)
{
	// said while drawing: this frame's keys go to what the last one drew
	return key_dest == key_menu && m_state == m_qwleague && cls.framecount - text_focus_frame <= 2;
}

static float replay_neutral = 1;

void QWL_Host_SetReplayNeutral(float n)
{
	replay_neutral = bound(0.0f, n, 1.0f);
}

float QWL_UI_GammaNeutral(void)
{
	if (!(key_dest == key_menu && m_state == m_qwleague)) return 0;
	return QWL_Clip_Active() ? replay_neutral : 1;
}

float QWL_UI_Neutralize(float v)
{
	return v + (1 - v) * QWL_UI_GammaNeutral();
}

// The local player's channel playing the ambience, NULL when none is (an
// engine-wide stop, a map change, can end it any time).
static channel_t *Ambience_Channel(void)
{
	int i;
	for (i = NUM_AMBIENTS; i < NUM_AMBIENTS + MAX_DYNAMIC_CHANNELS; i++)
		if (channels[i].sfx && channels[i].entnum == cl.playernum + 1 && channels[i].entchannel == QWL_SND_CHAN_AMBIENCE) return &channels[i];
	return NULL;
}

void QWL_Ambience_Frame(void)
{
	static float k;   // its level: 0 silent .. 1 as baked
	qbool want = key_dest == key_menu && m_state == m_qwleague && !QWL_Clip_Active();
	channel_t *ch;
	sfx_t *sfx;
	if (!snd_initialized || !snd_started) return;
	k = want ? min(1.0f, k + (float)cls.frametime / 1.5f) : max(0.0f, k - (float)cls.frametime / 0.6f);
	ch = Ambience_Channel();
	if (k <= 0) {
		if (ch) S_StopSound(cl.playernum + 1, QWL_SND_CHAN_AMBIENCE);
		return;
	}
	if (!ch && (sfx = S_PrecacheSound("qwl/ambience.wav")) != NULL) {
		S_StartSound(cl.playernum + 1, QWL_SND_CHAN_AMBIENCE, sfx, vec3_origin, 1.0f / 255, 0);   // at the least it can start at
		ch = Ambience_Channel();
	}
	if (ch) ch->master_vol = (int)(255 * k);   // respatialized from it every mix
}

void QWL_TableFull(const char *table, int size)
{
	static const char *said[32];
	int i;
	for (i = 0; i < (int)(sizeof(said) / sizeof(said[0])) && said[i]; i++) {
		if (!strcmp(said[i], table)) return;
	}
	if (i < (int)(sizeof(said) / sizeof(said[0]))) said[i] = table;
	Com_Printf("&cf00qwl&r: %s is full (%d): raise it\n", table, size);
}

void QWL_Host_Init(void)
{
	static qbool done = false;
	cvar_t *vars[] = { &qwl_startui, &qwl_font, &qwl_autoshot, &qwl_autoshot_only, &qwl_tier_preview, &qwl_fxlab, &qwl_hexframe, &qwl_page_time, &qwl_ui_scale };
	int i;

	if (done) {
		return;
	}
	done = true;
	Cvar_SetCurrentGroup(CVAR_GROUP_MENU);
	for (i = 0; i < (int)(sizeof(vars) / sizeof(vars[0])); i++) {
		Cvar_Register(vars[i]);
	}
	Cvar_ResetCurrentGroup();
	for (i = 0; i < (int)(sizeof(commands) / sizeof(commands[0])); i++) {
		Cmd_AddCommand((char *)commands[i], Command_f);
	}
	// every background thread now (qwl_pool.h): one made mid-session, with the
	// GPU driver's frames queued, held the driver up ~100 ms (a ladder's first
	// animated cover). The API starts its own pool in QWL_API_Init.
	QWL_Jobs_Start();
	QWL_API_Init(); // launcher env / saved session -> who am I
	QWL_PicLoad_Start();
	QWL_Model3D_Start();
	QWL_Stream_Start();
}
