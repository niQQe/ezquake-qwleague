/*
Fuzz target: an API answer. Every request answered with the input, and
every read the client makes asked for once, so each area's parser takes it
apart: through the real cache and the jobs it runs (here, where submitted).
The stub clock jumps a day a run, so every snapshot is due again. The servers
to ping are parsed straight off the input (their sweep would ping what it
read), who you are (what signing in reads), and a direct message (the
event stream's data, and a send's answer), a lobby room's word, a match
report's comments changed, a custom lobby's removal, a match's answer (a
queued one's, an arranged one's) and the queue's heartbeat (the matchmaking
parsers), and a voice ticket.
The seed corpus is the answers in fixtures/api/.
*/

#include "quakedef.h"
#include "qwl_api.h"
#include "qwl_api_internal.h"
#include "qwl_test.h"
#include "fake_api.h"
#include "../../src/qwleague/engine/api/qwl_api_pings.c"   // (its parser is static: reached from here; run.sh's APISRC leaves it out)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static qbool started;
	int pass;
	static qwl_ladder_t ladder; static qwl_feed_t feed; static qwl_seasons_t seasons; static qwl_season_t season;
	static qwl_season_maps_t smaps; static qwl_clans_t clans; static qwl_clan_detail_t clan; static qwl_clips_t clips;
	static qwl_tourns_t tourns; static qwl_tdetail_t td; static qwl_tstand_t st; static qwl_tfixes_t fx;
	static qwl_tbracket_t br; static qwl_tteams_t tt; static qwl_upcoming_t up; static qwl_lives_t lives;
	static qwl_changes_t changes; static qwl_changes_seen_t seen; static qwl_regions_t regions; static qwl_qstats_t qs;
	static qwl_sysmsg_t sys; static qwl_find_t find; static qwl_friends_t fr; static qwl_freqs_t frq;
	static qwl_notifs_t nt; static qwl_matchrep_t rep; static qwl_profile_t prof; static qwl_career_t career;
	static qwl_achs_t achs; static qwl_relics_t relics; static qwl_pmatches_t pm; static qwl_pseason_t ps;
	static qwl_highlights_t hl;
	static qwl_reward_t rw;
	static qwl_sachs_t sachs;
	static qwl_chat_list_t chats;
	static qwl_chat_thread_t chat;
	static qwl_room_chat_t room;
	static qwl_comments_t comments;
	static qwl_custom_t custom; static qwl_cl_pool_t cpool; static qwl_cl_cands_t cands; static qwl_cl_pends_t pends;
	static qwl_tmine_t tmine; static qwl_tinbox_t tinbox;
	static qwl_cgames_t cgames; static qwl_cupcoming_t cnext; static qwl_cinvites_t cinv; static qwl_myclans_t myclans;
	static qwl_pstats_t pstats, tstats; static qwl_pleader_t pleader;
	static const qwl_stats_of_t of_ladder = { "4on4", "eu", 0, NULL, 0 }, of_tourn = { NULL, NULL, 0, "t", 0 };
	static const qwl_stat_sort_t by_eff = { QWL_ST_EFF, false };
	static qwl_pracstate_t prac; static qwl_pracmaps_t pracmaps;
	static qwl_my_pings_t mine; static qwl_best_ping_t best; static qwl_cap_offer_t offer;
	static qwl_voice_ticket_t vt;   // (read back: a READY one must hold an address to reach)
	if (!started) {
		Fake_Start(0);
		qwla_me.id = 1;   // (so a message can be to you, or yours)
		started = true;
	}
	qwl_test_clock += 86400;
	Fake_Answer((const char *)data, size);
	for (pass = 0; pass < 2; pass++) {   // asked for, the jobs run, read back
		QWL_API_Ladder("1on1", "eu", 0, &ladder);
		QWL_API_Feed("", "", -1, 0, &feed);
		QWL_API_Seasons(&seasons);
		QWL_API_Season(&season);
		QWL_API_SeasonMaps(&smaps);
		QWL_API_Clans("4on4", &clans);
		QWL_API_ClanDetail("4on4", "c", &clan);
		QWL_API_Clips(NULL, "new", "", &clips);
		QWL_API_Tournaments(&tourns);
		QWL_API_Tournament("t", &td);
		QWL_API_TStandings("t", 1, &st);
		QWL_API_TFixtures("t", &fx);
		QWL_API_TBracket("t", 1, &br);
		QWL_API_TTeams("t", &tt);
		QWL_API_PlayerStats(&of_ladder, by_eff, 0, &pstats);
		QWL_API_PlayerStats(&of_tourn, by_eff, 0, &tstats);
		QWL_API_StatLeader(&of_ladder, QWL_ST_KD, &pleader);
		QWL_API_TMine("t", &tmine);
		QWL_API_TChallenges(&tinbox);
		QWL_API_Upcoming(&up);
		QWL_API_ActiveGames(&lives);
		QWL_API_Changes(&changes);
		QWL_API_ChangesSeen(&seen);
		QWL_API_Regions(&regions);
		QWL_API_QueueStats(&qs);
		QWL_API_SystemMessage(&sys);
		QWL_API_FindPlayers("be", &find);
		QWL_API_Friends(&fr);
		QWL_API_FriendRequests(&frq);
		QWL_API_Notifs(&nt);
		QWL_API_MatchReport(1, &rep);
		QWL_API_MatchComments(1, &comments);
		QWL_API_SessionHighlights(1, &hl);
		QWL_API_Profile("p", &prof);
		QWL_API_Career("p", "1on1", 0, QWL_GT_QP, &career);
		QWL_API_Achievements("p", &achs);
		QWL_API_SessionAchievements(1, &sachs);
		QWL_API_Relics("p", &relics);
		QWL_API_ProfileSeasonMatches("p", 5, &pm);
		QWL_API_ProfileSeason("p", 5, &ps);
		QWL_API_MyPings("eu", &mine);
		QWL_API_CapOffer(&offer);
		QWL_API_BestPing("eu", &best);
		QWL_API_Runes();
		QWL_API_Price("cover-7", 0);
		QWL_API_OnSale("cover-7");
		QWL_API_MatchReward(1, &rw);
		QWL_API_ChatSend(2, "p", "x");   // (its answer: the input)
		QWL_API_RoomSay(1, 1, false, "x");   // (the same)
		QWL_API_CommentPost(1, 0, "x");
		QWL_API_CommentVote(1, 1, 1);
		QWL_API_CommentReact(1, 1, 0);
		QWL_API_ClanGames(1, QWL_CGAMES_OFFICIAL, 20, &cgames);
		QWL_API_ClanUpcoming(1, &cnext);
		QWL_API_ClanInvites(1, &cinv);
		QWL_API_MyClans(&myclans);
		QWL_API_PracState(1, &prac);
		QWL_API_PracMaps(1, &pracmaps);
		QWL_API_Custom(&custom);
		QWL_API_CustomPool("aim", &cpool);
		QWL_API_CustomCandidates(7, "", &cands);
		QWL_API_CustomInvites(&pends);
		if (pass == 0) QWL_API_VoiceTicket(1);   // (its answer: the input; read back below)
		Fake_Drain();
	}
	vt = QWL_API_VoiceTicketResult();
	// (READY: only what the relay can be reached at)
	if (vt.state == QWL_VTICKET_READY && (!QWLA_Chars(vt.host, ".-") || vt.port <= 0 || vt.port > 65535)) abort();
	Fake_Answer(NULL, 0);
	{
		static qwla_ping_target_t pt[QWL_PINGS];
		static char body[65536];
		qwl_me_t me;
		json_t *root = json_loadb((const char *)data, size, 0, NULL);
		if (size < sizeof(body)) {   // (who you are: a string, as the request's buffer hands it over)
			memcpy(body, data, size);
			body[size] = '\0';
			QWLA_ParseMe(body, &me);
			QWLA_ChatEvent(body);   // (a `dm` event's data: the stream hands it over as a string too)
			QWLA_RoomEvent(body);   // (a `lobby_chat` event's, the same way)
			QWLA_CommentsEvent(body);   // (a `match_comments_updated` event's)
			QWLA_CapOfferEvent(body);   // (a `cap_offer` event's)
			QWLA_CustomEvent("custom_removed", body);   // (a custom lobby's word, the same way)
			QWL_API_ChatList(&chats);
			QWL_API_ChatThread(2, &chat);
			QWL_API_RoomChat(1, &room);
		}
		if (root) {
			Parse_Targets(root, pt, QWL_PINGS);
			SDL_LockMutex(qwla_mutex);
			QWLA_MMSession(root, 0);   // (a match's answer: the session's parser, straight)
			QWLA_MMBeat(root, 0);      // (the heartbeat's)
			SDL_UnlockMutex(qwla_mutex);
			json_decref(root);
		}
	}
	return 0;
}
