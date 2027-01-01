# QWLeague client — known debt

These break a rule in [c-standard.md](c-standard.md) and stay until they're next touched. Fix one when
you're in it and delete its line; never add to the list without a reason.
Counts are as of this file's last edit.

**Tooling**
- **What the tests can't reach yet.**
  - The thread sanitizer covers the API's cache, not the picture, stream
    and model loaders or voice's worker: those need the engine, and aren't
    split from it yet.
  - The voice wire's AES-GCM and its session key's HMAC (Windows' bcrypt)
    are tested only against a live relay (`tools/voice/qwl_voice_probe.c`),
    with no known-answer test of the key (the relay's tests have its vector).
  - `gcc -fanalyzer` (the check's) reaches only the engine files the tests
    build natively; the rest need the engine.
  - Parsers of outside data with no test or fuzz target: the clip
    resolver's answers (`Resolve_Match` / `Resolve_Analysis`, `qwl_clip.c`),
    the session and prefs files (`qwl_api.c`), and KTX's `//qwl orb` and
    `//qwl orbof` lines (`QWL_Orb_Tell`, `QWL_Orb_TellOf`, `qwl_orb.c`):
    each needs splitting from its engine-tied unit to be tested.
  - Local fuzzing isn't coverage-guided (no clang on our machines); CI's
    is.
  - Untested where they run: the sign-in fields' Latin-1 fold and the
    league name's save (`Login_Utf8` / `Bytes_Utf8`, `QWL_API_SetNick`,
    `qwl_api_auth.c`) and the 401 re-check (`QWLA_TakeRefused`,
    `qwl_api_http.c`), since the tests' fake replaces the transport and the
    auth unit isn't in their build; and the match flow's series rules
    (`Result_SeriesOn`'s clinch and fixed series, `qwl_match_result.c`), when
    a watched map's end is taken (`Watch_Think`, `qwl_match_watch.c`) and
    which mouse events the screen keeps from the engine
    (`Menu_QWLeague_Mouse_Event`, `qwl_screen.c`: a release kept leaves a
    `+attack` held), which keys open the console over it
    (`Menu_QWLeague_Key`, same file) and which end a search
    (`Play_Key`, `qwl_page_play.c`), since `match/`, `pages/` and `screen/`
    build only into the client;
    and the trophies' fetch (`Fetch_Job`, `FetchFile`, `Holds`,
    `qwl_trophy.c`), tied to the download and the pools: its row's parser is
    tested (`Trophies`, `TrophyHostile` in `test_api.c`), and the file hash
    it checks with (`QWL_Sha256_File`, `test_sha256.c`).
- **No format checking** on `Com_Printf` and `va` (upstream's, declared
  without the printf attribute), so `-Werror=format` checks none of their
  calls.
- **The check's strict pass runs syntax-only on the Release mingw
  configuration,** so warnings that need optimisation don't fire, and the
  `QWL_HOT` and Linux branches aren't compiled by it.
- **Warnings off** in the build (`parentheses`, `misleading-indentation`,
  `format-truncation`, `strict-aliasing`) and in the check (`sign-compare`).
- **`-Wdouble-promotion` isn't on:** about 200 places do float maths in
  double (a `0.5` without its `f`, `sin` for `sinf`; §8). Slower, not wrong:
  a sweep of its own before the check takes it.

**Structure and size**
- **Big files**, each a little past ~1000 lines. None is a move: the
  part to split off shares the file's state, so the split is a redesign of
  that state (§1: no `extern` globals), to be done, and seen working, the
  next time that code is worked on (a new file means a `CMakeLists.txt`
  change: batch it):
  - `match/qwl_match_state.c` (~1140) holds the match's state and joining
    its server. "Its server" (`Server_Join`, `Server_Forget`,
    `Server_JoinWhenDrawn`) reads the snapshot, the state and the join's
    counters (`join_tries`, `drawn_at` ...): `qwl_match_state_server.c` once
    they're passed in or read through functions.
  - `engine/api/qwl_api_matchmaking.c` (~1070) holds the queue and match
    snapshot and its writes. The writes (`mm_acts`, `MM_Act_Job` and what
    they call) share the snapshot, its clocks and `mm_edits`:
    `qwl_api_matchmaking_act.c` once those are handed to them.
  - `pages/qwl_page_setup_controls.c` (~1065) holds CONTROLS' three tabs.
    SHOOTING (`Draw_Shoot`, its clicks) shares the wait for a key, the rows,
    the field and the bind helpers with the other two: `qwl_page_setup_shoot.c`
    once those are a small interface of their own.
  - `screen/qwl_notify.c` (~1020): its watchers (a custom game's invites,
    the tournament challenges to you, a refused lobby join, a build that
    isn't the newest release) are the seam to
    a `qwl_notify_watch.c`.
  - `match/qwl_match_victory.c` (~1040): the play of the game's tag
    (`Potg_Draw`, `Pt_*`) and the lineup after a series (`Lu_*`) stand
    apart from the sting and its word: `qwl_match_potg.c` and
    `qwl_match_lineup.c`, with the next `CMakeLists.txt` change.
  - `engine/qwl_host.c` (~1120): your match's server and its CSQC module
    (`QWL_Host_SetMatchServer` to `QWL_Host_DemoModuleOurs`) stand apart:
    `qwl_match_csqc.c`, with the next `CMakeLists.txt` change.
- **A big header:** `match/qwl_match_internal.h` (~525) is past §4's ~400
  for a header. Its parts already stand apart by unit (the result, the views
  after a map, the effects, the roster's sides): split it behind the one
  private header, which includes the parts, the next time the match flow's
  headers are worked on (headers need no `CMakeLists.txt` change).
- **The clip cards' recipe lives in the picture loader** (`qwl_picload.c`'s
  `Cut_Make`: their colours, their folders): its own unit (`qwl_cut.c`) once a
  `CMakeLists.txt` change is batched.
- **The HUD's `voice` element lives in `qwl_voice.c`** (`QWL_Voice_HudInit` to
  `QWL_Voice_HudPlacing`): its own unit (`qwl_voice_place.c`), with a test of
  where a spot dragged lands (`Hud_Align`), with the next `CMakeLists.txt`
  change.
- **Long functions:** 3 run over 100 lines: model drawing
  (`QWL_Model3D_Draw`, ~165) and SET UP YOUR QUAKE's looks columns
  (`Col_World`, `Col_Effects`).
- **Parameters:** 113 function definitions take more than five, most of
  them draw calls (`UI_Model` and `UI_Chips` take 11). The check fails on
  a new one; `qwl_check.py --all` lists them.
- **Long lines:** 532 lines (`.c` and `.h`) run past 140 columns at tab
  width 4, mostly draw calls. The check fails on a new one; `--all` lists
  them.
- **Undocumented functions:** about 215 functions of 15+ lines have no
  comment above their definition.

- **An orb teleport is guessed from its fogs** (`QWL_Orb_Teleport`,
  `qwl_orb.c`): two teleport fogs in one client frame, the second within 96
  units of an orb seen in the last half second. A player walking through an
  ordinary teleporter whose exit is that near somebody's live orb is taken
  for one: the leaving's effect at the teleporter's mouth, the landing's (or,
  for their own, nothing) in the exit fog's place. Telling them apart for
  certain needs KTX to say so (a `//qwl` line, or a temp entity of its own).
- **Baked art nothing draws:** the `edgelive-us-*` / `edgelive-them-*` sprite
  sheets (`tools/qwl_assets.py`'s `EDGELIVE`, eight of them, with their rows
  in `generated/qwl_anims.c`). The series' score drew them along each side's
  edge till its glow replaced that (`MatchFx_EdgeLight`, gone); only
  `edgelive-white-*` is still drawn (a tournament's title). Taking them out
  is a change to the bake and its generated table, so a full bake: with the
  next art change.

**Features**
- **An approved draft sub can't join a fixture's lobby from its card**: the
  client doesn't read the subs listing (`GET /api/tournaments/<slug>/subs`,
  the web's `mySubTeam`), so the card offers JOIN LOBBY to the fixture's two
  rosters only. A sub joins from the match-ready notification (it's sent to
  them too).

**Upstream**
- **About 45 upstream files are changed,** some by more than a hook:
  `r_texture_load.c`, `r_draw.c`, `glc_framebuffer.c`, `settings_page.c`,
  `glm_framebuffer.c`. Every change site carries a `QWLeague` marker.

- **Two "lower-case hex, this long" checks:** `HashOk` (`qwl_update_parse.c`,
  64 digits) and `IsHex` (`qwl_api_players.c`, a trophy's key, hashes and
  light). One beside `QWL_Hex` (`qwl_sha256.c`), both parsers calling it,
  with the next change to the update's parser (it's fuzzed: rerun its corpus).

- **Two "make the folders above a path" helpers:** `MakeDirs` (`qwl_install.c`,
  the game folder: owner-only, POSIX) and `QWLI_MakeParents` (`qwl_import_os.c`,
  what an import copies: 0755, both platforms). One with the mode as data
  (`mode_t`) belongs in `qwl_install.c`, the import calling down to it.

**Memory, threads, errors**
- **The API cache cuts a path past 256 bytes without a word** (`QWLA_CacheWant`,
  `qwla_slot_t`'s `path`, §9): a player's name escaped long makes one of up to
  400 (`qwl_api_players.c`), asked for cut short. The statistics refuse theirs
  (`BoardPath`, `qwl_api_stats.c`); the cache should refuse any such path, or
  hold it whole.
- **Accepted: the libraries' copies of the session are freed unwiped.**
  jansson's (the session file's JSON as it's packed and parsed, request
  bodies) and curl's (the cookie, the `X-CSRF-Token` header, its send
  buffers). Our own buffers are wiped. Not fixing: the live session sits in
  the client's memory the whole time it's signed in, so anything that can
  read freed memory here reads it as easily; wiping the copies would only
  shorten how long they linger. It would cost a size-headed allocator for
  both libraries (`json_set_alloc_funcs`, `curl_global_init_mem`), set
  before upstream's first jansson use, and every `free` of a `json_dumps`
  string (17) made to match. The threat that counts, a copy of the session
  file, is closed (DPAPI).

