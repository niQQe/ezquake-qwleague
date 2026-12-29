/*
QWLeague UI host — cvars and console commands the UI uses, owned by the exe.
See qwl_host.h.
*/

#include "quakedef.h"
#include "menu.h"
#include "keys.h"
#include "qsound.h"
#include "qwl_api.h"
#include "qwl_clip.h"
#include "qwl_config.h"
#include "qwl_host.h"
#include "r_texture.h"
#include "r_local.h"
#include "qwl_model3d.h"
#include "qwl_orb.h"
#include "qwl_pack.h"
#include "qwl_import.h"
#include "qwl_update.h"
#include "qwl_picload.h"
#ifndef CLIENTONLY
#include "server.h"
#endif
#include "qwl_pool.h"
#include "qwl_stream.h"
#include "qwl_trophy.h"
#include "qwl_voice.h"
#include "qwl_theme.h"

#include <SDL_atomic.h>
#include <SDL_hints.h>
#include <SDL_thread.h>

#include <math.h>
#include <signal.h>

// Upstream globals no header declares: the scoreboards up (sbar.c), the
// hardware gamma's own (r_palette.c), M_Draw's 2D projection (menu.c).
extern qbool sb_showscores, sb_showteamscores;
extern float vid_gamma;
extern int   menuwidth, menuheight;
extern cvar_t cl_proxyaddr;         // cl_main.c's (no header has it)
extern qbool connected_via_proxy;   // cl_main.c's (no header has it): the connection went through cl_proxyaddr
typedef char host_keys_fit[QWL_HOST_KEYS == sizeof(keybindings) / sizeof(keybindings[0]) ? 1 : -1];

cvar_t qwl_startui      = { "qwl_startui", "1" };
cvar_t qwl_font         = { "qwl_font", "qwleague" };
cvar_t qwl_autoshot     = { "qwl_autoshot", "0" };
cvar_t qwl_autoshot_only = { "qwl_autoshot_only", "" };
cvar_t qwl_tier_preview = { "qwl_tier_preview", "" };
cvar_t qwl_fxlab = { "qwl_fxlab", "0" };
cvar_t qwl_hexframe = { "qwl_hexframe", "0" };
cvar_t qwl_page_time    = { "qwl_page_time", "-1" };
cvar_t qwl_ui_scale     = { "qwl_ui_scale", "0.78" };
cvar_t qwl_ambience     = { "qwl_ambience", "1" };
cvar_t qwl_mouse_dpi    = { "qwl_mouse_dpi", "800" };   // the mouse's DPI as the player gave it (no API can read it): SET UP MY QUAKE's cm/360

static const char *commands[] = {
	"menu_qwleague",  // open the screen
	"qwl_tab",        // qwl_tab home|play|ladder|shop|profile... [where on it: setup matchmaking]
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
	"qwl_mock_chat",     // qwl_mock_chat [0|1] - an example conversation, for the example friends (dev)
	"qwl_mock_comments", // qwl_mock_comments [0|1] - a made-up thread on a match report's COMMENTS (dev)
	"qwl_frametime",     // qwl_frametime [0|1] - the screen's fps and slowest frame, top right (dev: sound crackling)
	"qwl_settings_tab",  // qwl_settings_tab <category> [group] - a settings category and group (dev: screenshots)
	"qwl_schedule_day",  // qwl_schedule_day <n> - pick SCHEDULED GAMES' day, 0 today (dev: screenshots)
	"qwl_news",        // qwl_news [0|1] - the patch notes over HOME, up / down
	"qwl_mock_live",  // qwl_mock_live [0|1] - example live games atop ACTIVE GAMES (dev)
	"qwl_mock_feed",  // qwl_mock_feed [0|1] - example matches atop RECENT GAMES (dev: every format on screen)
	"qwl_mock_loading",  // qwl_mock_loading [0|1|2|3] - every fetch on its way / failed / the server unreachable, whatever the page (dev)
};

// ...and the dev build's alone (ezquake-hot): these act on the real queue,
// match, import or update, or put the game's camera where it can't be in
// play, so a released client has none of them.
#ifdef QWL_HOT
static const char *dev_commands[] = {
	"qwl_mock",       // qwl_mock idle|search|found|ready|connecting
	"qwl_import_mock",   // qwl_import_mock 0-5 - IMPORT's steps made up, nothing looked at (the shots)
	"qwl_abort",      // the match you're in called off, wherever it's got to, and out of the queue (an admin's)
	"qwl_intro",      // qwl_intro [map] [mode] [shots] - the way into a game, on its own (map: a further map's; shots: shot through)
	"qwl_update_mock",   // qwl_update_mock 0-5 - the update made up: at start 1 fetching, 2 ready, 3 failed; its lock 4, 5 failed
};
#endif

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

qbool QWL_Host_CvarSafe(const char *s)
{
	for (; *s; s++) {
		if ((unsigned char)*s < 0x20 || *s == '"' || *s == 0x7F) return false;
	}
	return true;
}

// The pictures in <gamedir>/<dir> matching `pattern`, by name, each once.
static int QWL_Host_Pictures(const char *dir, const char *pattern, char names[][QWL_SKIN_NAME], int max)
{
	dir_t d = Sys_listdir(va("%s/%s", com_gamedir, dir), pattern, SORT_BY_NAME);
	int i, n = 0;
	for (i = 0; i < d.numfiles && n < max; i++) {
		char name[QWL_SKIN_NAME];
		if (d.files[i].isdir) continue;
		COM_StripExtension(d.files[i].name, name, sizeof(name));
		if (!QWL_Host_CvarSafe(name)) continue;               // (it goes into a saved cvar)
		if (n && !strcasecmp(names[n - 1], name)) continue;   // the same one as another picture
		strlcpy(names[n++], name, QWL_SKIN_NAME);
	}
	return n;
}

int QWL_Host_Skins(char names[][QWL_SKIN_NAME], int max)
{
	return QWL_Host_Pictures("skins", "\\.(png|tga|jpg|pcx)$", names, max);
}

// The crosshair pictures found so far (QWL_Host_Crosshairs).
typedef struct { char (*names)[QWL_SKIN_NAME]; int max, n; } host_found_t;

