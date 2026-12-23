#!/usr/bin/env bash
# Captures the API's public answers the client parses into api/*.json, the
# fixtures test_api.c reads and fuzz_api.c starts from: public reads only,
# from the live site by default (it has the data; QWL_FIXTURE_API to point
# it elsewhere). A player, a clan, a match and a tournament are picked from
# the listings. What needs a session (active games, friends, notifications,
# the shop, your pings ...) is written by hand in api/ and left alone here; so are the
# answers a tournament's player gets (session_arranged, fixtures_play,
# tourn_mine, challenges_mine), dumped from the backend's own test setup (a
# fixture's lobby mid-veto, its challenges) by its serializer. Rerun when
# the API's answers change shape.
set -euo pipefail
API="${QWL_FIXTURE_API:-https://qwleague.com}"
OUT="$(cd "$(dirname "$0")" && pwd)/api"
get() {
	if curl -fsS --max-time 20 "$API$1" -o "$OUT/$2.json.part"; then mv "$OUT/$2.json.part" "$OUT/$2.json"; echo "  $2 <- $1"
	else rm -f "$OUT/$2.json.part"; echo "  $2: $1 not read (a session's, or down): kept as it was"; fi
}
pick() { python3 -c "import json,sys; d=json.load(open('$OUT/$1.json')); print($2)"; }

get "/api/leaderboard?mode=1on1&region=eu&limit=20" leaderboard
get "/api/matches?limit=10&offset=0" matches
get "/api/stats/players?mode=4on4&region=eu&sort=efficiency&order=desc&limit=10&offset=0" stats_players
get "/api/season" season
get "/api/seasons" seasons
get "/api/season/maps" season_maps
get "/api/upcoming" upcoming
get "/api/queue/stats" queue_stats
get "/api/regions" regions
get "/api/system-message" sysmsg
get "/api/changelog/all" changelog_all
get "/api/clips?limit=10&offset=0&sort=new" clips
get "/api/clans?mode=4on4" clans
get "/api/tournaments?limit=10&offset=0" tournaments
get "/api/players/search?q=be&limit=8" find

user=$(pick leaderboard "d['items'][0]['username']")
match=$(pick matches "next((m['id'] for m in d['items'] if m.get('series')), d['items'][0]['id'])")
clan=$(pick clans "d['items'][0]['slug']")
tourn=$(pick tournaments "d['items'][0]['slug']")
enc() { python3 -c "import urllib.parse,sys; print(urllib.parse.quote(sys.argv[1], safe=''))" "$1"; }
u=$(enc "$user")

get "/api/matches/$match" match
session=$(pick match "d.get('session_id') or 0")
get "/api/sessions/$session/highlights" highlights
get "/api/clans/4on4/$clan" clan
clanid=$(pick clan "d['id']")
get "/api/clans/$clanid/games?type=official&limit=20&offset=0" clan_games
get "/api/clans/$clanid/upcoming" clan_upcoming
# a clan's pracs: the first clan in the list that has played any (most haven't)
for pc in $(pick clans "' '.join(str(c['id']) for c in d['items'])"); do
	if curl -fsS --max-time 20 "$API/api/clans/$pc/games?type=prac&limit=20&offset=0" | python3 -c "import json,sys; sys.exit(0 if json.load(sys.stdin)['items'] else 1)"; then
		get "/api/clans/$pc/games?type=prac&limit=20&offset=0" clan_pracs
		break
	fi
done
get "/api/user/$u/stats?region=eu" user_stats
get "/api/user/$u/career?mode=1on1" career
season=$(pick season "d['season']['id']")
get "/api/user/$u/matches?limit=10&season_id=$season" user_matches
get "/api/user/$u/achievements" achievements
get "/api/user/$u/relics" relics
get "/api/user/$u/clips?limit=10&offset=0" user_clips
get "/api/tournaments/$tourn" tournament
div=$(pick tournament "(d.get('divisions') or [{'id': 0}])[0]['id']")
get "/api/tournaments/$tourn/divisions/$div/standings" standings
get "/api/tournaments/$tourn/divisions/$div/bracket" bracket
get "/api/tournaments/$tourn/fixtures?stage=all" fixtures
get "/api/tournaments/$tourn/teams" teams
get "/api/tournaments/$tourn/leaderboard?division_id=0&sort=efficiency&order=desc&limit=10&offset=0" tourn_stats