- **A broken PNG or JPEG decoded on a picture worker prints from it:**
  upstream's libpng handlers (`Image_PngErrorHandler` /
  `Image_PngWarningHandler`, `image.c`) and `Image_LoadJPEG`'s checks (its
  size, its components: a fetched trophy's `.jpg`) call `Com_Printf` /
  `Con_Printf`, which aren't thread-safe (§15), when `R_DecodeImageFile`
  (`qwl_picload.c`'s workers) meets one; both decoders allocate with
  `Q_malloc` there too (§9: it ends the game where `malloc` would fail). No
  crash (the handler unwinds, the picture is none); a fix is upstream's
  decoders printing only on the main thread, and taking `malloc`.

**Style, headers, logging**
- **Accepted: the series' end's run is timed on `curtime`**
  (`qwl_match_after.c`), not a UI clock (§20). It waits on the engine: the
  next map's server coming up, its demo playing, the screen held black till
  then, and must count on while nothing of it draws (`UI_Now` stands still
  then). Its motion is the waits', not an animation's.

**Weapon prediction in a match**
- **An antilag match's recorded demo played without its module** (on another
  computer, or `csprogsvers/` emptied) stops on `Host_Error`, upstream's, with
  no word on why: its data can't be skipped without the module.
- **A typed `reconnect` in a match joined through a qwfwd proxy** goes direct
  (`cl_proxyaddr` is the route's only for the join's connect); prediction
  works either way.