// A crosshairs/ picture on the search path: its name kept once (a .png and a
// .tga of one name, or the same one in two places, are one). A name too long
// to keep whole is skipped: cut, it would name no picture.
static int Host_CrosshairFound(char *path, int size, void *parm)
{
	host_found_t *f = parm;
	const char *base = COM_SkipPath(path), *dot = strrchr(base, '.');
	size_t len = dot ? (size_t)(dot - base) : strlen(base);
	int i;
	(void)size;
	if (!len || len >= QWL_SKIN_NAME) return 1;
	for (i = 0; i < f->n; i++)
		if (!strncasecmp(f->names[i], base, len) && !f->names[i][len]) return 1;
	if (f->n >= f->max) {
		QWL_TableFull("crosshair pictures (the caller's max)", f->max);
		return 0;
	}
	memcpy(f->names[f->n], base, len);
	f->names[f->n][len] = '\0';
	if (QWL_Host_CvarSafe(f->names[f->n])) f->n++;   // (it goes into a saved cvar: else not kept)
	return 1;
}

static int Host_NameCmp(const void *a, const void *b)
{
	return strcasecmp(a, b);
}

int QWL_Host_Crosshairs(char names[][QWL_SKIN_NAME], int max)
{
	static char *const match[] = { "crosshairs/*.png", "crosshairs/*.tga", "crosshairs/*.jpg" };
	host_found_t f = { names, max, 0 };
	int i;
	for (i = 0; i < (int)(sizeof(match) / sizeof(*match)); i++) FS_EnumerateFiles(match[i], Host_CrosshairFound, &f);
	if (f.n > 1) qsort(names, f.n, QWL_SKIN_NAME, Host_NameCmp);
	return f.n;
}

