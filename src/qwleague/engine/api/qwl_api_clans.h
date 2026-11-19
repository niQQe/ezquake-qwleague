/*
QWLeague API client: the public interface's part for clans: the directory
and a clan's page (qwl_api_clans.c). Part of qwl_api.h, which includes it
(after what it needs): include that, not this.
*/
#ifndef QWL_API_CLANS_H
#define QWL_API_CLANS_H

#ifndef QWL_API_H
#error "qwl_api_clans.h is a part of qwl_api.h: include that"
#endif

// Clans: GET /api/clans?mode= (the directory) and /api/clans/<mode>/<slug>.
#define QWL_CLANS_MAX     40
#define QWL_CLAN_BRIEF    6
#define QWL_CLAN_MEMBERS  12
#define QWL_CLAN_COUNTRIES 16
typedef struct { char username[40], avatar[32]; qbool online; } qwl_clan_brief_t;
typedef struct {
	int    id;
	char   name[48], team[32], slug[48], mode[8], country[4];   // team: raw QW text (colour chars)
	int    topcolor, bottomcolor;
	double created_at;
	int    member_count, online_count;
	char   tagline[200];
	int    brief_count;
	qwl_clan_brief_t brief[QWL_CLAN_BRIEF];
} qwl_clan_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	char  mode[8];
	int   count, total_clans, total_members, total_online;
	qwl_clan_t clans[QWL_CLANS_MAX];
	int   country_count;
	char  country[QWL_CLAN_COUNTRIES][4];
	char  error[QWL_ERROR_LEN];
} qwl_clans_t;
typedef struct {
	int    user_id;
	char   username[40], avatar[32], cover[32], frame[32], country[4];
	double joined_at;
	qbool  online;
} qwl_member_t;
typedef struct {
	qwl_ladder_state_t state;
	char  key[96];
	int   gen;            // bumped whenever the snapshot changes: copy only then
	char  mode[8], slug[48];
	qwl_clan_t clan;
	char  info[300];
	int   captain_id, member_count;
	qwl_member_t members[QWL_CLAN_MEMBERS];
	char  error[QWL_ERROR_LEN];
} qwl_clan_detail_t;
// Snapshots, fetched on first ask and refreshed after a minute; out keeps its
// copy between frames (zeroed to begin with) and is refreshed only when the
// snapshot changes.
void QWL_API_Clans(const char *mode, qwl_clans_t *out);
void QWL_API_ClanDetail(const char *mode, const char *slug, qwl_clan_detail_t *out);

#endif