**Importing**
- **Packs brought while in a game, the client then quit there,** are never
  swapped in (`im_swaps`, `qwl_import.c`, lives in memory): the ones here
  stay on, theirs left beside them as `.theirs`. Importing again puts it
  right.

- **Only the configs an old start runs come along** (`StartExecs`): binds and
  aliases written straight into an `autoexec.cfg`, an `exec` inside an alias or
  an `if`, one of a path with a `\`, and one that loads a config itself aren't
  brought, and nothing says so on the page. Until a SAVE, a `teamcolor` or
  `enemycolor` in one takes at the import but not at a start: the engine loads
  its config before it knows those commands.

- **Loose pictures left here by an import of another Quake** stay when the
  one brought next has none of its own (`ClearTheWay` clears a look only
  where theirs has files), and show over its packs' (`FS_OpenImage`, `fs.c`).

- **Their `pak.lst` isn't read:** the game here opens every pack in a folder, so
  one they'd left off their list is on, and where two hold the same file the
  folder's order says whose, not the list's.

**Voice on the game server**
- **A late packet of the last talk spurt** (`qwl_voice_wire.c`) starts a run of
  its own and shifts the new spurt's frame numbers by one; a packet more than
  ~8 steps behind the newest, near the 0.3 s run gap, can land a lap ahead
  and make the jitter buffer start over. One glitch, no stall; reordering
  that long is rare.
- **`qwl_voice_anyserver 1` on a server with no league match** reports
  session 0, which the Voice Lab reads as the lab; a manual join of the lab
  or a match during a team game is left again the next frame, silently.
- **Two or more teammates under an in-game nick, on a server that doesn't say
  whose account is whose** (its KTX or its engine from before `*qwl_id`),
  aren't found by name (`Match_SlotPlayer`) or by elimination
  (`VoiceHud_Side`): they're listed by their names in the game, with no saved
  volume or mute, and their portraits say they're not in voice.
- **A voice status name** is cut at 32 bytes, possibly inside a UTF-8
  character (the relay's roster has the same cut).
- **The minute after a league series** (`MATCH_GRACE`): while `vmain.match`
  is still set, any voice team server qualifies for game-server voice, so
  joining a public team game in that minute sends the mic to strangers. Not
  closed by comparing the match's server address with the one connected to:
  a qwfwd proxy makes them differ, and voice would drop in a real match.
- **With `qwl_voice_auto 0` the match room's JOIN** puts you on the relay,
  not the game server (game voice follows the same opt-out, and a manual
  join of the match doesn't turn it back on).