qbool QWL_Host_SkinIs32(const char *name)
{
	static const char *const ext[] = { "png", "tga", "jpg" };
	int i;
	if (gl_no24bit.integer) return false;   // the game wears the .pcx then
	for (i = 0; i < (int)(sizeof(ext) / sizeof(*ext)); i++) {
		FILE *f = fopen(va("%s/skins/%s.%s", com_gamedir, name, ext[i]), "rb");
		if (f) {
			fclose(f);
			return true;
		}
	}
	return false;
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

static int text_latin1_frame = -10;

void QWL_Host_TextLatin1(void)
{
	text_latin1_frame = cls.framecount;
}

qbool QWL_Host_WantsLatin1(void)
{
	return QWL_Host_WantsText() && cls.framecount - text_latin1_frame <= 2;
}

// ---------------------------------------------------------------------------
// the flyover: a camera over the game in the player's place — VS, the match
// screen's way in, with the map itself behind it, flown over slowly. From the
// map's intermission spot (its maker's chosen view), else its first spawn
// (a little over the eye, looking down a touch); drifting forward, turning
// slowly, easing to a stop short of whatever's ahead.

#define FLY_SPEED   14.0f    // units a second it sets off at...
#define FLY_TURN    1.6f     // ...turning this many degrees a second
#define FLY_REACH   140.0f   // the most it travels...
#define FLY_WALL    48.0f    // ...stopping this short of a wall
#define FLY_LIFT    24.0f    // a spawn's camera this far over the eye...
#define FLY_PITCH   10.0f    // ...looking down this much
#define FLY_HOLD    2        // an ask holds this many frames on (the 3D view's drawn before the screen asks again)
#define LAND_SECS   2.2f     // after it (the screen gone to black), into the player's eyes over this long: high over them...
#define LAND_FADE   0.45f    // ...out of the black over this...
#define LAND_HIGH   150.0f   // ...this far up (short of a ceiling), looking down on them...
#define LAND_TOP    75.0f    // ...this steeply; down behind them...
#define LAND_SPLIT  0.5f     // ...(by this much of the way)...
#define LAND_BACK   110.0f   // ...this far back...
#define LAND_UP     48.0f    // ...this far up...
#define LAND_PITCH  20.0f    // ...looking down at them this much; then pushed in
#define LAND_BLACK  0        // the black it comes out of (the palette's: the engine has no theme)
#define LAND_SELF   24.0f    // their own model shown while the camera's further than this from their eyes

static int    fly_frame = -10;   // the frame the screen last asked for it
static float  fly_t;             // ...how far into it
static char   fly_map[MAX_QPATH];
static qbool  fly_have;          // the map has somewhere to fly from
static vec3_t fly_org, fly_ang;
static float  fly_room;          // how far it can travel before a wall
static qbool  fly_live;          // it was flying last frame
static double land_at;           // the way into the player's eyes since (curtime; 0: none)
static qbool  fly_self;          // the camera's away from the player's eyes: their model drawn

static void Fly_Pick(void)
{
	const char *data = CM_EntityString();
	qbool have_spawn = false;
	fly_have = false;
	while (data && (data = COM_Parse(data)) && com_token[0] == '{') {
		char cname[64] = "", key[64];
		vec3_t org = { 0, 0, 0 }, ang = { 0, 0, 0 };
		qbool has_org = false;
		while ((data = COM_Parse(data)) && com_token[0] != '}') {
			strlcpy(key, com_token, sizeof(key));
			if (!(data = COM_Parse(data))) break;
			if (!strcmp(key, "classname")) strlcpy(cname, com_token, sizeof(cname));
			else if (!strcmp(key, "origin")) has_org = QWL_ParseFloats(com_token, org, 3) == 3;
			else if (!strcmp(key, "mangle")) QWL_ParseFloats(com_token, ang, 3);
			else if (!strcmp(key, "angle")) QWL_ParseFloats(com_token, &ang[YAW], 1);
		}
		if (!has_org) continue;
		if (!strcmp(cname, "info_intermission")) {   // the maker's view: the one wanted
			VectorCopy(org, fly_org);
			VectorCopy(ang, fly_ang);
			fly_have = true;
			break;
		}
		if (!have_spawn && !strcmp(cname, "info_player_deathmatch")) {
			VectorCopy(org, fly_org);
			fly_org[2] += DEFAULT_VIEWHEIGHT + FLY_LIFT;
			VectorSet(fly_ang, FLY_PITCH, ang[YAW], 0);
			have_spawn = fly_have = true;
		}
	}
	fly_room = 0;
	if (fly_have && cl.clipmodels[1]) {   // how far ahead is clear
		vec3_t fwd, end;
		trace_t tr;
		AngleVectors(fly_ang, fwd, NULL, NULL);
		VectorMA(fly_org, FLY_REACH + FLY_WALL, fwd, end);
		tr = CM_HullTrace(&cl.clipmodels[1]->hulls[0], fly_org, end);
		fly_room = max(0, tr.fraction * (FLY_REACH + FLY_WALL) - FLY_WALL);
	}
}

// ---------------------------------------------------------------------------
// The match's end in slow motion, faked: the mouse turning k times as fast
// while the UI asks for it each frame; the local game's players moving slower
// (qwl_mock end: a real match's are KTX's, sent as svc_maxspeed). And the
// screen's views over the game at its end, while they ask for it: the frame
// in neutral gamma, the 3D view under them in the player's
// (QWL_Host_WorldGamma); the game's own scoreboard not drawn (theirs over it).

static int   slow_frame = -1000;     // the frame it was last asked for
static float slow_mouse = 1;
static int   end_frame = -1000;      // ...and the end's views

void QWL_Host_EndOverlay(void)
{
	end_frame = cls.framecount;
}

qbool QWL_Host_EndOverlayUp(void)
{
	return cls.state == ca_active && cls.framecount - end_frame <= FLY_HOLD;
}

void QWL_Host_SlowMouse(float k)
{
	slow_frame = cls.framecount;
	slow_mouse = bound(0.05f, k, 1.0f);
}

float QWL_Host_MouseScale(void)
{
	return cls.framecount - slow_frame <= FLY_HOLD ? slow_mouse : 1;
}

void QWL_Host_LocalSpeed(float maxspeed)
{
#ifndef CLIENTONLY
	float speed = maxspeed > 0 ? maxspeed : sv_maxspeed.value;
	int i;
	if (sv.state != ss_active) return;
	for (i = 0; i < MAX_CLIENTS; i++) if (svs.clients[i].state >= cs_spawned) svs.clients[i].maxspeed = speed;
	cl.maxspeed = speed;   // (the same process: its prediction told at once, as svc_maxspeed would)
#endif
}

// ---------------------------------------------------------------------------

void QWL_Host_Flyover(float t)
{
	fly_frame = cls.framecount;
	fly_t = t;
}

qbool QWL_Host_Flying(void)
{
	return cls.state == ca_active && cls.framecount - fly_frame <= FLY_HOLD;
}

static float Fly_Ease(float u)
{
	u = bound(0, u, 1);
	return u < 0.5f ? 4 * u * u * u : 1 - (float)pow(-2 * u + 2, 3) / 2;   // in and out (cubic)
}

static float Fly_LerpAngle(float a, float b, float k)
{
	float d = (float)fmod(b - a + 540.0, 360.0) - 180;   // the short way round
	return a + d * k;
}

static void Fly_Lerp(const vec3_t ao, const vec3_t aa, const vec3_t bo, const vec3_t ba, float k, vec3_t org, vec3_t ang)
{
	int i;
	for (i = 0; i < 3; i++) {
		org[i] = ao[i] + (bo[i] - ao[i]) * k;
		ang[i] = Fly_LerpAngle(aa[i], ba[i], k);
	}
}

// A point off the player's eyes, short of whatever's between (never through
// a wall): where the camera can be in the space they're in.
static void Fly_Off(const vec3_t eye, const vec3_t want, vec3_t out)
{
	vec3_t d;
	VectorSubtract(want, eye, d);
	if (cl.clipmodels[1]) {
		trace_t tr = CM_HullTrace(&cl.clipmodels[1]->hulls[0], (float *)eye, (float *)want);
		VectorMA(eye, max(0, tr.fraction - 12 / max(1.0f, VectorLength(d))), d, out);
	}
	else VectorCopy(want, out);
}

// The way in, once the flyover's let go and the screen's gone to black: out
// of the black high over the player looking down on them (their model
// shown), down behind them, then pushed into their eyes. Every point is off
// their eyes in the space they're in, so it never crosses a wall. eye /
// eye_ang: their own view this frame (they may be moving).
static qbool Fly_Land(vec3_t eye, vec3_t eye_ang)
{
	float u = (float)((curtime - land_at) / LAND_SECS);
	vec3_t top, top_ang, chase, chase_ang, fwd, out_org, out_ang, flat, want;
	if (u >= 1) { land_at = 0; return false; }
	VectorSet(flat, 0, eye_ang[YAW], 0);
	AngleVectors(flat, fwd, NULL, NULL);
	VectorCopy(eye, want);
	want[2] += LAND_HIGH;
	Fly_Off(eye, want, top);
	VectorSet(top_ang, LAND_TOP, eye_ang[YAW], 0);
	VectorMA(eye, -LAND_BACK, fwd, want);
	want[2] += LAND_UP;
	Fly_Off(eye, want, chase);
	VectorSet(chase_ang, LAND_PITCH, eye_ang[YAW], 0);
	if (u < LAND_SPLIT) Fly_Lerp(top, top_ang, chase, chase_ang, Fly_Ease(u / LAND_SPLIT), out_org, out_ang);
	else Fly_Lerp(chase, chase_ang, eye, eye_ang, Fly_Ease((u - LAND_SPLIT) / (1 - LAND_SPLIT)), out_org, out_ang);
	{
		vec3_t d;
		VectorSubtract(out_org, eye, d);
		fly_self = VectorLength(d) > LAND_SELF;
	}
	VectorCopy(out_org, eye);
	VectorCopy(out_ang, eye_ang);
	return true;
}

// Over everything 2D, last: black from the frame the screen lets the flyover
// go (it went to black as it ended) till the way in starts, then out of it.
void QWL_Host_DrawLandFade(void)
{
	float a = 0;
	if (cls.state != ca_active) return;
	if (fly_live && cls.framecount != fly_frame) a = 1;   // let go this frame: black till the camera's over the player
	else if (land_at) a = 1 - (float)((curtime - land_at) / LAND_FADE);
	if (a > 0) Draw_AlphaFill(0, 0, vid.width, vid.height, LAND_BLACK, min(a, 1));
}

qbool QWL_Host_Landing(void)
{
	return cls.state == ca_active && (land_at || (fly_live && cls.framecount != fly_frame));
}

qbool QWL_Host_ShowSelf(void)
{
	return cls.state == ca_active && fly_self && (land_at || QWL_Host_Flying());
}

qbool QWL_Host_Camera(vec3_t org, vec3_t ang)
{
	vec3_t fwd;
	float d;
	if (cls.state != ca_active || !cl.model_name[1][0]) { fly_live = false; land_at = 0; fly_self = false; return false; }
	if (cls.framecount - fly_frame > FLY_HOLD) {   // not asked for: the way in once it's let go
		if (fly_live) { fly_live = false; land_at = curtime; }
		if (land_at && Fly_Land(org, ang)) return true;
		fly_self = false;
		return false;
	}
	if (strcmp(fly_map, cl.model_name[1])) {   // a map of its own: its spot found once
		strlcpy(fly_map, cl.model_name[1], sizeof(fly_map));
		Fly_Pick();
	}
	if (!fly_have) return false;
	// off at FLY_SPEED, easing to a stop at the room it has (never through a wall)
	d = fly_room > 1 ? fly_room * (1 - (float)exp(-FLY_SPEED * fly_t / fly_room)) : 0;
	AngleVectors(fly_ang, fwd, NULL, NULL);
	VectorMA(fly_org, d, fwd, org);
	VectorCopy(fly_ang, ang);
	ang[YAW] += FLY_TURN * fly_t;
	fly_live = true;
	land_at = 0;
	fly_self = true;
	return true;
}

// The flyover in the player's gamma: the menu over it keeps the frame's gamma
// neutral (its colours as meant), so the 3D view alone goes through the
// player's curve — the hardware ramp's (V_UpdatePalette) — before anything 2D
// is drawn on it: GLM_QWL_WorldGamma in the modern renderer,
// GLC_QWL_WorldGamma in the classic one.
static float GammaNeutral(void);

void QWL_Host_PlayerGamma(float *gamma, float *contrast)
{
	*gamma = bound(0.3f, v_gamma.value, 3);
	*contrast = bound(1, v_contrast.value, 3);
}

void QWL_Host_ShowScores(qbool show)
{
	sb_showscores = show;
}

qbool QWL_Host_ScoresUp(void)
{
	return sb_showscores || sb_showteamscores;
}

void QWL_Host_MenuSize(int *w, int *h)
{
	*w = menuwidth;
	*h = menuheight;
}

const char *QWL_Host_Binding(int k)
{
	return k >= 0 && k < QWL_HOST_KEYS && keybindings[k] ? keybindings[k] : "";
}

void QWL_Host_BringToFront(void)
{
	SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1");   // (Windows lets a window in the back take the front only when forced)
	VID_Restore();
	VID_NotifyActivity();
}

void QWL_Host_WorldGamma(void)
{
	float g, k;
	if (!QWL_Host_Flying() && !QWL_Host_Previewing() && !QWL_Host_EndOverlayUp()) return;
	if (GammaNeutral() < 1) return;   // the frame's in the player's gamma anyway
	QWL_Host_PlayerGamma(&g, &k);
	if (R_OldGammaBehaviour() && vid_gamma != 1.0f) {
		k = (float)pow(k, vid_gamma);
		g = g / vid_gamma;
	}
	if (fabs(g - 1) < 0.01f && k < 1.01f) return;
#ifdef RENDERER_OPTION_MODERN_OPENGL
	if (R_UseModernOpenGL()) {
		GLM_QWL_WorldGamma(g, k);
		return;
	}
#endif
#ifdef RENDERER_OPTION_CLASSIC_OPENGL
	if (R_UseImmediateOpenGL()) {
		GLC_QWL_WorldGamma(g, k);
	}
#endif
}

// ---------------------------------------------------------------------------
// SET UP MY QUAKE's live preview: the game itself in a frame on the page, the
// player's own view (their gun, every setting as it plays), the rest of the
// screen the menu. The page asks for it each frame it's drawn (the frame's
// rect), and for a game to show the whole time it's on: with none, a private
// local game on the map picked (`map`; dm2 till another is), ended
// (`disconnect`, which takes its server with it) when the wizard's left or
// nothing's asked for a while. KTX set up for it: spawn markers off,
// powerups on, practice mode (set again with every map: its commands put
// them back, PreviewFrame). The
// player can walk it in its frame: the keys and the mouse the game's, the
// screen still up over it, ESC giving them back. A game the player was already in is theirs: shown as it
// is, never ended, never changed.

#define PV_LINGER   8.0   // seconds a local game outlives the last ask (the menu closed, the console over it)

static int     pv_frame = -10;    // the frame the page last asked for the preview
static vrect_t pv_rect;           // ...where (the 3D view's units: vid)
static qbool   pv_was;            // it was on when the 3D view's rect was last worked out
static double  pv_map_asked;      // the last ask for a game to show (curtime; 0 none)
static qbool   pv_local;          // the game up is the preview's own
static char    pv_map[MAX_QPATH] = "dm2";   // ...its map
static int     pv_ktx_tries;      // commands sent for KTX's settings on this map
static double  pv_markers_next;   // when its KTX settings (spawn markers, powerups, practice) are next looked at (curtime)
static qbool   pv_walk;           // the player's walking it, the menu away

void QWL_Host_Preview(float x, float y, float w, float h)
{
	float kx = (float)vid.width / max(1, VID_RenderWidth2D()), ky = (float)vid.height / max(1, VID_RenderHeight2D());
	vrect_t r = { 0 };
	r.x = (int)(x * kx + 0.5f);
	r.y = (int)(y * ky + 0.5f);
	r.width = max(16, (int)(w * kx + 0.5f));
	r.height = max(16, (int)(h * ky + 0.5f));
	if (r.x != pv_rect.x || r.y != pv_rect.y || r.width != pv_rect.width || r.height != pv_rect.height) vid.recalc_refdef = true;
	pv_rect = r;
	pv_frame = cls.framecount;
}

qbool QWL_Host_Previewing(void)
{
	return cls.state == ca_active && (key_dest == key_menu || pv_walk) && m_state == m_qwleague && cls.framecount - pv_frame <= 2;
}

qbool QWL_Host_PreviewRect(vrect_t *r)
{
	if (!QWL_Host_Previewing()) return false;
	*r = pv_rect;
	return true;
}

void QWL_Host_PreviewMap(void)
{
	pv_map_asked = curtime;
	if (cls.state == ca_disconnected && !pv_local) {
		pv_local = true;
		Cbuf_AddText(va("map %s\n", pv_map));
	}
}

const char *QWL_Host_PreviewMapName(void)
{
	return pv_local ? pv_map : NULL;
}

void QWL_Host_PreviewSetMap(const char *map)
{
	if (!pv_local || !map || !map[0] || !strcasecmp(map, pv_map)) return;
	strlcpy(pv_map, map, sizeof(pv_map));
	pv_map_asked = curtime;
	Cbuf_AddText(va("map %s\n", pv_map));
}

void QWL_Host_PreviewWalk(void)
{
	if (!pv_local || cls.state != ca_active) return;
	pv_walk = true;
	key_dest = key_game;   // the keys and the mouse the game's; the screen stays up over it (M_Draw), the game in its frame
}

qbool QWL_Host_PreviewWalking(void)
{
	return pv_walk;
}

void QWL_Host_PreviewEnd(void)
{
	pv_map_asked = 0;
	pv_walk = false;
	if (pv_local) {
		pv_local = false;
		if (cls.state != ca_disconnected) Cbuf_AddText("disconnect\n");
	}
}

// Every frame: the 3D view's rect worked out again as the preview comes and
// goes; the preview's own game kept up while it's walked, its spawn markers
// turned off once it's in, ended once nothing's asked for it a while, and
// no longer taken for ours once another server (or a demo) has replaced it.
void QWL_Host_PreviewFrame(void)
{
	qbool on = QWL_Host_Previewing();
	if (on != pv_was) {
		pv_was = on;
		vid.recalc_refdef = true;
	}
	if (pv_local && cls.state >= ca_connected && (cls.demoplayback || cls.server_adr.type != NA_LOOPBACK)) {
		pv_local = false;   // replaced (a match joined, a replay): never that one's to send commands to or end
		pv_walk = false;
	}
	if (pv_walk) {   // ESC (the menu's own toggle) gives the page the keys back; anything else (the console, the game gone) ends it too
		if (key_dest != key_game || m_state != m_qwleague || !pv_local || cls.state != ca_active) pv_walk = false;
		else pv_map_asked = curtime;
	}
	// KTX as the preview wants it, and kept so: its map configs set it again
	// with every map (usermodes/default.cfg), a while after the map's in, and
	// its commands toggle (`spawn_show` steps through modes: off, on,
	// match...). Looked at all the time; one command at a time, the last one's
	// answer in first.
	if (pv_local && cls.state != ca_active) pv_ktx_tries = 0;   // a map on its way: tries anew
	if (pv_local && cls.state == ca_active && curtime >= pv_markers_next && pv_ktx_tries < 8) {   // (8 at most a map: KTX may say no)
		static const struct { const char *cvar; qbool on; const char *cmd; } want[] = {
			{ "k_spm_show",        false, "spawn_show" },   // no spawn markers
			{ "k_pow",             true,  "powerups" },     // powerups (quad, pent, ring) in the map
			{ "srv_practice_mode", true,  "practice" },     // practice mode: items as in a game, no match
		};
		int i;
		pv_markers_next = curtime + 0.5;
		for (i = 0; i < (int)(sizeof(want) / sizeof(*want)); i++) {
			cvar_t *v = Cvar_Find(want[i].cvar);
			if (v && (v->value != 0) != want[i].on) {
				Cbuf_AddText(va("cmd %s\n", want[i].cmd));
				pv_ktx_tries++;
				pv_markers_next = curtime + 1.5;
				break;
			}
		}
	}
	if (pv_local && cls.state == ca_disconnected && curtime - pv_map_asked > 2) pv_local = false;   // ended by something else
	if (pv_local && curtime - pv_map_asked > PV_LINGER) QWL_Host_PreviewEnd();
}

static float replay_neutral = 1;

void QWL_Host_SetReplayNeutral(float n)
{
	replay_neutral = bound(0.0f, n, 1.0f);
}

// How far gamma / contrast go to neutral now (0 the player's, 1 neutral): 1
// on the screen's pages, the console over them too (the screen still draws
// under it; in the player's gamma it all washed brighter, and the art's soft
// edges showed as edges); over a replay, how much of its controls show (the
// UI says each frame) — the game dims to neutral under them like a video
// player's, and comes back to the player's look as they fade.
static float GammaNeutral(void)
{
	qbool screen_keys = key_dest == key_menu || key_dest == key_console || pv_walk;   // (the screen's up over a walked preview too)
	if (QWL_Host_EndOverlayUp()) return 1;
	if (!(screen_keys && m_state == m_qwleague)) return 0;   // (the console over the game alone: m_state is m_none, the screen down)
	return QWL_Clip_Active() ? replay_neutral : 1;
}

float QWL_UI_Neutralize(float v)
{
	return v + (1 - v) * GammaNeutral();
}

// The tables QWL_TableFull was told of: their names copied (a live-reloaded
// UI's literals go with its DLL), each said once, in the console on the main
// thread — a worker's note waits for its next frame (QWL_Ambience_Frame).
#define TF_TABLES 32
static char         tf_name[TF_TABLES][64];
static int          tf_size[TF_TABLES];
static int          tf_noted;   // under tf_lock; an entry below it never changes again
static int          tf_said;    // main thread: those said so far
static SDL_SpinLock tf_lock;
static SDL_threadID main_thread;   // QWL_Host_Init's

static void TableFull_Say(void)
{
	int n;
	SDL_AtomicLock(&tf_lock);
	n = tf_noted;
	SDL_AtomicUnlock(&tf_lock);
	for (; tf_said < n; tf_said++) {
		Com_Printf("&cf00qwl&r: %s is full (%d): raise it\n", tf_name[tf_said], tf_size[tf_said]);
	}
}

void QWL_TableFull(const char *table, int size)
{
	int i;
	SDL_AtomicLock(&tf_lock);
	for (i = 0; i < tf_noted && strncmp(tf_name[i], table, sizeof(tf_name[i]) - 1); i++) {
	}
	if (i == tf_noted && i < TF_TABLES) {
		strlcpy(tf_name[i], table, sizeof(tf_name[i]));
		tf_size[i] = size;
		tf_noted++;
	}
	SDL_AtomicUnlock(&tf_lock);
	if (main_thread && SDL_ThreadID() == main_thread) TableFull_Say();
}

// ---------------------------------------------------------------------------
// the UI's sounds

// The local player's channel `entchannel` while it's sounding, NULL when
// it isn't (an engine-wide stop, a map change, can end one any time). Under
// S_LockMixer: the audio thread ends a sound as it mixes.
static channel_t *Local_Channel(int entchannel)
{
	int i;
	for (i = NUM_AMBIENTS; i < NUM_AMBIENTS + MAX_DYNAMIC_CHANNELS; i++)
		if (channels[i].sfx && channels[i].entnum == cl.playernum + 1 && channels[i].entchannel == entchannel) return &channels[i];
	return NULL;
}

// ---------------------------------------------------------------------------
// KTX's warmup and countdown

// KTX's tick is the countdown's when a second was said this near. It says one a second, and a second's tick reaches us
// just ahead of that second's own print (stuffed straight to the client; the print goes out with the frame's
// datagram), so it's told by the second before's, about 1 s old: half a second to spare. A countdown begun at 5 or
// under has no second before its first tick: that one plays (our matches count from 15).
#define COUNT_TICK_NEAR 1.5

static int    count_left;   // the seconds left as KTX last said them (0: not said)
static double count_at;     // ...when (curtime)
static qbool  count_ours;   // the server's a QWLeague match's: its countdown ours to draw (QWL_Host_CountdownOurs)
static qwl_warmup_t warm;   // the warmup as KTX last said it (total 0: not said, or the countdown's begun)...
static double warm_at;      // ...when (curtime)

qbool QWL_Host_CenterPrint(const char *str)
{
	qwl_warmup_t w;
	int n;
	if (!count_ours || !str) return false;   // (not ours: KTX's print as it is)
	if (QWL_ParseWarmup(str, &w)) {
		warm = w;
		warm_at = curtime;
		return true;
	}
	if (!(n = QWL_ParseCountdown(str))) return false;   // (neither: KTX's print as it is)
	count_left = n;
	count_at = curtime;
	warm.total = 0;   // (the warmup's over: the countdown in its place at once)
	return true;
}

qbool QWL_Host_Warmup(qwl_warmup_t *out, double *said_at)
{
	if (!warm.total) return false;
	*out = warm;
	*said_at = warm_at;
	return true;
}

int QWL_Host_Countdown(double *said_at)
{
	*said_at = count_at;
	return count_left;
}

void QWL_Host_CountdownOurs(qbool ours)
{
	count_ours = ours;
	if (ours) return;
	count_left = 0;   // (off the match's server: nothing of its warmup or countdown left to draw or sound)
	warm.total = 0;
}

// ---------------------------------------------------------------------------
// who's ready in KTX's warmup, for the scoreboard

// KTX says it in the game's prints only ("<name> is ready" / "... is not
// ready"), so it's known from the lines heard since joining this server: a
// player who readied before you came is taken as not ready till they say so
// again. The scoreboard has a READY column at its right while it's on, a
// tick under it for each player ready.
#define READY_CHAR  8      // the scoreboard's character cell (sbar.c's FONT_WIDTH)...
#define READY_COL   6      // ...the column this many of them wide...
#define READY_TICK  7.0f   // ...a ready player's tick this many pixels across...
#define READY_LINE  2.0f   // ...its strokes this thick

static struct {
	int  servercount;            // the server they're for (a new one: none heard yet)
	int  userid[MAX_CLIENTS];    // a slot's player as last heard (its userid: a slot reused isn't them)...
	qbool ready[MAX_CLIENTS];    // ...whether they're ready
} host_ready;

// The table, fresh for a new server (or a reconnect).
static void Ready_Sync(void)
{
	if (host_ready.servercount == cl.servercount) return;
	memset(&host_ready, 0, sizeof(host_ready));
	host_ready.servercount = cl.servercount;
}

void QWL_Host_Print(const char *s)
{
	char name[MAX_SCOREBOARDNAME];
	int r = s ? QWL_ParseReady(s, name, sizeof(name)) : -1, i;
	if (r < 0) return;
	Ready_Sync();
	for (i = 0; i < MAX_CLIENTS; i++) {
		if (cl.players[i].spectator || strcmp(cl.players[i].name, name)) continue;
		host_ready.userid[i] = cl.players[i].userid;
		host_ready.ready[i] = r == 1;
	}
}

// KTX's warmup on (its serverinfo's status neither the countdown nor the game).
static qbool Ready_Warmup(void)
{
	const char *st = Info_ValueForKey(cl.serverinfo, "status");
	return cls.state == ca_active && st[0] && strcmp(st, "Countdown") && !strstr(st, "min left");
}

// A token's colour (qwl_theme.h's hex) at alpha (0..1).
static color_t Ready_Colour(int hex, float alpha)
{
	return RGBA_TO_COLOR((hex >> 16) & 0xff, (hex >> 8) & 0xff, hex & 0xff, (byte)(255 * alpha));
}

qbool QWL_Host_Ready(int slot)
{
	if (slot < 0 || slot >= MAX_CLIENTS || !Ready_Warmup()) return false;
	Ready_Sync();
	return host_ready.ready[slot] && host_ready.userid[slot] == cl.players[slot].userid;
}

int QWL_Host_ScoreboardReadyW(void)
{
	return Ready_Warmup() ? READY_COL * READY_CHAR : 0;
}

void QWL_Host_ScoreboardReadyHead(int right, int y, float scale, float alpha, qbool proportional)
{
	if (!Ready_Warmup()) return;
	Draw_SStringAligned(right - READY_COL * READY_CHAR, y, "ready", scale, alpha, proportional, text_align_center, right);
}

void QWL_Host_ScoreboardReady(int slot, int right, int y, float alpha)
{
	float cx = right - READY_COL * READY_CHAR / 2.0f, cy = y + READY_CHAR / 2.0f, h = READY_TICK / 2;   // the tick on the column's middle
	color_t c;
	if (!QWL_Host_Ready(slot) || cl.players[slot].spectator || !isfinite(alpha)) return;
	c = Ready_Colour(QWL_HEX_WIN, bound(0.0f, alpha, 1.0f));
	Draw_AlphaLineRGB(cx - h, cy, cx - h / 3, cy + h * 0.7f, READY_LINE, c);   // its short stroke, down...
	Draw_AlphaLineRGB(cx - h / 3, cy + h * 0.7f, cx + h, cy - h * 0.8f, READY_LINE, c);   // ...and its long one up
}

qbool QWL_Host_Recorded(void)
{
	return cls.demoplayback && cls.mvdplayback != QTV_PLAYBACK;
}

qbool QWL_Host_CountdownTick(const char *s)
{
	return count_left && curtime - count_at < COUNT_TICK_NEAR && !strcmp(s, "play buttons/switch04.wav\n");
}

qbool QWL_Host_LocalSoundPlaying(int entchannel)
{
	qbool on;
	S_LockMixer();
	on = Local_Channel(entchannel) != NULL;
	S_UnlockMixer();
	return on;
}

// The ambience never louder than at this game volume: a fresh install's
// volume (ezQuake's 0.7, set for gunfire) made a calm loop blare, while
// players keep theirs far lower (0.05 is common), and there it's as baked.
#define AMBIENCE_CAP 0.15f

// The ambience's share of the channel's full level: qwl_ambience's, the cap's.
static float Ambience_Level(void)
{
	float own = isfinite(qwl_ambience.value) ? bound(0.0f, qwl_ambience.value, 1.0f) : 0.0f;   // (nonsense: off, as `want` takes it)
	float volume = s_volume.value;
	return volume > AMBIENCE_CAP && isfinite(volume) ? own * AMBIENCE_CAP / volume : own;
}

// The loops the screen's ambience plays: its own, or the vote's bed while
// the lobby's vote is up (QWL_Host_AmbienceVote); one at a time, the one
// going faded out before the next fades in.
enum { AMBIENCE_SCREEN, AMBIENCE_VOTE, AMBIENCE_LOOPS };
static const char *const ambience_files[AMBIENCE_LOOPS] = { "qwl/ambience.wav", "qwl/vote_bed.wav" };
#define AMBIENCE_VOTE_HOLD 0.1    // the vote's bed wanted while the lobby asked for it this recently (s)...
#define AMBIENCE_IN        1.5f   // ...a loop faded in over this...
#define AMBIENCE_OUT       0.6f   // ...the screen's out over this; the vote's over what the lobby asks...
#define AMBIENCE_OUT_MAX   10.0f  // ...at most this
#define AMBIENCE_STEP_MAX  0.05   // a frame moves a fade on as far as the clock went since the last, this much at most: frames
                                  // run while it stands still (VOTE CLOSED's loads: the mixer stood still too) don't move it

static double ambience_vote_at = -1;   // the lobby's last ask for the vote's bed (curtime; -1 none)...
static float  ambience_vote_out = AMBIENCE_OUT;   // ...the fade it wants once it lets go (s)

void QWL_Host_AmbienceVote(float out)
{
	ambience_vote_at = curtime;
	ambience_vote_out = isfinite(out) ? bound((float)AMBIENCE_VOTE_HOLD, out, AMBIENCE_OUT_MAX) : AMBIENCE_OUT;
}

void QWL_Ambience_Frame(void)
{
	static float k;              // its level: 0 silent .. 1 as baked
	static qbool screen_behind;  // the screen up, or the console opened over it (the screen still under it)
	static int on;               // the loop playing (AMBIENCE_*)
	static double last;          // the clock (curtime) the last frame
	int loop = ambience_vote_at >= 0 && curtime - ambience_vote_at < AMBIENCE_VOTE_HOLD ? AMBIENCE_VOTE : AMBIENCE_SCREEN;
	float out = on == AMBIENCE_VOTE ? ambience_vote_out - (float)AMBIENCE_VOTE_HOLD : AMBIENCE_OUT;   // (its letting go seen this late)
	float dt = (float)bound(0.0, curtime - last, AMBIENCE_STEP_MAX);
	qbool want;
	channel_t *ch;
	sfx_t *sfx;
	TableFull_Say();   // what workers found full, said here
	last = curtime;
	if (key_dest == key_menu) screen_behind = m_state == m_qwleague;
	else if (key_dest != key_console) screen_behind = false;
	want = screen_behind && !QWL_Clip_Active() && qwl_ambience.value > 0 && loop == on;   // (another wanted: this one out first)
	if (!snd_initialized || !snd_started) return;
	k = want ? min(1.0f, k + dt / AMBIENCE_IN) : max(0.0f, k - dt / max(out, 0.01f));
	if (k <= 0) {
		if (QWL_Host_LocalSoundPlaying(QWL_SND_CHAN_AMBIENCE)) S_StopSound(cl.playernum + 1, QWL_SND_CHAN_AMBIENCE);
		on = loop;   // (silent: the one wanted is next)
		return;
	}
	// (upstream's S_PrecacheSound takes no const; it only reads the name)
	if (!QWL_Host_LocalSoundPlaying(QWL_SND_CHAN_AMBIENCE) && (sfx = S_PrecacheSound((char *)ambience_files[on])) != NULL)
		S_StartSound(cl.playernum + 1, QWL_SND_CHAN_AMBIENCE, sfx, vec3_origin, 1.0f / 255, 0);   // at the least it can start at
	S_LockMixer();   // (the start and stop above take it themselves)
	if ((ch = Local_Channel(QWL_SND_CHAN_AMBIENCE)) != NULL)
		ch->master_vol = (int)(255 * sinf(k * (float)M_PI / 2) * Ambience_Level());   // (equal-power: held, then let go)
	S_UnlockMixer();
}

void QWL_Host_GameServer(char *dst, size_t n)
{
	const char *at = cls.servername;
	if (connected_via_proxy) {   // the server is prx's last hop, as CL_Reconnect_f reads it
		const char *prx = Info_ValueForKey(cls.userinfo, "prx"), *last = strrchr(prx, '@');
		at = last ? last + 1 : prx;
	}
	strlcpy(dst, at, n);
}

static char match_server[MAX_OSPATH];   // your match's server ("" none)...
static char match_proxy[MAX_OSPATH];    // ...and the proxy it's joined through ("" direct)

void QWL_Host_SetMatchServer(const char *server, const char *proxy)
{
	strlcpy(match_server, server, sizeof(match_server));
	strlcpy(match_proxy, proxy, sizeof(match_proxy));
}

// Whether the address the client talks to is one of the match's proxy and
// your own (cl_proxyaddr's first hop: a typed reconnect goes through that).
static qbool At_Proxy(void)
{
	const char *own = cl_proxyaddr.string;
	size_t hop = strcspn(own, "@");
	if (match_proxy[0] && !strcmp(cls.servername, match_proxy)) return true;
	return hop > 0 && strlen(cls.servername) == hop && !strncmp(cls.servername, own, hop);
}

// By the address talked to first: connected_via_proxy and prx outlive their
// connection when the next isn't `connect`'s (tcpconnect, a Qizmo's).
qbool QWL_Host_OnMatchServer(void)
{
	char at[MAX_OSPATH];
	if (!match_server[0] || cls.demoplayback || com_serveractive) return false;
	if (!strcmp(cls.servername, match_server)) return true;
	if (!connected_via_proxy || !At_Proxy()) return false;
	QWL_Host_GameServer(at, sizeof(at));
	return !strcmp(at, match_server);
}

void QWL_Host_SayNoPrediction(void)
{
	if (!QWL_Host_OnMatchServer()) return;
	Com_Printf("&cf80Weapon prediction is off for this match:&r cl_download_csprogs is 0. Set it to 1 and reconnect to turn it on.\n");
}

// The engine's own copy of the module the serverinfo names, in the game's
// folder and without its extension (as CSQC_Client_DlPath has it), into
// (dst, n). false: it names none whole, or the name doesn't fit.
static qbool Module_Copy(char *dst, size_t n)
{
	const char *sum = Info_ValueForKey(cl.serverinfo, "*csprogs");
	char *end;
	unsigned long crc = strtoul(sum, &end, 0);
	long size;
	int len;
	if (!sum[0] || *end || !crc || crc > 0xffffffffUL) return false;
	size = strtol(Info_ValueForKey(cl.serverinfo, "*csprogssize"), NULL, 0);
	if (size <= 0 || size > INT_MAX) return false;
	len = snprintf(dst, n, "csprogsvers/%lx_%ld", crc, size);
	return len > 0 && (size_t)len < n;
}

// The mark beside that copy: a file no download can make, as .qwl isn't among
// the kinds cl_allow_downloads takes. NULL: there's none to open or make.
static FILE *Mark_Open(const char *copy, const char *mode)
{
	char path[MAX_OSPATH * 2];
	int len = snprintf(path, sizeof(path), "%s/%s.qwl", cls.gamedir, copy);
	return len > 0 && (size_t)len < sizeof(path) ? fopen(path, mode) : NULL;
}

void QWL_Host_KeepMatchModule(const char *loaded)
{
	char copy[MAX_QPATH];
	size_t len;
	FILE *f;
	if (!QWL_Host_OnMatchServer() || !Module_Copy(copy, sizeof(copy))) return;
	len = strlen(copy);
	if (strncmp(loaded, copy, len) || strcmp(loaded + len, ".dat")) return;   // another file than the one it names
	f = Mark_Open(copy, "wb");
	if (!f || fclose(f) != 0) Com_Printf("&cf00qwl&r: can't mark %s: demos of this match need cl_pext_csqc 1 to play\n", loaded);
}

qbool QWL_Host_DemoModuleOurs(void)
{
	char copy[MAX_QPATH];
	FILE *f;
	if (!cls.demoplayback || cls.mvdplayback || !Module_Copy(copy, sizeof(copy))) return false;
	f = Mark_Open(copy, "rb");
	if (!f) return false;
	fclose(f);   // (opened to read: nothing to lose)
	return true;
}

void QWL_Host_Init(void)
{
	static qbool done = false;
	cvar_t *vars[] = { &qwl_startui, &qwl_font, &qwl_autoshot, &qwl_autoshot_only, &qwl_tier_preview, &qwl_fxlab, &qwl_hexframe,
	                   &qwl_page_time, &qwl_ui_scale, &qwl_mouse_dpi, &qwl_ambience };
	int i;

	if (done) {
		return;
	}
	done = true;
	main_thread = SDL_ThreadID();
	QWL_Pack_Report();   // (the mount ran with the filesystem, before the console)
	QWL_Update_Report();   // (...as an update put in place did)
#ifndef _WIN32
	signal(SIGPIPE, SIG_IGN);   // a socket closed under a write: an error to handle, not the client's end (c-standard §14). Before any thread.
#endif
	Cvar_SetCurrentGroup(CVAR_GROUP_MENU);
	for (i = 0; i < (int)(sizeof(vars) / sizeof(vars[0])); i++) {
		Cvar_Register(vars[i]);
	}
	Cvar_ResetCurrentGroup();
	for (i = 0; i < (int)(sizeof(commands) / sizeof(commands[0])); i++) {
		Cmd_AddCommand((char *)commands[i], Command_f);
	}
#ifdef QWL_HOT
	for (i = 0; i < (int)(sizeof(dev_commands) / sizeof(dev_commands[0])); i++) {
		Cmd_AddCommand((char *)dev_commands[i], Command_f);
	}
#endif
	// every background thread now (qwl_pool.h): one made mid-session, with the
	// GPU driver's frames queued, held the driver up ~100 ms (a ladder's first
	// animated cover). The API starts its own pool in QWL_API_Init.
	QWL_Clip_Init();   // (its lock, before any job of its)
	QWL_Import_Init();   // (...as the import's)
	QWL_Update_Init();   // (...the update's)
	QWL_Trophy_Init();   // (...and the trophies')
	QWL_Orb_Init();
	QWL_Config_Init();
	QWL_Jobs_Start();
	QWL_API_Init(); // launcher env / saved session -> who am I
	QWL_Update_Check();   // (a job, on the API: after both)
	QWL_PicLoad_Start();
	QWL_Model3D_Start();
	QWL_Stream_Start();
	QWL_Voice_Init();
}

int QWL_Host_KeyFor(const char *cmd, int *more)
{
	int nkeys = (int)(sizeof(keybindings) / sizeof(keybindings[0]));
	int k, first = -1;

	if (more) *more = 0;
	for (k = 0; k < nkeys; k++) {
		if (!keybindings[k] || strcasecmp(keybindings[k], cmd)) continue;
		if (first < 0) first = k;
		else if (more) (*more)++;
	}
	return first;
}

qbool QWL_Host_KeyRepeating(int key)
{
	int nkeys = (int)(sizeof(key_repeats) / sizeof(key_repeats[0]));
	return key >= 0 && key < nkeys && key_repeats[key] > 1;
}
