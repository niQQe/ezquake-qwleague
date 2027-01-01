# QWLeague client

A fork of [ezQuake](https://github.com/QW-Group/ezquake-source) that opens on a
QWLeague start screen instead of the stock main menu: the website's pages
(home, play, ladder, shop, profile, clans, clips, tournaments, match reports)
drawn in the engine, on live data from the QWLeague API — matchmaking too:
the queue, the ready check, the map vote, the match's server joined with its
token, and what follows each map, alongside the website (both read the same
API).

## What is in the fork

All of the client's own code is under `src/qwleague/`, a folder per layer.
Everything else in `src/` is upstream ezQuake. It reaches ours through eight
headers (`qwl_screen.h`, `qwl_host.h`, `qwl_api.h`, `qwl_voice.h`,
`qwl_pack.h`, `qwl_install.h`, `qwl_import.h`, `qwl_update.h`) and a handful of calls, each
marked `QWLeague` where it sits:

- **Frame and shutdown calls:** `cl_main.c` calls `QWL_Clip_Frame`,
  `QWL_Import_Frame`, `QWL_Ambience_Frame`, `QWL_Voice_Frame`,
  `QWL_Host_PreviewFrame`, `QWL_API_Frame` and `Menu_QWLeague_Frame`; `host.c` calls
  `QWL_Voice_Shutdown` and `QWL_API_Shutdown` (every request, download and
  wait of ours told to end, and their workers drained, before curl's
  cleanup, which it skips while one is still running), and reads `qwl_startui` (as do `console.c` and
  `menu.c`).
- **Our calls in upstream headers:** `r_texture.h` (`R_DecodeImageFile`,
  `R_DecodeUIPic`, `R_UploadUIPicPixels`, `R_Stream*Begin/End`,
  `R_TextureSetTrilinear`), `r_local.h` (`GLM_/GLC_QWL_WorldGamma`) and
  `settings_page.h` (`Settings_Step` & co, for SETTINGS' option pages).
  `QWL_Draw_CrosshairPreview` is declared in `qwl_host.h` and defined in
  `r_draw.c`. `fs.h` declares upstream's `FS_EnumerateFiles` (file-local in
  `fs.c` before) for `QWL_Host_Crosshairs`, and `FS_ReloadPackFiles` and
  `FS_UnloadPackFiles` (the same) for `QWL_Import_Frame`.
- **The repository's own papers:** `README.md`, `CONTRIBUTING.md`,
  `SECURITY.md` and the issue forms are ours, upstream's replaced;
  `ART-LICENSE.md` says what the GPL doesn't cover.
- **Its icon:** the QWL mark, upstream's files replaced: the exe's
  (`dist/windows/ezquake.ico`, built in by the `.rc`; QWLeague Setup's too)
  and the window's (`src/ezquake-icon.c`, which `vid_sdl2.c` sets at run
  time: written from the first by `tools/qwl_icon.py`).
- **Options menu:** `menu_options.c`'s Sound & Volume has Menu Ambience
  (`qwl_ambience`, `qwl_host.c`'s).
- **Input:** `in_sdl2.c` scales the mouse by `QWL_Host_MouseScale` (the
  match's end in slow motion).
- **Our folders:** `fs.c` takes the game folder from `QWL_Install_DataDir`
  when `-basedir` names none (where it took the current folder), puts what
  an update staged in place there before anything's mounted
  (`QWL_Update_Apply`, *Updates* below), the home
  from `QWL_Install_Home` (where it took the old ezQuake's), puts the Quake we
  ship (`QWL_Install_ShippedQuake`) under the player's `id1` and our art's
  folder (`QWL_Pack_Mount`) above the player's own, each with
  `FS_AddQWLeagueDirectory` (ours: upstream's `FS_AddGameSearchPath`, NULL
  and an overlong path refused).
  `vfs_os.c`'s `FS_OpenTemp` takes its file from `QWL_Install_TempFile`
  (where it called `tmpfile()`): our Windows build's msvcrt makes that in
  `C:\`, refused without admin rights, and without it `vfs_zip.c` seeks in
  an entry of a `.pk3` (a map in nQuake's `gpl_maps.pk3`) the slow way.
  These hooks are client only (`#ifndef SERVERONLY`): upstream's standalone
  server (`ezquakesv`) builds the same `fs.c` and `vfs_os.c` without our
  hooks, as upstream has them.
  `r_texture_load.c`'s `R_DecodeImageFile` reads through `QWL_Pack_OpenVFS`,
  a `.png`'s `.avif` first (`QWL_Avif_Still`, `qwl_stream.c`), its `.jpg`
  when there's neither (a fetched trophy's, `qwl_trophy.c`)
  (*Our art* and *Running it* below).
- **A loose picture before a pack's** (a behaviour change, asked for
  2027-01-01): `fs.c`'s `FS_OpenImage`, which the `.tga`, `.png`, `.jpg` and
  `.pcx` the engine loads by name open through (`r_texture_load.c`,
  `image.c`, `skin.c`), and `r_draw.c`'s `crosshair.txt`. Upstream's
  8728e852 reads them off the search path, where a pack hides the loose
  files of its own folder, so nQuake's `models.pk3` won over a player's own
  `qw/textures/models`; in ezQuake 3.6.9 theirs won. Only `qw/`'s loose
  files (the active game folder's, the home's): `id1/`'s and `ezquake/`'s
  stay under the packs, as in 3.6.9. Models, sounds and `.lmp`s take the
  pack's first, as 3.6.9 did too; `.wad`s (`wad.c`) keep upstream's order.
  One of ours doesn't give way to a loose file of the same name (one in
  another format still wins, upstream's rule in `R_LoadImagePixels`).
  `fs_locate` still names the search path's.
- **Whose account a player is:** `sv_user.c`'s `shortinfotbl` has `*qwl_id`,
  so the server passes on to every client, stream and demo what our KTX sets
  from a player's match token (`Match_SlotIs`). The token itself isn't in it.
- **The standalone server's build:** `CMakeLists.txt` links PCRE2 and minizip
  into the Linux `ezquakesv` from their static libraries
  (`link_dependency_statically`, `cmake/CheckDependency.cmake`), so the one
  file runs on match boxes without them; libcurl, zlib and glibc stay
  shared. Its Windows libraries are a generator expression each, for
  CMake 3.22.
- **Its name and licence** (a behaviour change): `host.c`'s banner and
  `version.c`'s `version` command print `QWL_Update_About` (QWLeague, the
  release, on ezQuake's version; the GPL, no warranty; where the source is)
  where they printed `ezQuake <version>`, and `fchecks.c`'s `f_version`
  reply names QWLeague with ezQuake's version. Upstream's check of ezQuake's
  newest release on GitHub is gone (deleted from `version.c` / `version.h`,
  its `sys_update_check` from `help_variables.json`; `host.c` calls no
  `VersionCheck_Init`, `menu_ingame.c` draws no "Outdated client"): ours
  update themselves.
  Userinfo's `*client` and `*ver` stay ezQuake's: mvdsv reads `*client`'s
  `ezQuake <revision>`.
- **Demo playback** (a behaviour change, for replays and clips): a demo
  plays on past a model the client can't load, where stock ezQuake ends the
  game. `cl_parse.c` skips it (the map itself, model 1, still has to load),
  and `cl_ents.c` skips the entities and projectiles that would have drawn
  it rather than `Host_Error` (a projectile with no model is skipped live
  too, where it was handed on null). A replay then shows without a missing
  item model instead of not at all. What walks the model list passes over
  that hole: `cl_parse.c`'s muzzle flash and model CRC, `r_model.c`'s
  texture reload, and `r_lightmaps.c` / `glm_lightmaps.c` (on to the list's
  end, where they stopped at the first missing model), so a `vid_restart`
  in such a demo doesn't crash.
- **Typing in our fields:** `keys.c` hands a QWLeague text field (one drawn
  this frame: `QWL_Host_TextFocus` / `QWL_Host_WantsText`) what SDL's text
  input types, in the player's own keyboard layout, as the console gets it;
  past ASCII only Latin-1, and only to a field that takes it (the sign-in's:
  `QWL_Host_TextLatin1` / `QWL_Host_WantsLatin1`). `Ctrl_EditBox.c` types
  AltGr's characters and `~`.
- **Scoreboard:** `sbar.c` and `cl_screen.c` (the intermission's board) draw
  no board of their own while the match's end views are over the game
  (`QWL_Host_EndOverlayUp`: they draw theirs). In KTX's warmup `sbar.c`'s
  `Sbar_DeathmatchOverlay` has a READY column at its right (its width
  `QWL_Host_ScoreboardReadyW`, added to the board's and taken off where the
  frags' colours go so they stay put; its heading
  `QWL_Host_ScoreboardReadyHead`), a tick in the win colour under it for
  each player ready (`QWL_Host_ScoreboardReady`), from KTX's `<name> is ready` / `is not
  ready` prints, which `cl_parse.c`'s `CL_ParsePrint` hands to
  `QWL_Host_Print` (`QWL_ParseReady`, `qwl_host_io.c`, tested and fuzzed).
  KTX says it nowhere else, so a player who readied before you joined
  shows not ready till they say it again.
- **Screen copies after a restart** (a fix): `glm_framebuffer.c` and
  `glc_framebuffer.c` forget their screen-copy textures (upstream's
  post-process copy; ours for the world's gamma and orb's warps) when
  `vid_restart_count` moves (`ScreenTexturesForget`). Stock ezQuake keeps
  the post-process copy's reference across a `vid_restart` and, finding it
  the wrong size, deletes whatever texture holds that slot now (after an
  import's restart, UI text's glyph page: blocks). `glc_bloom.c` forgets
  its textures the same way with bloom off too (stock: only with it on).
- **Engine defaults changed:** `s_khz` 44 (stock 11, `snd_main.c`),
  `MAX_MULTI_IMAGE_BATCH` 16384 (4096, `glm_draw.h`), and `qwl/` sounds kept
  stereo (`snd_mem.c`).
- **The mixer's lock:** `snd_main.c`'s `S_LockMixer` / `S_UnlockMixer` aren't
  `static` (declared in `qsound.h`), so `qwl_host.c` reads and writes the
  channels the audio thread mixes (the ambience's, a UI sound still playing)
  under it.
- **Sounds together** (a behaviour change, asked for 2026-11-30):
  `snd_main.c`'s `SND_PickChannel` passes over the UI's channels
  (`QWL_SND_CHAN` up) for a sound on "any channel" (`entchannel` -1:
  `S_LocalSound`'s chat beep and menu clicks). Stock, that sound replaced
  whatever was sounding on the local player, so a chat line cut the
  announcer off mid-word.
- **Orb mode:** `cl_ents.c` hands KTX's orb (`k_orb`) to `QWL_Orb_Link`
  instead of the trail code, and skips its sprite when that drew it in QMB;
  `snd_main.c` adds `S_SetEntityOrigin` (declared in `qsound.h`) so the orb's
  hum moves with it; `cl_tent.c` hands a blob explosion (`TE_TAREXPLOSION`)
  to `QWL_Orb_Burst` first, which draws an orb's burst as electricity, and
  shows `QWL_Orb_Teleport` every teleport fog (`TE_TELEPORT`), which finds a
  player's teleport out to their orb and draws its landing in that fog's
  place (the fog isn't drawn there: nothing at all for the one who landed);
  `cl_parse.c` hands KTX's
  `//qwl orb …` lines (the player's own orb's state) to `QWL_Orb_Tell`, for
  the HUD's `orb` element, which `hud_common.c`'s `HUD_Init` registers
  (`QWL_Orb_HudInit`); `menu_options.c`'s binds list has `cmd orb` (Orb,
  under Movement as on SET UP YOUR QUAKE's: the options menu's and
  QWLeague's SETTINGS). `cl_screen.c` calls `QWL_Warp_Draw` after the 3D
  view, before anything 2D: the orb's warps, drawn by
  `GLM_QWL_Warp` / `GLC_QWL_Warp` in `glm_framebuffer.c` /
  `glc_framebuffer.c` (declared in `qwl_warp.h`) through
  `src/glsl/qwl_warp.*.glsl` and `src/glsl/glc/glc_qwl_warp.*.glsl`, their
  programs and uniforms registered in `r_program.h` and `gl_program.c`.
- **Voice over the game:** `hud_common.c`'s `HUD_Init` registers the HUD's
  `voice` element (`QWL_Voice_HudInit`): where who's talking goes.
- **Weapon prediction in your match** (a behaviour change): `cl_main.c`'s
  `CL_SupportedFTEExtensions` offers CSQC (`FTE_PEXT_CSQC`) on your match's
  server (`QWL_Host_OnMatchServer`) as well as with `cl_pext_csqc` 1, which
  stays the player's own. Antilag matches' weapon prediction is a
  `csprogs.dat` the server sends, fetched before the client enters the game
  (upstream's `CSQC_Client_PreBegin`). It's server code run in the client, so
  it's for the address the API gave for your match and no other, from
  `Server_Join` to `Server_Forget` (`qwl_match_state.c`), never for a local
  game. A demo recorded there plays with that match's module: `csqc_client.c`
  has it marked as it loads (`QWL_Host_KeepMatchModule`: a `.qwl` beside the
  copy in `csprogsvers/`) and lets a demo naming a marked one run that copy
  (`QWL_Host_DemoModuleOurs`), by its checksum. A server with no `csprogs.dat` (any other match) plays as
  before, with nothing said. `csqc_client.c` calls `QWL_Host_SayNoPrediction`
  where `cl_download_csprogs` 0 keeps an offered one from being fetched.
- **The countdown's announcer:** `hud_centerprint.c`'s `SCR_CenterPrint` hands
  every centre print to `QWL_Host_CenterPrint` (`qwl_host.c`), which reads
  KTX's `Countdown: N` off it (`QWL_ParseCountdown`, `qwl_host_io.c`,
  tested); on a QWLeague match's own server (`QWL_Host_CountdownOurs`, told
  each frame by the screen) a countdown's print isn't printed (the seconds,
  and the settings KTX lists under them, are gone; anywhere else, demos and
  QTV too, KTX's print stays as it is): the UI draws the seconds over the game
  instead (`CountHud_Draw`, `qwl_count_hud.c`), plays a braam as it begins
  (everyone ready: `qwl/braam.wav`) and says its last three seconds
  (`Sound_CountdownThink`, `qwl/start_3|2|1.wav`). `cl_parse.c`'s
  `CL_ParseStufftext` drops KTX's own tick on its last five seconds, all of
  them, so 5 and 4 go by silent
  (`QWL_Host_CountdownTick`: its `play buttons/switch04.wav`); a demo or a
  stream keeps its ticks, the announcer doesn't count there.
- **Renderer registrations:** one-line entries marked `QWLeague 3D models`
  (*3D models* below).

At quit our workers are drained before curl is cleaned up:
`QWL_API_Shutdown` sets the pools' quit flag (`QWL_Pool_Quit`: a transfer
aborts at its next progress call, the sign-in's wait gives up), hangs up
the event stream, and waits on the API's, the long jobs' and the stream's
pools for 1.5 s at most. `Host_Shutdown` calls `curl_global_cleanup` only
when they're all idle. The loaders' own workers don't use curl.

```
src/qwleague/
├─ screen/      the screen: what the engine calls, routing, the shell, what pages share
├─ pages/       one page per file (a page with tabs: a file per tab, a private header)
├─ match/       the matchmaking flow: a view per file, in the order a player meets them
├─ ui/          the UI framework: canvas, drawing, text, components, widgets, particles
├─ engine/      always in the exe: API client, cvars and commands, live reload,
│  └─ api/      clips, picture / stream / text loading, 3D models
└─ generated/   headers the tools write; never edited by hand
```

| Path | What |
|---|---|
| **screen/** | |
| `qwl_screen.c` / `.h` | The screen's core and its interface to the engine (`m_qwleague`: `menu.c`, `cl_screen.c`, `console.c`): page routing and transitions, input dispatch, console commands, live-reload state, the screenshot pass. Holds no page of its own. |
| `qwl_menu.h`, `qwl_menu_helpers.h`, `qwl_menu_pages.h` | The header every page includes: the page interface (`qwl_page_t`), click-id bases, what the shell and the files below offer (a section each). Two parts are headers of their own that it includes where they stand, never included alone: the shared helpers (`qwl_menu_helpers.h`) and what each page offers the rest of the screen (`qwl_menu_pages.h`). |
| `qwl_menu_shell.c` | The shell: backdrop, top bar (nav, PLAY, account), sub-bar, footer (the site's broadcast, up only while there is one; `PAGE_BOTTOM` follows it), the spinner and ENTERING ..., and quitting (the top bar's button, far right, or `ESC` on HOME off a server): asked first, saying what it does to your search or match. |
| `qwl_menu_common.c` | What the pages share that has no file of its own: the modes, players' seeds, the hero, panels and their titles, flags, cosmetics, sounds, banners, countdowns, seasons, facets, the account this frame (`Me_Now`), persist. |
| `qwl_anim.c` | Easing and clocks: `Stagger` / `ViewClock` / `ArriveIn` / `HeaderIn`, alpha, colour mixing. |
| `qwl_fmt.c` | Text from data: `Fmt*` (dates, ago, thousands, `FmtSeriesLen`, `FmtPlacement`), `LocalTm`, `DayKey`, `KdRatio`, `QwPlain`, country names, the continents (`qwl_continents`). |
| `qwl_emoji.c` | Emoji in text (the comments'): the font draws none, so each of `qwl_emoji` (the website's set) is a picture, `emoji/<code>` (Twemoji, CC-BY 4.0, and the community's faces: `tools/art/emoji`). `Emoji_At` finds one (its glyph, or `:code:`), `Emoji_Paragraph` draws a paragraph with them in, `Emoji_Glyphs` makes typed `:code:`s the glyphs the website stores. |
| `qwl_tier.c` | Tiers, their aura and badge; rank and rarity colours; a W-L record (`Draw_Record`). |
| `qwl_mapshot.c` | A match's sides (`SideLightOf` / `SideSwatchOf` / `SideKitOf`: a clan's kit in place of red / blue), the QW palette, a series' score (`Draw_SeriesScore`), the map shot (`Draw_MapShot` + `Draw_ShotBoard`, filled by `ShotBoard_Init`: a map's screenshot with its scoreboard on it, RECENT GAMES', ACTIVE GAMES' and the MATCH REPORT's), the reel a long series' shots slide along (`qwl_reel_t`, `ShotReel_*`: `SHOT_REEL_SHOWN` at a time, arrows for the rest), pressable names (`qwl_names_t`). |
| `qwl_fetch.c` | A fetch that isn't in (`Draw_Fetch`, TRY AGAIN), the empty panel. |
| `qwl_side.c` | What's laid over a page: the side panels' machinery (`qwl_sidepanel_t`: the slide, the keyboard, the shade), the bell's and friends'; and the dialog (`Dialog_Begin` / `Dialog_End`, `qwl_dialog_t`), every modal the client has — the page shaded, a card on the screen's middle, the side panel's head (kicker, title, cross), its buttons along its foot. SEASON MAPS, the patch notes, a replay's hand-off and a match called off use it; the matchmaking flow's full-width bands don't (they say the match is moving on). |
| `qwl_ground.c` | The ground every page stands on: flat triangles in greys, built in from the sides as a page arrives, a page's own colour in a scattering of them; PLAY's lit stage; the match's backdrop in its place (the lobby, a match's room, the series over). One of the shared helpers: the match flow draws it too. |
| `qwl_splash.c` | The splash the client opens on: the logo's pieces in 3D (`progs/intro/qwl-logo.md3`) slammed together, white-hot and cooling, ENTERING GAME while your account loads; signed out, its logo glides into the sign-in. The logo resting over the sign-in (`Draw_RestingLogo`, `Draw_ArrivingLogo`) is drawn here too. |
| `qwl_signin.c` | The sign-in, the whole screen while signed out: the logo over a form on the ground; Google, Discord, or email and password. |
| `qwl_news.c` | The patch notes: HOME's card for the newest changelog entry (NEW while unread), and the notes themselves over any page (the card, or the top bar's PATCH NOTES), every entry as the web writes it. Opening them marks them read. |
| `qwl_replay.c` | A replay's controls, the whole screen over a clip or a map's replay: the timeline, speeds, POV, and marking a range of it to save as a clip. |
| `qwl_handoff.c` | The replay hand-off: a clip or map pressed, the modal over any page while its demo's found and fetched, or why it can't play (TRY AGAIN). |
| `qwl_notify.c` | Notifications: the bell's panel and the toasts. |
| `qwl_friends.c` | Friends: their side panel (search, requests, who's on) beside the bell; a row's speech bubble steps into your conversation with them. Out of the panel, your conversations as chat heads down the screen's right (a portrait each, its name under it, the unread counted; its cross puts one away till their next message). |
| `qwl_chat.c` | Direct messages: a conversation in the friends panel in place of its list (BACK, the messages theirs left and yours right with how each went and RETRY, the field), the unread counts (a friend's row, the friends button), a toast for a message you can't see (REPLY opens it). `qwl_mock_chat` puts example conversations in for the example friends (their chat heads, and one with each state a message can be in). |
| `qwl_voice_hud.c` | Tells voice who your team is on the game server (you by your slot, the others by their account, else their name, one not found by elimination). Over the game (drawn from `qwl_screen.c`'s overlay hook, beside the match's end's play of the game), with voice on (`qwl_voice_hud`): who in your channel is talking, and a standing line while you're muted, deafened or voice is reconnecting; stacked in the HUD's `voice` element, a made-up team in it while the HUD editor is up. |
| `qwl_count_hud.c` | Over the game (the same overlay hook; over the screen too while `qwl_mock countdown` or `qwl_mock warmup` runs): KTX's warmup and countdown in place of their centre prints. The warmup up top: the way to ready up (the key bound to `ready`, else the console), a pip a player, the count and the time left; the countdown: ALL PLAYERS READY and MATCH STARTS IN over the seconds in the accent, the last three swelling as they fade. |
| `qwl_frames.c` | The animated hex portrait frames (Overload, Molten), layers baked by `tools/qwl_assets.py` composed back to front, and the FX lab (`qwl_fxlab 1`; `qwl_hexframe 1` puts Overload on your own profile). |
| **match/** | |
| `qwl_match.h` | The matchmaking flow, as the rest of the client calls it, with the order its views come in: the ready check, the lobby, the way into the game, VS, and what follows a map. It sits under the shell and the pages: what it needs from them (where the queue box stands, what your hero wears) the screen hands it each frame (`Match_SetFrame`). |
| `qwl_match_internal.h` | Private to the flow's files: side colours and sizes, the roster, a map's result, the views after a map, the join modal, the shared light. |
| `qwl_match_state.c` | 0. The match's state: the queue and the match it finds, the server's (with a session) or the mock's — a search in the ladder's pool or Quick Play's (one map, no rating: 1on1, 2on2, 4on4; `MATCH_QUICK` on a queue's code, `quick_play` on the join, the heartbeat and the session), never both; joining its server with the token (and userinfo `qwl`, this client as KTX knows it) through your route (`cl_proxyaddr`, for the connect alone, your own put straight back in the same command: the qwfwd proxy you chose or the matchmaker did, `""` direct; after a failed try, direct; through a proxy the server you're on is `QWL_Host_GameServer`'s, not `cls.servername`, the proxy's) once the draw's been shown (a few tries, then why not: `Match_JoinError`); a match whose game was on already as the client started (or you signed in) is never joined by itself: PLAY comes up with it, REJOIN on it (`Queue_LeftAlready`), no time shown as when you left isn't known; back in by REJOIN, the screen goes for the game; the token out of your userinfo whenever you're on any other server, KTX's warmup / countdown / live, the rejoin clock. Every frame, whatever page is up; it asks the screen to come up or go, and draws nothing. |
| `qwl_match_state_intro.c` | The state's way into the game: when it runs (once a match, its game loaded with the screen up), each further map of the series presented as it comes up after the switch (shorter), a key cutting either short, `qwl_intro`'s own (dev: on its own, screenshots through it, held). |
| `qwl_match_result.c` | A map's result as the state keeps it: from the game, the server's word on the series, or the mock's. The game sends frags alone: the rest of the board's numbers come from a report, the map's own while the series goes on (the session's `series_maps[].match_id`, there once KTX has uploaded the map: `Af_MapStats`), the series' once it's over (`En_Report`). |
| `qwl_match_mock.c` | The mocks and the flow's console commands (`qwl_mock`, `qwl_intro`, `qwl_abort`, a table), `qwl_mock end` / `potg` (the series' end's run on a past match's report), the progression's made-up numbers. |
| `qwl_match_ready.c` | 1. The ready check: the match found, the modal over any page. Once you're ready, BACK TO GAME (MINIMIZE when you're in none; ESC) takes it down while the others ready up: the queue box's RETURN brings it back, and so does everyone being in (the vote's on), from whatever window you're in. |
| `qwl_match_lobby.c` | 2. The lobby: the map vote (the web's weighted draw, worked out exactly) and the draw revealed. |
| `qwl_match_veto.c` | 2. An arranged match's lobby (a tournament fixture's, a clan prac's): its turn-based pick / ban veto over the tournament's pool in the vote's place (whose turn, each turn's clock, PICK / BAN on your side's captain's turn); then the vote's way on (MAPS SET, the reveal, ENTERING GAME). |
| `qwl_match_arranged.c` | An arranged match: the tournament's name in the mode's place, the sides under its ready check (LEAVE LOBBY beside READY), and its lobby's controls along the room's top right — ANTILAG (the per-player, unanimous vote), SERVER (a swap proposed to the other side, answered), LEAVE LOBBY — each in the client's dialog; the in-game room's too. |
| `qwl_match_room.c` | The room, both phases' (the lobby's vote, the game on; the lobby uses the room, never the other way): the sides' light, the mode at the top left, the sides either side of a band of maps centred between the mode and the queue box, the title on its frame's middle run and a line on the mirrored frame under it (each half in its side's colour), the bottom row (`row_y`: the queue box's level; the lobby's lower, `Room_LobbyRowY`) with your team's voice right-aligned to the queue box's place (`Room_Layout`, `Room_Frames`, `Room_Sides`); the game on, its controls in a box at the top right (where the game stands, what KTX lets you do: READY, PAUSE / UNPAUSE, a technical timeout's PROCEED / +2 MIN / ABORT; a Custom round's captain's BACK TO LOBBY, asked first); in the lobby, HOW YOU CONNECT at the bottom right, past the queue box (the website's choice: your route, direct or through a qwfwd proxy, its ping; CHANGE lists them all, FASTEST marked; `Room_Route`, `QWL_API_MatchRoute`). And 8. your match while its game's on, on PLAY in place of the queues: SERIES and its score, the series' maps (five at most, round the live one; played: WON / LOST and the frags; on: LIVE and its clock after MAP n, the frags so far; to come), where the game stands under them. From `Match_Series` (the live feed's entry for your match, else its session). The screen first up on a map of it lands on PLAY (`Land_OnMatch`). |
| `qwl_match_voice.c` | Your team's voice in the match's views: the bar (an emblem, TEAM VOICE and how it stands; in the room your mic, your ears and LEAVE, out of it JOIN VOICE, failed the reason and TRY AGAIN; your team's Discord channel, when the server has one for you: opened in its app, and out of the room here), a teammate's portrait (a thin ring while they talk, a badge: their voice as bars, muted, deafened, not in), their volume panel (pressed: their volume, MUTE FOR ME). Shown in a team match only. `qwl_mock voice` makes it up without a relay. |
| `qwl_match_join.c` | 3. ENTERING GAME, and SWITCHING MAP between a series' maps. |
| `qwl_match_intro.c` | 4. VS: the map, the blast giving birth to VS, the sides, then the game. A further map of the series is presented without them: the map flown over, its name in the middle, the announcer saying it (a map with no line of its own: which map of the series it is, "map one" .. "map nine", `Sound_Map`). |
| `qwl_match_after.c` | 5. After a map: the views that follow it, in order, on their own time (the state shows, updates and closes them). The series over, its end's run first (`After_End`): VICTORY / DEFEAT over its game (its last map's intermission), its final board over its map flown over (the game kept for it; its shot once the server's gone), never cut short, held on while its play of the game's coming (the session's highlights, then its demo: `QWL_API_SessionHighlights`, `QWL_Demo_Fetch`); that play of the game over its demo through its player's eyes; then the summary. The series' report fills the board's numbers and your QWLR once it's in. A forfeit: straight to its views; a match found: the run's over; the play of the game in too late: the progression's button. |
| `qwl_match_scoreboard.c`, `qwl_match_series.c` | 5a. The scoreboard; 5b. the series going on: its score. |
| `qwl_match_victory.c` | 6. The series over. Before it's left (the end's run, `qwl_match_after.c`): the sting over the game's end (on a plain dark, the game going on under it), its play of the game (letterboxed, its title on a band, the player under it, a tag after) and the line-up (both sides as PLAY's hero, the winners lit, a card under each with their portrait). Then, its game left, a view on its own: VICTORY in green / DEFEAT in red born of a burst of light (its own hit, `victory.wav` / `defeat.wav`, VS's sub-bass under it), then going; then its summary — your tier's emblem lit in the middle, its name on a bracket; the mode and the word top left, the series (score, each map and who took it) under; your Elo and its gain or loss top right; your QWLR on the right (pending till the demos' analysis); the Runes it earned you on the left, as the web reveals them once the Elo's counted (the rune's light drawn in, its landing — flash, ring, embers — the count running up; the event that boosted it, your balance after), the server's own payout (`QWL_API_MatchReward`, `/api/shop/reward/<report>`, asked after till it's in; nothing paid: nothing shown); the way to the next tier across the foot (each tier's badge at its ends, its first point under it; your Elo under the bar's head; the bar rounded, your tier's colour then this series' part, a light sweeping it, its head lit and sparking while it counts); REQUEUE and NEXT. A Quick Play game's (no rating): no emblem, Elo or way to the next tier — QUICK PLAY in the middle, the web's "This match doesn't move your ladder rating." under it. Its count crossing into a higher tier: the web's promotion on the emblem (`qwl_match_rankup.c`) — held under the line while the old tier's light spirals in (the web's riser), then the blast (flash, shockwaves, sparks), the new emblem landing, RANK UP and the tier's name slammed in, the room tinted to it (the web's stinger), the count running on. Behind the sting the menu's ground in its greys, its sides lit in the word's colour; behind the summary the match's backdrop (Draw_MatchBackdrop in qwl_ground.c: the gradient summary-ground, and the QWL mark huge and faint, logo-big) — the lobby's vote and draw and a match's room stand on it too (Backdrop_Match). |
| `qwl_match_rankup.c` | 6a. A promotion on the summary (the web's RankUpScreen): the count held under the tier's line through the wind-up, the blast, RANK UP and the tier's name slammed in, the room's tint, its cues; the summary's way on held till it's landed. |
| `qwl_match_outcome.c` | 9. A match that didn't end as a series played out, told in the server's words (the API's `end_notice`): the verdict — the dialog, lit in the loss red, MATCH CALLED OFF, why, a line saying you're back in the queue (if you are), a row for your penalty only if it cost you one (counting down), OK; over every page till read, the screen up for it from a game — for an end once the game was on, one that cost you, or a match gone; else a notice pinned over the queue box (DISMISS) for one that fell through before it started. |
| `qwl_match_progress.c` | 7. The progression: the summary's mode and word kept where they were (its series goes with it); under it, on the ground (no panels: a section's name, a hairline down its left), CAREER in one column — each family's icon in a ring that's its climb to its next tier (discs, not lines: the engine draws only 128 lines a frame), its count big, its name under — and MASTERY beside it, the weapons two across, icon, kills, name. Each climbs in turn (its count ticking, +N on a chip); a tier crossed: sparks off its icon in its rarity, the tier named beside it. The achievements under both slide in after (ENTER / SPACE: all of it at once). A real match's, once the server's recorded it: your families with it counted (`/api/user/<you>/achievements`, asked after), what it added from its report (a match, a ladder series won, and your frags, damage given and each weapon's kills summed over its maps, as the server sums them; a practice match nothing), the achievements it unlocked (`/api/session/<id>/achievements`, READING THE DEMO while its demos are still being read). Held till you go on: REQUEUE, PLAY OF THE GAME (in after the run went on without it), MATCH REPORT (the series' report, once the server has recorded it: the session's `recorded_match_id`), or ESC to the menu. |
| `qwl_match_watch.c` | 10. A match watched on its QTV stream (ACTIVE GAMES' and SCHEDULE's WATCH, `Match_Watch`): what a spectator gets as its maps end, never VICTORY or DEFEAT and nothing of yours. Which match: the stream asked for, found in the active games' feed (its session, sides, kits, series). A map over mid-series, over the game: the board with "RED TAKES THE MAP" in the winner's colour, then the series' score (the players' `Scoreboard_Draw`, `Series_Draw`; the board's numbers past the frags the map's own report's once the feed names it: `Watch_MapStats`), SWITCHING MAP over black till the stream has the next map, and that map presented as the players' further maps are (its name born of a blast, the announcer saying it, MAP n OF m, the series' score: `Intro_DrawWatched`). The series over (taken as KTX's epilogue begins, as the players' is: `Match_Epilogue`; none, at the intermission): the players' end run (`After_End`, the watched result put in as the last: `Result_Watched`) — the sting naming the winner ("RED WINS", `Watch_Sting`: the name in white, WINS in the win's green), the final board (its stats the series' report's, the one its highlights name: `En_Report`), the play of the game over its demo (the session's highlights, a public endpoint) — then its match report (`After_WatchDone`: the highlights' last recorded map; not recorded yet, RECENT GAMES). Side 1 is the left on every view: the roster's `Side_Make` dresses the sides from the feed (`Watch_Game`). Its game reached, the screen steps aside for it once (the menu WATCH was pressed on never left over the game). `qwl_mock watch [over] [clan] [next]` plays it made up (`over <match>`: a recorded series' end through, its play of the game and report too). |
| `qwl_match_chat.c` | The lobby's chat (the vote's, an arranged match's veto's): a room for everyone in the lobby or your own team (`QWL_API_RoomSay`, `lobby_chat` events). Always open, moving nothing: a panel in the bottom row's middle (the queue box's place, your voice and HOW YOU CONNECT as far off either side), standing up from the row's foot. TEAM / ALL tabs, each its own conversation (a red dot on the other while it has something unread; TAB swaps; a duel's ALL only); a message a line: when, who in their side's colour, what they said (emoji drawn). Nothing is retried; the rate is kept client-side too. `qwl_mock lobby 2on2` brings example lines in. |
| `qwl_match_servers.c` | Where you're matched, as the website's ping-based server selection has it: your home continent (the account's; none yet, the server's suggestion, made your home by your first search) your ping cap, and your choice per server (auto: the cap decides; always; never), for SET UP YOUR QUAKE's MATCHMAKING. PLAY shows no servers: the matchmaker puts a lobby on the server with the lowest average ping within every player's cap. Your pings measured while PLAY shows them once they're stale (an hour) and before a search that needs them (`QWL_API_PingSweep`, `QWL_API_QueueJoin`). The player can ask for another measuring, fresh or not (`QWL_API_PingRemeasure`). `qwl_mock servers [off]` makes up production's servers, who's on them, and your pings and choices. |
| `qwl_match_offer.c` | A raise of your max ping, offered while you search (the website's CapOfferModal): a dialog over any page with the server's words, how many wait, the server and your max ping against the one it'd take. ALLOW FOR THIS MATCH or NO, KEEP SEARCHING, by a click only; it goes when the server takes it back or a match is found. An answer that came too late is told in a toast. |
| `qwl_match_overlap.c` | An official game of yours near (a tournament game you play in: a 1on1's you, a team mode's one of your clans, from the schedule's `/api/upcoming`), kicking off within 90 minutes or on now: starting a search in any mode asks first (QUEUE ANYWAY or CANCEL, once a game), and the ready check says it under its strip. `qwl_mock overlap` makes one up. |
| `qwl_match_roster.c`, `qwl_match_modes.c`, `qwl_match_fx.c` | Who's in the match (the server's, or the mock's, its faces the match's own); the modes' colours and living art (PLAY's tiles, the ready modal's card); the light the views share (the blast, the side edges, the map's ground; a tournament's name lit as an arranged match's title). |
| **pages/** | |
| `qwl_page_<name>.c` | One page each (home, play, ladder, shop, profile, clips, match, clans, tourn, recent, active, schedule, settings, setup): its state, drawing, input and commands behind a `qwl_page_t`. See *Screen architecture*. |
| `qwl_page_play.c` / `.h`, `qwl_page_play_dock.c`, `qwl_page_play_maps.c`, `qwl_page_play_orb.c`, `qwl_page_play_orb_stage.c`, `qwl_page_play_custom.c`, `qwl_page_play_series.c` | PLAY: the queues and your showcase in `qwl_page_play.c`; the bar along the foot (where you're matched, as the website has it: your continent, your max ping on a slider, what the cap means, that it's under your lowest ping here, or how measuring your ping is going; no servers, but the way to them, SET UP YOUR QUAKE's MATCHMAKING) and the SEASON MAPS modal in files of their own behind the private `qwl_page_play.h`. THE ORB, 1on1's intro (`qwl_page_play_orb.c`): up by itself once a session on 1on1 unless the player ticked DON'T SHOW THIS AGAIN (`orb_intro` in `qwleague_prefs.json`), and from THE ORB under 1on1's queues; its steps, numbers, your orb key (CHANGE KEY binds `cmd orb` in place and saves the config); its stage (`qwl_page_play_orb_stage.c`) acts the orb out over a baked arena (`gfx/qwl/orb-stage.png`, `tools/qwl_orb_stage.py`) through the eye it was drawn from (`generated/qwl_orb_stage.h`). The custom game (the web's `/custom`): its card the last under a mode's queues (a press makes a lobby set to that mode), and while you're in a lobby PLAY is it (`qwl_page_play_custom.c`: its head, the teams on a dot grid, who's waiting, the settings, the invites); its series card, the maps in order over the pool they're added from, in `qwl_page_play_series.c`. A round of it is an ordinary match (the match's state finds it, no ready check or vote). |
| `qwl_page_shop.c` / `.h`, `qwl_page_shop_store.c` | SHOP: a kind's page (its grid by season, the covers' premium vault), the showroom an item pressed opens (your card wearing it, BUY / EQUIP), your Runes and the clicks in `qwl_page_shop.c`; STORE, the landing page (the premium collection, a showcase for each kind, the legacy band) in `qwl_page_shop_store.c`; what they share in the private `qwl_page_shop.h`. Prices are the server's (`Shop_Price`: `QWL_API_Price`, `/api/shop/packs`' catalog), the baked catalog's till that's in; what it doesn't sell now (`QWL_API_OnSale`: an ended season's, an event's, one it doesn't know yet) says NOT FOR SALE. |
| `qwl_page_mocks.c` / `.h` | The example games ACTIVE, RECENT and SCHEDULE show with their mocks on (`Mock_Live`, `Mock_Feed`, `Mock_Upcoming`), out of the pages themselves. |
| `qwl_page_settings.c` | SETTINGS, the cog: it opens on two cards every time, SET UP YOUR QUAKE (QWLeague style, `qwl_page_setup.c`) or THE FULL EXPERIENCE, ezQuake's own option pages (`menu_options.c`) as they are, ADVANCED switch and all. `qwl_settings_tab` goes straight to the options. |
| `qwl_page_import.c` | IMPORT: a player's old ezQuake brought in, so the game looks as theirs did. A place stepped into, its steps in the top bar: FIND YOUR QUAKE (the installs found as cards: where each was found, registered or shareware; BROWSE, a folder browser drawn here, the same on every platform), WHAT COMES ALONG (each kind with its files and size, on or off; the paks always; the total against the room free; theirs instead of what's here, on unless unticked), BRING IT IN (the copy's progress, STOP, then what came: copied, shared, kept, ours left alone; their config on as it came in, or LOAD YOUR CONFIG when it came as `imported.cfg` beside one here). Each step leads with PLAY's headline (its name large, the accent label under it); the installs are cards as PLAY's queues are (a block at the left, the plate white under the pointer, USE THIS). Offered once, the first time someone's signed in (`Import_FirstRun`, from HOME's draw, the `import` pref; never in a shot pass); again from SET UP YOUR QUAKE's CONFIGS. Reads `qwl_import.c`'s status a frame at a time; `qwl_import_mock 0-5` (dev) makes each step up, for the shots. |
| `qwl_page_setup.c` | SET UP YOUR QUAKE, QWLeague style, from SETTINGS' first card, or on MATCHMAKING from PLAY's foot (`Page_Open(TAB_SETUP, SETUP_AT_MATCHMAKING)`, back to PLAY): tabs in the top bar (PLAYER, CONTROLS, VIEW, WORLD, EFFECTS, VOICE, MATCHMAKING, CONFIGS; VOICE is SETTINGS' voice page, `qwl_page_settings_voicelab.c`, its settings kept as they are there). What's changed applies at once, in memory only, as ezQuake's settings do; SAVE and SAVE AS NEW sit top right, beside the sub-bar, with what isn't in the config yet (`wiz_cvars` and the binds against what the config had). SAVE asks nothing: the config there is kept in the history, then written (`cfg_save`); SAVE AS NEW asks a name and keeps what's on as a new locked config (`cfg_save` to a temporary file, then named), `config.cfg` untouched; leaving with changes asks SAVE or TRY IT OUT IN GAME (ESC: they stay on, unsaved). No undo. CONFIGS (`qwl_config.c`): `config.cfg`, the configs in the configs folder (whole ones; those named here among them), the ones saved over; two columns, the configs and the backups; LOAD puts one on in memory (`cfg_load`, `config.cfg` untouched till SAVE; never asked, as ezQuake's isn't, LOADING up till the game's settled again), RENAME renames a config there (its file too); `config.cfg` and the backups: LOAD only. PLAYER (`qwl_page_setup_player.c`): three cards alike, YOU, TEAMMATES and ENEMIES, each the game's own `progs/player.mdl` on a stage, dressed as the game dresses a player (skin, forced colours, tint: `qwl_model3d.c`). |
| `qwl_page_setup_servers.c` | SET UP YOUR QUAKE's MATCHMAKING, as the website's settings have it: your region and max ping, your ping to each server there (the lowest first, none last; what it goes through) and AUTO / ALWAYS / NEVER for each, what's out of your reach dimmed as you change it, saved together with SAVE; RE-MEASURE. Your account's, not the config's: the page's SAVE isn't shown on it. |
| `qwl_page_settings_voicelab.c` | SETTINGS' VOICE (three cards: YOUR MIC — how you talk, the meter, a try, the clean-up; DEVICES; IN A MATCH — auto join, the overlay and where it shows, dragged on a small screen, the keys bound in place) and DEV's VOICE LAB (join the lab, channels, echo, the room, each peer's volume and the admin's tools). DEV (both labs) is the dev build's only: a release's SETTINGS has no DEV tab. |
| `qwl_page_setup_controls.c` | SET UP YOUR QUAKE's CONTROLS: movement as keycaps and the mouse (sensitivity, a cm/360 helper, invert), shooting (YOUR KEYS as tiles, the picked one's weapons a grid of the game's own models; fire keys `+fire <priority list>`, switch keys `bind <key> +fire ...`, select keys `weapon n`, back to the shotgun after firing), team messages (a card each, with an example of what the team reads). Read off the binds as they are; every bind snapshotted as the config has it, to count what's changed. |
| `qwl_page_setup_looks.c` | SET UP YOUR QUAKE's VIEW, WORLD and EFFECTS, each tab a column of settings (scrolled) beside a live preview. VIEW: the weapon's opacity, field of view, the crosshair (style, grid, size, colour). WORLD: textures (`gl_picmip` 0-6, `gl_miptexLevel`, `gl_texturemode`), flat colours (walls / floors / both, shaded / tinted / bright, a colour each), a plain sky and flat liquids in colours, gamma and contrast. EFFECTS, by what's seen: explosions and splashes, rockets and grenades (trails, the lights and their colours), weapons (muzzle flash, `cl_fakeshaft`), glows, screen flashes. Every control's setting in its tooltip. The preview: the game itself in a frame on the page (`QWL_Host_Preview`: the 3D view's rect, `SCR_CalcRefdef`; a hole in the backdrop, `Backdrop_Hole`), a private local game on dm2, dm3, dm4, e1m2 or schloss when there's none (KTX set up for it: spawn markers off, powerups and practice mode on), walked in its frame (ESC back), ended when the page is left (`qwl_host.c`); the crosshair drawn into it by the engine (`QWL_Draw_CrosshairPreview`, `r_draw.c`). |
| `qwl_page_setup_glyphs.c`, `qwl_page_setup.h` | SET UP YOUR QUAKE's glyph picker: the `name` and `team` settings built from the player's own charset (`UI_QuakeText`, `gl_consolefont`), with the website's byte rules (`quakeCharsets.ts`). Servers outside QWLeague: its matches set both from the account. Saved with the rest (SAVE TO CFG), never to the account. |
| `qwl_page_profile.c` / `.h`, `qwl_page_profile_<tab>.c` | PROFILE: whose and which tab, the header and the page in `qwl_page_profile.c`; each tab (overview, matches, stats, mastery, achievements, relics, custom) in a file of its own behind the private `qwl_page_profile.h`. RELICS is a trophy room: the relic picked hung in a column of its light over the ground, drawn live in 3D (drag to turn it, double-click resets), what it is under it. |
| `qwl_page_clans.c` / `.h`, `qwl_page_clan*.c` | CLANS: the directory (its modes, a search) and the page's hooks in `qwl_page_clans.c`; a clan stepped into in `qwl_page_clan.c` (its band, its tabs on the top bar, ROSTER: the members' cards, its captain's running of it, the way out, each made sure of in a dialog); SCHEDULED, PAST GAMES (tournament and practice, a page at a time) and ACHIEVEMENTS in `qwl_page_clan_games.c`; the prac between your clan and it (its strip in the band: CHALLENGE TO PRAC, ACCEPT / DECLINE, WITHDRAW, CANCEL PRAC, JOIN LOBBY; the challenge's dialog, a call-off's reason) in `qwl_page_clan_prac.c`. |
| `qwl_page_stats.c` / `.h` | The statistics panel, LADDER's STATISTICS and a tournament's: the players by their averages as the website shows them (GENERAL, WEAPON CONTROL, ITEM CONTROL), who leads the board in four figures over a table, a page at a time, sorted by the heading pressed. The page it's on says whose board and where. |
| `qwl_page_tourn.c` / `.h`, `qwl_page_tourn_<part>.c` | TOURNAMENTS: the page, its state and hooks in `qwl_page_tourn.c`; the banner, the list, one tournament (its head, STANDINGS, PLAYOFFS, TEAMS), its INFORMATION and its FIXTURES (`qwl_page_tourn_rounds.c`: the rounds along the top, a row a match) in files of their own behind `qwl_page_tourn.h`; its STATISTICS is the ladder's panel (`qwl_page_stats.c`). Playing in one (`qwl_page_tourn_play.c`, the web's `TournamentChallengeAction`): a fixture of yours offers CHALLENGE (a kickoff picked in a dialog), WITHDRAW, ACCEPT / DECLINE, CANCEL MATCH (why typed), JOIN LOBBY, in the cell at its row's end; YOUR MATCHES gathers them on INFORMATION. |
| `qwl_page_match.c` / `.h`, `qwl_page_match_<part>.c` | MATCH REPORT, a place stepped into (its tabs in the top bar): the page, its names and the series added up in `qwl_page_match.c`; the head (verdict, score, its play of the game to watch again), SUMMARY (the players and their ranks, the maps), MAP BY MAP (each map's card and table), OVERALL (the player of the match, the sides compared, everyone's totals) and COMMENTS (the website's thread on the match, its count in a bubble on the tab, Reddit's way: replies a step in each, hooked onto their thread's line by an elbow, folded away on it; the best first; votes, REPLY, reactions as chips, the emoji picker; one taken down kept for its replies; yours taken down by the trashcan, pressed twice) in files of their own behind `qwl_page_match.h`. |
| **ui/** | |
| `qwl_ui.h`, `qwl_ui_tokens.h`, `qwl_ui_widgets.h` | The UI framework's interface (below). Two parts are headers of their own that it includes, never included alone: the tokens (`qwl_ui_tokens.h`) and the widgets and components (`qwl_ui_widgets.h`). |
| `qwl_ui.c` | The canvas (frame, scale, units), hit regions, rects, easing and hover weights, scaling what's drawn. |
| `qwl_ui_draw.c` | Pictures (loaded on demand, kept warm, dropped when idle), nine-slices, plates, fills, glows, sprites, streams, live 3D models, clipping, colour compensation. |
| `qwl_ui_text.c` | Text: the baked fonts and FreeType glyphs, measured, wrapped, placed. |
| `qwl_ui_components.c` | What every page draws alike: panels, buttons, pills, stats, the profile card, rounded / slanted pictures, chevrons, badges, portraits, the play disc, the QWLR chip. |
| `qwl_widgets.c` | The interactive widgets: nav cells and tab rows, chips with a gliding selection, dropdowns, back links, scroll state, progress, live pulse. |
| `qwl_ui_internal.h` | Private to the files above: screen units (`SX` ...), the clip, colour compensation, the picture cache. |
| `qwl_fx.c` / `.h` | Particles: immediate-mode emitters keyed by id over one pool, drawn as light or solid. |
| **engine/** | |
| `api/qwl_api.h`, `api/qwl_api_<area>.h` | The API client's interface: sign-in, the session, and every read the pages show, as snapshots the screen polls. `qwl_api.h` holds what every area uses and the client itself; each area's part (clans, players, games, shop, notify, friends, custom, chat, tourn, matchmaking, voice) is a header of its own that it includes, in the order they need each other, never included alone. |
| `api/qwl_api.c` | Its core: the session and preferences files, who's signed in, `QWL_API_Init`. |
| `api/qwl_api_http.c` | HTTP: every request through `QWLA_Request` over one shared curl connection cache, the session's cookie and CSRF token on it; the worker threads requests run on (`QWLA_Submit`); whether the server can be reached; the words for a failure. |
| `api/qwl_api_cache.c` | The keyed snapshot cache most reads go through (`QWLA_CacheGet`): what's due (`QWLA_Due`, the one staleness rule), optimistic edits and the writes behind them (`QWLA_Fire`), the loading mock. |
| `api/qwl_api_json.c`, `api/qwl_api_url.c` | The JSON helpers every parser uses (`QWLA_CopyStr`, `QWLA_JSide` ...: each reads one key, range-checked, its "none" for anything else), and `QWLA_BodyText` (typed text made a body's UTF-8: a chat message, a clip's title); URL text: a name as a path segment, a query's values, a request line's target (what the sign-in's loopback listener reads), and the allowlists for what the session reaches (`QWLA_TokenOk`: a header-safe value, `QWLA_BaseOk`: an API base it may go to). |
| `api/qwl_api_me.c` | Who you are: the UserSession payload (`/api/me`, what signing in and changing your continent answer) into `qwl_me_t`, with nothing of the network's so it's tested and fuzzed. |
| `api/qwl_api_<area>.c` | An area each: auth (who am I, password, the Google / Discord browser hand-off, logout), players (ladder, profiles, a profile's tabs, clips: the feed, reactions, saving one cut from a replay), shop, games (recent / active / scheduled, the season, match reports), matchmaking (the queue polled as the website does: heartbeat, the session while it forms; your home continent, cap and choices per server, join, ready / vote / decline in order; an arranged match's lobby joined and left; who's searching), arranged (an arranged match's answer beyond a queued one's — its lobby, tournament, veto, antilag vote, server swaps — and its veto / vote / swap writes), notify, friends (the list, requests, finding a player, asking one), clans (the directory, a clan, its games and what it has coming, its invites out, your clans, the prac between two and its maps; a clan page's changes in order: invites, captaincy, removal, leaving, disbanding, a prac challenged / answered / called off; clan and prac events), custom (a custom game's lobby, the maps a mode takes, who to invite, the invites to you; its changes in order; its events; your presence beat), tourn, challenge (your entry in a tournament, the challenges to your teams, a fixture's challenge made / answered / called off; tournament events). An area's changes that carry a body or whose refusal is shown go through one ordered queue (`qwl_api_act.c`: `QWLA_Act`, what came of them in a `qwl_outcome_t`). |
| `api/qwl_api_internal.h` | Private to the API's files: the session state and its lock, requests, the workers, the cache, the helpers, each with the file it's in. |
| `api/qwl_api_pings.c` | Your ping to the game servers, as the website's Play measures it: the continent's servers to ping (`GET /api/pings/targets`) and its external qwfwd proxies (a match can be joined through one), each STUN-pinged (`qwl_stun.c`), the result stored on the server (`POST /api/pings`), one sweep at a time; a join sweeps first when they're stale — over the hour by the client's clock, or by the API's (`/api/pings/fresh`: a server come up since) — waiting on it, and is dropped if a leave came in meanwhile or the continent it's on was refused. Another account's pings are dropped. `QWL_API_PingRemeasure`: the player's own sweep, whatever's fresh; failed, what was measured before stands. |
| `api/qwl_api_servers.c` | The servers you can be put on: your ping to each as the matchmaker reads it (`GET /api/pings/mine`), the lowest you can be matched on (`best_ms` of `GET /api/pings/fresh`), both asked for again after a sweep, and the choices per server (who's open to you, how a ping is shown: rounded up). |
| `api/qwl_api_cap_offer.c` | A raise of your max ping offered for one match on one server: read when a search starts and when the stream is back (`GET /api/queue/cap-offer`), kept by its `cap_offer` event, answered with `POST .../accept` and `.../decline`. Your saved max ping never changes. |
| `api/qwl_api_chat.c` | Direct messages: this session's conversations, in memory only (gone with the client or the account); sending (`POST /api/chat/dm`, shown SENDING at once, settled by its answer or the stream's echo; a retry under the same client id is delivered once); a `dm` event's parser. A match lobby's room the same way (`POST /api/chat/lobby`, `lobby_chat` events): held for its session only, never retried, the server's rate kept here (over it: TOO FAST, no request). |
| `api/qwl_api_comments.c` | A match report's comments: the thread a keyed snapshot (`GET /api/matches/<id>/comments`), fetched again when the stream says it changed (the open report's only, every 2 s at most) and after a post, a delete or a reaction lands (an ordered change queue, refusals in its outcome; a reaction shown at once in the thread held). `qwl_emoji`: the website's emoji set, its reactions' too. |
| `api/qwl_api_events.c`, `api/qwl_api_sse.c` | The event stream: while a session is held, one connection to `GET /api/stream` on a worker of its own (a pool of one), kept up by itself — retried after a doubling wait with jitter, dead when quiet past the server's keepalive, refused (401) till the next sign-in; its events handed out each frame (a message to the conversations, a friend's change to their lists, which are then only slowly polled). `qwl_events` says how it stands. Its wire, server-sent events read from any split of the bytes, in `qwl_api_sse.c`, with nothing of the network's so it's tested and fuzzed. |
| `api/qwl_api_stats.c` / `.h` | The statistics boards: a ladder's players by their averages (`GET /api/stats/players`) or a tournament's (`GET /api/tournaments/<slug>/leaderboard`), in one shape, a page at a time; and who leads one in a figure. |
| `api/qwl_api_voice.c` | Voice's ticket (`POST /api/voice/join`): a room, the relay's address and the key it expects; only the latest request's answer lands. |
| `qwl_host.c` / `.h` | The cvars and console commands the screen uses (the engine keeps pointers to them, so they live in the exe); what the engine side shares: the local player's sound channels, and (`qwl_host_io.c`, nothing of the engine's in it, so it's tested on its own) numbers read from outside text (`QWL_ParseInt` / `QWL_ParseFloats`), a file put in place whole (`QWL_Host_FlushFile` / `QWL_Host_ReplaceFile`). |
| `qwl_config.c` / `.h` | Config history, the safety net under SET UP YOUR QUAKE, and the setups a player names; no file name ever asked for. `config.cfg` kept in `configs/backups/config-<date>.cfg` before it's written (no backup, no write; none when a backup or a config holds it already), the newest 10 kept. The configs listed: every whole config in `configs/` (`cfg_save`'s banner on top; partial ones like `tp_binds.cfg` left out: loaded as a config they'd wipe the rest), and the ones SAVE AS NEW keeps (LAN: `lan.cfg`, so `cfg_load lan` works; first line `// QWLeague setup: <name>`), never pruned, never over a file there. The first save keeps the setup found as the config "Before QWLeague" (from an earlier build's `config-before-qwleague.cfg`, else the oldest backup, else `config.cfg`), once (`backups/qwleague-first.kept`). Loading any is `cfg_load`, in memory (a backup copied to `configs/qwleague-loading.cfg` first: `cfg_load` reads `configs/` only), queued as `qwl_cfg_load` (SET UP YOUR QUAKE asks from its draw), which runs `cfg_load` and queues `vid_restart` after the config's lines (`QWL_Config_LoadNow`; a restart queued first ran ahead of them); `config.cfg` changes only with SAVE. |
| `qwl_hot.c` | Dev client only: loads `qwl_ui.dll` and swaps it in while the client runs (*Live UI reload*). |
| `qwl_download.c` / `.h` | One file fetched from a URL to disk, whole (through `.part`, kept only when it all came): the size capped, a stall or no answer given up on, each piece handed on as it comes (a hash kept). On a worker; the clip player's demos and the update's files. |
| `qwl_clip.c` / `.h` | Clip / demo replays: download (cached as `demos/qwl/match-<id>.<ext>`, never by the server's own file name), missing-asset fetch, playback. |
| `qwl_pool.c` | Worker pools made at start-up: the API's requests, long jobs (a replay's download, sign-in), voice. Nothing makes a thread mid-session. |
| `qwl_voice.c` / `.h` | In-client voice chat, the main thread's side: its cvars and commands, what the UI asks for (the Voice Lab, a match's room, leave, channel, admin), the API's ticket handed to the worker, auto-join following your match, the speakers' volumes kept across runs, the join / leave cues, the status the UI reads; the audio lock every SDL device open / close takes; the HUD's `voice` element (`hud_voice_*`: where who's talking goes, moved in the HUD editor with `scr_newhud` on, or on SETTINGS' VOICE with either HUD; its show is `qwl_voice_hud`). The protocol and the relay: the qwleague repo's `docs/voice.md`, `backend/voice-go`. |
| `qwl_voice_internal.h`, `qwl_voice_worker.c` | What the voice files share; voice's own worker (a pool of one), the only code touching its devices, codec and socket: the relay connection, capture and playback, mixing, the status it reports. |
| `qwl_voice_mic.c`, `qwl_voice_jitter.c`, `qwl_voice_net.c`, `qwl_voice_wire.c` | Voice's parts with nothing of the engine's, each built and tested on its own (`tools/voice/`, `tools/tests/`): the mic (RNNoise, the automatic level, the gate, Opus), a speaker's jitter buffer (a spurt ends on a mark, or, for the game's wire which has none, on silence), the relay's wire (UDP, AES-GCM, the replay window), the game server's wire for one speaker (its one-byte sequence in 2.5 ms steps made 20 ms frame numbers; only 20 ms Opus taken). |
| `qwl_voice_game.c` / `.h` | Voice on the game server's wire (ezQuake's, FTE's), the main thread's side: the queues to and from the worker, and the two calls `snd_voip.c` makes (`QWL_VoiceGame_Receive`, `QWL_VoiceGame_Transmit`). On from our own spawn (`Game_Wanted` in `qwl_voice.c`: in a team game of your league match, or in any team game with `qwl_voice_anyserver 1`, as a player, on a server that takes voice; held through a map change; the relay room is left then and auto-join stays out), our voice plays what the server sends and sends our frames, and upstream's own capture and Opus playback stay off; a demo, Speex, and everything while it's off stay upstream's — but once you leave your match's voice (LEAVE, its Discord channel instead) the game server's is dropped and nothing is sent, by ours or upstream's, till JOIN VOICE or the match is over (`QWLV_Game_Hush`). Who's who: the screen layer (`VoiceHud_Roster`, `qwl_voice_hud.c`) matches your side of the match to game slots by name and tells voice (`QWL_Voice_SetGameRoster`); the status then lists them as peers in one channel, `team`, so the volume, mute, talking rings and HUD work as on the relay. On the game server our bitrate is capped at 32 kbit/s (`QWLV_GAME_KBPS_MAX`), ezQuake's `+voip` key talks like `+qwl_voice`, `cl_voip_play 0` silences it and sends nothing, and `cl_voip_send`'s own VAD, upstream's per-player `voip_volume` and the other `cl_voip_*` settings are ignored (ours are `qwl_voice_*`). Only a teammate's voice is played (by the game's team strings; our own slot, spectators and other teams are dropped, whatever the server's routing sends), the opt-out is the relay's (`qwl_voice_auto`, LEAVE: `Match_Voice_Wanted`), and while the game carries the team the status has no admin and no channel to pick, so those buttons stay away. |
| `qwl_stun.c` / `.h` | The ping itself, with nothing of the engine's (tested and fuzzed on its own): a STUN Binding request to qwfwd on every server at once, eight rounds, the warm-up dropped, the median of the rest (the website's method, over a native socket instead of WebRTC). |
| `qwl_import.c` / `.h` | The import of an old ezQuake (IMPORT's work): three jobs on the long-jobs pool, one at a time — FIND (the places an ezQuake may be, the Quake ones kept), PICK (what one holds, kind by kind: `rules[]`), COPY (into the game folder: the paks always; one of ours never written; a file here kept, or (the page's default) theirs win: what's in their way — the same name, in each look they bring what they haven't got, another Quake's packs — moved to `before_import/<when>` in the game folder, nothing deleted, the packs once the reload has let go of them; each file whole, through `.tmp`; paks, pictures and maps shared with the old install where they can be — a clone, else a hard link — configs always copied; their `config.cfg` the client's own when it has none, else `imported.cfg` beside it; the loose `.cfg` files of `qw/`, `ezquake/` and `id1/` too, where teamsays are kept; never their `autoexec.cfg`, but the configs it or their `cl_onload` `exec`s are run at the end of the config brought, but one that loads a config itself). Their old install is only read. A copy done, the filesystem reloaded, their config put on when it came as the client's own, and the video restarted (`QWL_Import_Frame`: their textures and skins drawn at once); loading a config restarts the video too (`QWL_Config_Load`). |
| `qwl_import_os.c`, `qwl_import_internal.h` | ...the operating system's part: folders walked (any case: Steam's `ID1/PAK0.PAK`) and listed, files shared, the room free, and where an ezQuake may be: Windows the `qw://` handler, one running, Steam, GOG, installed programs, the usual folders on each drive; Linux and BSD the `qw://` handler (`mimeapps.list` → `.desktop` → `Exec=`), `/proc`, Steam, the usual folders; macOS Steam and the usual folders. |
| `qwl_import_parse.c` | ...the parsers of what other programs wrote (a command line's program, Steam's `libraryfolders.vdf`, a `.desktop`, a `mimeapps.list`), with nothing of the engine's, so they're tested and fuzzed on their own. |
| `qwl_install.c` / `.h` | Where the client ships (read-only: its exe's folder, a bundle's Resources) and where the player's game folder is (writable; *Running it* below), the client's own home in it, the Quake we ship, and the engine's temporary files (in `%TEMP%` on Windows). |
| `qwl_pack.c` / `.h` | Our own art, readable from any thread: `<basedir>/qwleague`'s pk3s, their directories read once at start into a fixed index, and its loose files (*Our art* below); and the trophies fetched from the site, looked for only in `<basedir>/qwl-cache` (`qwl_trophy.c`). |
| `qwl_pack_parse.c`, `qwl_pack_internal.h` | The pk3s' parser (the end record, the central directory, each file's local header), with nothing of the engine's, so it's tested and fuzzed on its own. |
| `qwl_picload.c`, `qwl_stream.c`, `qwl_text.c` | Pictures and model textures loaded in the background, animated covers streamed like video, FreeType glyphs rasterised on first draw (*Loading* below). |
| `qwl_model3d.c` / `.h`, `src/glsl/qwl_model.*.glsl` | Live 3D models for the UI (*3D models*): loading, joining to the GPU's buffers, drawing. |
| `qwl_model3d_parse.c`, `qwl_model3d_internal.h` | The model parsers (.md3, Quake's .mdl, a character's .rig) with nothing of the renderer's, so they're tested and fuzzed on their own; the model as parsed, shared by the two. |
| `qwl_orb.c` / `.h` | Orb mode's orb (KTX `k_orb`, sent as `progs/s_light.spr` with all three colour effects): a crackling white charge in QMB particles (a white sphere, thin arcs spinning round it on tilted orbits, redrawn on the orb each frame, bolts that strike nearby surfaces and spark), a flickering white rocket-sized light (`r_rocketlight`, `gl_rl_globe`), no trail, its hum kept on it, a shimmering lens round it (`qwl_warp.c`); its burst when it runs out stuck (flash, shockwaves, bolts to the walls, sparks, a ring that bends the picture); a player's teleport out to it, plain at both ends for whoever's watching: where they left (the room lit, the picture twisted shut and left shaking for a second or two, bolts and sparks drawn in, their shape left standing in light, embers rising off it), where they land, beamed in (a thin pillar of lightning struck down onto them, light run up through their body, a ring over the floor, the picture bulged out once, in the teleport fog's place; for the others only: the one who landed sees none of it, the fog neither); `qwl_orb_mock teleport|arrive|burst` plays the leaving, the landing or the burst in front of you. |
| `qwl_orb_hud.c` | The HUD's `orb` element (`hud_orb_*`, registered from `hud_common.c`'s `HUD_Init`): placed, scaled and moved like any other with `scr_newhud 1`, and drawn over the classic status bar too (`hud.c`'s `HUD_Draw` calls `QWL_Orb_HudClassic` with `scr_newhud 0`; `hud.h` declares upstream's `HUD_DrawObject` for it). A still round badge (`gfx/qwl/orb-hud.png` and its ring's `orb-ring.png`, `tools/qwl_orb_icon.py`): a red disc with the orb on it in white, lit when it's ready (popping once as it comes ready), greyed once it's thrown and on its cooldown, ringed while the thrown orb is stuck by its time left, draining; under it, small, the key bound to `cmd orb` (UNBOUND, red, with none); only while the server has orb mode on. |
| `qwl_warp.c` / `.h` | Warps in the game's 3D view, held or timed at a point in the world: each frame the ones in sight are projected to the screen and the 3D view is copied and drawn back bent round them (a lens, a ripple, a pinch), only while one is up. |
| `qwl_trophy.c` / `.h` | The trophies tournaments give, from the site's library: each one's files fetched the first time a trophy room shows it, checked against the SHA-256s its row gives, kept in `<game folder>/qwl-cache` (safe to delete), and the textures of all but the last few let go. |
| `qwl_sha256.c` / `.h` | SHA-256 (whole, as pieces come, or a file's), base64url and hex: the sign-in's PKCE challenge, the update's and the trophies' files checked, a chat message's id. |
| `qwl_update.c` / `.h` | The client keeping itself up to date (*Updates* below): at start, once, a job asks the API for the newest release; newer, its changed files fetched (`qwl_download.c`), each checked against the release's hash, and staged as `<file>.new`, the index last; the next start puts them in place before anything's mounted (`QWL_Update_Apply`, from `fs.c`). Every release is required: the install's version goes with every request (`X-QWL-Client`), a 426 or a `client_release` event asks again (`QWL_Update_Frame`): a newer one found then locks the client behind a dialog, fetched when the player says (`QWL_Update_Go`); once it's in the client restarts itself. |
| `qwl_update_parse.c`, `qwl_update_internal.h` | ...the release's parser (the API's manifest and the install's index are one JSON), to the API's own rules: paths that stay in the game folder, real hashes, an https `files_base`. Nothing of the engine's, so it's tested and fuzzed on its own. |
| **generated/** | `qwl_theme.h` (`tools/qwl_theme.py`), `qwl_catalog.h` / `.c` (`tools/qwl_catalog.mjs`), `qwl_anims.h` / `.c`, `qwl_avatars.h` / `.c`, `qwl_facets.h` / `.c` (`tools/qwl_assets.py`), `qwl_font.h` / `.c` (`tools/qwl_charset.py`): a table declared `extern` in the header, defined once in the `.c`; `qwl_orb_stage.h` (`tools/qwl_orb_stage.py`): defines only, the eye THE ORB's stage was drawn from. |
| **elsewhere** | |
| `src/menu.c`, `src/host.c`, `src/cl_screen.c` | Upstream, wired: `togglemenu` opens the screen when disconnected, startup lands on it, the overlay over the game (the voice HUD); Quake's menu sound (`misc/menu2.wav`) not played as the screen comes up (it has its own); the screen drawn under the console while the console's down over it (it runs on: `M_Draw` lets `m_qwleague` through with the console's keys, `cl_screen.c` draws it before the console then). |
| `src/snd_main.c`, `src/snd_voip.c` | Upstream, wired: the game's sound opens and closes its devices under voice's audio lock (`QWL_Voice_AudioLock`), and holds SDL's audio by a reference of its own (`audio_ref`: an `s_restart` never quits the audio voice holds); an "any channel" local sound passes over the UI's channels (`QWL_SND_CHAN` up, *Sounds together*). `snd_voip.c` also hands the game server's voice to our voice: `S_Voip_Parse` offers each Opus message to `QWL_VoiceGame_Receive`, and `S_Voip_Transmit` first calls `QWL_VoiceGame_Transmit`, which, when it is on, writes our frames and stops upstream's capture (`qwl_voice_game.c`). |
| `tools/qwl_*` | The asset bakers, the dev loop, the review checks, the 3D model pipeline (*Assets and the dev loop*). |
| `tools/tests/` | The tests (`qwl_dev.sh test`, `run.sh`): our engine-side units built natively with the sanitizers against a stub engine (`stub/`) and a fake network (`fake_api.c`); known answers, the API's cache under the thread sanitizer, fuzz targets with their corpora; `fixtures/` the API's real answers (`capture.sh` refreshes them). |
| `.claude/skills/` | Project skills for Claude Code (`qwl-3d-model`: adding a 3D model). |

**Merging upstream.** QW-Group's `master` comes in as a merge from the
`upstream` remote (its push URL disabled: never pushed to), on a branch of
its own, and lands in `dev` as a merge commit, never a squash. The review
checks (`qwl_check.py`) tell upstream's code from ours by the merge's
upstream parent, and the next merge starts from it. CI fetches `upstream`
for the same reason.

## Code conventions

The rules every change meets — structure, size, names, the C itself,
memory, errors, untrusted input, threads, clean code, the UI, the API
client, builds and checks — are in [docs/c-standard.md](docs/c-standard.md),
with the working loop and the pre-commit list in [CLAUDE.md](CLAUDE.md). In short: `pages/`, `match/` and `screen/`
use `ui/` and `engine/`; `ui/` uses `engine/` only; `engine/` uses neither
(`qwl_hot.c` aside). Data flows one way: the API fetches, the state decides,
the views draw.

## UI framework (`src/qwleague/ui/`, `qwl_ui.h`)

Everything QWLeague-styled is drawn through one small immediate-mode layer;
pages call `UI_*` directly.

- **Canvas.** A virtual screen `CH` units tall (`720 / qwl_ui_scale`), `CW`
  wide for the window's aspect. `UI_BeginFrame()` / `UI_EndFrame()` bracket a
  frame; widgets register hit regions with an int id while drawing and the
  frame resolves `UI_Hover()`.
- **Tokens.** `qwl_theme.h` is generated from the web app's `@theme` block
  (`tools/qwl_theme.py`), so `COL_*` are the website's colours; the client's
  own (`COL_*`, `QWL_HEX_*`) are named in `qwl_ui_tokens.h`.
- **Layout.** `qwl_rect_t` plus `RInset`, `RCentered`, `RCutLeft/Right/Top`
  (take a slice, keep the rest), `RCol`, `RCell`. A row is three cuts, not
  arithmetic.
- **Text.** `UI_TextBox(rect, style, halign, valign, str)` places text by real
  font metrics — the charset baker measures cap top and baseline
  (`qwl_font.h`) — so `VA_MIDDLE` centres caps exactly. Styles:
  `TBody`, `TLabel` (tracked caps), `THead`, or `TS(...)`.
- **Widgets.** Surfaces separate by tone, never outlines; accent rims only
  mark state (selected / focused / live). `UI_Button` (a flat rounded plate
  + glow + centred label: primary / muted / danger), `UI_Badge`,
  `UI_ChevronButton`, `UI_Portrait`.
- **Shared widgets** (`qwl_widgets.c`): a page's tabs are never its own
  (they're the shell's: `subnav` / `topnav`), `UI_Chips` (a wash that glides), `qwl_glide_t` for any other moving
  indicator, `qwl_scroll_t` for scrolled views, `UI_ProgressSweep`,
  `UI_LivePulse`, `UI_Tooltip`. `UI_Box` is every box (a row, a card, a
  panel: `COL_ROW` and its kin, edged in `COL_BOX_RIM`); `UI_Card` a flat
  fill in a colour of its own (a badge, a bar, a picked tile). A player on a
  dark slip is `UI_PlayerSlip`, the player of the match's badge `UI_MvpBadge`,
  a game on now `UI_LiveBadge`. Rules over dark surfaces come in three weights:
  `COL_RULE_FAINT`, `COL_RULE`, `COL_RULE_STRONG`. Reach for these before
  drawing a tab bar or a hairline by hand.
- **Pictures.** `UI_Pic` (stretched), `UI_NineSlice` (rounded panels from a
  96px square), `UI_Plate` (a shape that carries its own shadow margin).
- **Loading.** Nothing a page shows the first time is loaded on the frame
  that draws it: a page's first visit used to stall for as long as its art
  took (the play page's character, ~700 ms). Every picture is decoded by
  `qwl_picload.c`'s workers, wanted-now ahead of prefetched, and put on the
  GPU a band of rows at a time within 2 ms a frame (`R_StreamTextureBegin` /
  `End`); it fades in when it lands. A model's `.md3` is parsed by a worker of
  `qwl_model3d.c` and its textures go the same way; a page warms its models
  from its `prefetch` hook (`UI_PreloadModel`), and `UI_Model` draws nothing
  until they're in. Animated covers and frames play from the website's own
  AVIFs (`gfx/qwl/stream/<name>.avif`, their shapes in `streams.txt`):
  `qwl_stream.c` gives each its own AV1 decoder (libavif over dav1d), a
  worker decoding a few frames ahead into one texture per stream. Glyphs are rasterised one by one as first drawn, within a
  budget a frame (`qwl_text.c`). The workers all start at `QWL_Host_Init`: a
  thread made mid-session, with the driver's frames queued, held the GPU up
  ~100 ms. Should a frame stall anyway, the UI's clock (`UI_Now()`, which
  every entrance and fade-in runs on) counts it as a normal frame
  (`UI_STALL`), so the entrance still plays in full.

Components draw a whole piece of the web app from data, so a page only
fills in a struct: `UI_ProfileCard(rect, &(qwl_card_t){ name, avatar, cover,
online })` is the web's ProfileCard (cover art at 3:4, ringed portrait, name).
Rings around portraits are baked pics (`avatar-ring*`) drawn in the portrait's
own box, never `UI_Circle`, which lands a little off the sprite.

## Screen architecture

`qwl_screen.c` routes; pages do the work. Each page file ends with its
`qwl_page_t`, a table of hooks the core calls (any may be NULL):

| Hook | Called |
|---|---|
| `draw(dt)` | every frame while it's the page |
| `enter()` | arriving from another page: start over (first tab, top of the scroll) |
| `nav()` | its nav item clicked (the top bar's; SETTINGS' cog), e.g. back to the tournament list when already there, SETTINGS closed again; true = handled |
| `open(arg)` | opened at something from elsewhere (`Page_Open`): a player's name, a report's id, a tournament's slug and tab |
| `click(id)` | one of its regions clicked |
| `key(key, unichar)` | a key, before the screen's own handling; true = used |
| `scroll` | not a function: a pointer to its `qwl_scroll_t`; wheel, arrows and page keys move it |
| `hover(id)` | a region under the pointer: prefetch what clicking it would open |
| `prefetch()` | its nav item hovered, or sign-in: fetch its data (and warm its 3D models) ahead of the first visit |
| `command(name)` | a console command (args in `Cmd_Argv`); true = it was this page's |
| `mouse(ms)` | raw pointer events (settings' slider drag) |
| `persist(p)` | `PERSIST(p, var)` each piece of state that survives a live reload |
| `leave()` | left another way (another page; the game, for SETUP): what it holds unsaved lets go |
| `ground()` / `stage()` | its ground's own colour; how much of it is a lit stage (`qwl_ground.c`) |
| `live()` | every frame, whichever page is up: true = something of its own is on now, a live dot after its nav label (ACTIVE GAMES') |
| `overlay(dt)` | over the bars and the queue box (its modal), under the screen's own |
| `subnav` | not a function: its own tabs on the sub-bar, declared (`qwl_navtabs_t`: `label(i)`, count, `selected()`, `pick(i)`) |
| `topnav` | ...or its tabs in the top bar, in place of the nav (same type); needs `back` |
| `back()` | out of a place stepped into: the top bar's back and ESC |

Navigation chrome is the shell's, never a page's. The top bar is drawn by
`qwl_menu_shell.c`, and so are a page's own tabs, in one of two
places:

- **`subnav`** — a main section's views (Ladder's modes, Schedule's kinds):
  the sub-bar under the top bar, the nav staying up. The page lays its
  content out from `SUBNAV_BOTTOM`; content scrolled under the bar fades out
  (`Draw_BackdropFade`).
- **`topnav`** — a place stepped into (a profile): its tabs take the top bar
  over, the nav and PLAY giving way to a back chevron (the page's `back`,
  ESC too). It's left by back, not by the nav; the account cluster stays.

The core owns the click ids (`HIT_SUBNAV0..`, `HIT_TOPNAV0..`, `HIT_BACK`)
and hands a pick back to the page, which sounds it. Every nav item is a
`UI_NavCell` (hover wash, the open one filled and bordered, a press turning
white to orange); the tab rows (`UI_SubNav`, `UI_NavTabs`) arrive one tab
after another when they change. Your profile isn't in the nav: the avatar
opens it.

Click ids: the screen keeps a handful (`HIT_TAB0 + page`, top bar, footer,
a modal's backdrop). Each page numbers its regions from its own base
(`QWL_HITS_LADDER` ...) in an enum in its own file, so ids never clash and no
other file needs them. Clip cards appear on two pages (CLIPS, a profile's
CLIPS tab), each routing the cards' regions to them (`ClipCards_Click`,
`_Hover`, `_Key`).

The core reaches a page only through its `qwl_page_t`. Another page or the
shell sends you to one with `Page_Go(tab)`, or opens it at something with
`Page_Open(tab, arg)` (a player's name, a report's id, a tournament's slug
and tab). What shows over or instead of every page (the sign-in, the patch
notes, a replay's controls and its hand-off) is the shell's, in `screen/`.

A fetch that isn't in: `Draw_Fetch(rect, state, "WHAT", error)` in place of
what it would show, never ad-hoc text. On its way, it shows the spinner once
the fetch has taken a moment, and that the server's slow after 5 s. Failed, it
says why (`QWL_API_FailText` words every status and transport error) and offers
TRY AGAIN (`Fetch_RetryId`, routed by the screen to `Fetch_Retry`, which calls
`QWL_API_RetryNow`). Failed snapshots are asked for again every `QWLA_RETRY`
seconds anyway (`QWLA_Due`, the one staleness rule). While the server can't be
reached at all (`QWL_API_Offline`), the shell raises a strip over the footer. A
page shows nothing made up while its data isn't in: no zeros, no "unranked".

A new page: `pages/qwl_page_<name>.c` with a `TAB_*`, a `QWL_HITS_*` base and
a `page_<name>` table; register it in `pages[]` in `qwl_screen.c` and list
the file in `QWL_UI_SOURCES` in `CMakeLists.txt` (that's all: the exe, the
dev DLL and live reload all take it from there). State the page alone uses
stays `static`. A page that grows tabs of its own splits as the profile
does: a file per tab and a private `qwl_page_<name>.h` for what they share.

## Assets and the dev loop

| Tool | What |
|---|---|
| `tools/qwl_assets.py` | The single manifest of every `gfx/qwl` picture: plates, nine-slices, blooms, ground, mode tiles, tier badges. `--scale 2` is sharp to 1440p, `3` (default) at 4K. ~3.5 min for all. A full bake records what it was made from (`gfx/qwl/baked.from`); `--check` refuses a stale one, and `tools/package-win.sh` / `package-linux.sh` run it before packing. |
| animations | The web's living covers/frames are AVIF sequences. `anim_sheet()` in qwl_assets.py decodes them (PIL), keeps ≤20 fps / ≤96 frames, packs a sprite sheet ≤2048 px and records frames/cols/fps in `src/qwleague/generated/qwl_anims.c`; `UI_Anim()` plays it. WebP stills are plain `copy()`. |
| tier aura | Diamond and up, after the web's rankAura.ts: hollow halo, ray fan (baked rotation frames), sheen masked to the medallion (baked frames), glints, motes. `Draw_TierBadge()`. |
| `tools/qwl_icons.mjs` | Renders the web app's SVG icons (LeftNav.svelte + extras) and the nav logo through headless Chrome, into the tracked `assets/qwleague/gfx/qwl/` (re-run `icons` and commit when the web's icons change). |
| `tools/qwl_orb_stage.py` | THE ORB intro's arena, drawn still from one eye, into the tracked `assets/qwleague/gfx/qwl/orb-stage.png`, and that eye and the arena's geometry into `generated/qwl_orb_stage.h` (re-run both together and commit them). |
| `tools/qwl_charset.py` | Bakes the two UI fonts and their advance tables + metrics; `--metrics <art>` re-measures existing charsets. |
| `tools/qwl_pack.py` | Packs the baked art into the pk3s a release ships (`qwleague/*.pk3`, *Our art* below); `package` runs it. `--one` packs one folder: ezQuake's effect images (`misc/effects`), its charsets (`misc/charsets`). |
| `tools/package-linux.sh` | The Linux client as an AppImage (`dist/QWLeague-<arch>.AppImage`, *Running it* below): the build, our art beside it, its libraries, `tools/linux/`'s `AppRun`, menu entry and icon; and the Linux release's files beside it (`dist/qwleague-client-linux-<arch>`: the art, `LICENSE.txt`, `ezquake/fragfile.dat`), and the libraries it bundles, where each came from (`dist/qwleague-libs-<arch>.txt`: their sources, `tools/linux/lib-sources.sh`). CI's `appimage` job runs it on Debian stable, without our art but with the shareware `pak0.pak` (`release/pinned.json`'s `id1/`, fetched from the bucket by its sha256). |
| `tools/qwl_release.py` | Publishes a release (*Updates* below): a package's files to the client-files bucket (`files/<sha256>`, only what isn't there), its manifest to the API (dev unless `--api` says), and the package's own index, `qwleague_install.json`; `--pin` uploads what isn't in the repo (our art, `id1/`) and pins it in `release/pinned.json`, `--pinned` takes it from there (CI's); `--setup` puts a download at its fixed link (the installer, the AppImage); `--keep` what a release keeps beside it, once: its source, its libraries' sources, its programs unstripped. |
| `tools/qwl_sign.py` | Signs our Windows programs (Authenticode, *Signing* below) with the certificate in SimplySign Desktop, through Windows' own `signtool` from WSL. |
| `tools/setup/` | QWLeague Setup (`build.sh` → `dist/QWLeague-Setup.exe`): the Windows installer, one window in the client's look: a layered window (its own rounded card and shadow, `UpdateLayeredWindow`) drawn in software each frame (`qwl_setup_gfx.c`: a 32-bit canvas, smooth blits at any size, opacity and turn, rounded fills, text as images), a carousel of the features on its left (`qwl_setup_show.c`: five animated slides from `tools/setup/art/`, the rank-up and the bracket among them), the steps on its right (`qwl_setup_draw.c`: where it goes and the shortcuts, the download's size and the room free, the progress, PLAY or CLOSE when done: nothing starts by itself). Installs per user (`%LOCALAPPDATA%\QWLeague` by default; never Program Files) the API's newest release, read with the client's own parser and checked file by file with its SHA-256 (`qwl_update_parse.c`, `qwl_sha256.c`), the index written last so the updater takes over; then the Start menu (and desktop) shortcut, an uninstall entry and itself as `uninstall.exe`, which removes what the index names (the player's own, `qw`, `ezquake`, `id1`, `qwleague` and the settings files, only when they say; never anything else in the folder). WinHTTP (loaded from System32 at run time, as every DLL it loads: none is ever picked up from the folder it's run from), no other library but jansson; built outside cmake against the cross-build's vcpkg. CI builds it for the branch's API and `qwl_release.py --setup` puts it at `dl.qwleague.com/setup/[dev/]QWLeague-Setup.exe`, only when it changed: the build is byte-for-byte the same for the same code (no link timestamp), so the file stays the same and Windows' SmartScreen trust in it can build. |
| `release/pinned.json` | What releases take that isn't in the repo (each file's path, sha256, size): our art (`qwleague/*.pk3`) and the Quake we ship (`id1/`: the shareware `pak0.pak`, id's licence for it, `ezquake-effects.pk3`, `ezquake-charsets.pk3`). Written by `qwl_release.py --pin` when they change, committed, with `release/pinned.from` (what they were made from: `qwl_check`'s *pinned*). |
| `tools/qwl_theme.py` | `app.css` tokens -> `src/qwleague/generated/qwl_theme.h`. |
| `tools/qwl_icon.py` | The game window's icon (`src/ezquake-icon.c`, 64x64 RGBA) from the exe's, `dist/windows/ezquake.ico` (the QWL mark). |
| `tools/qwl_dev.sh` | `theme icons assets build install package shot hot watch` — any subset, in order. `shot` runs the client with `qwl_autoshot` and collects the screenshots. |
| `tools/qwl_model3d.py` | A Meshy model -> a live UI 3D model (*3D models* below). |
| `tools/blender/qwl_logo3d.py` | The splash's 3D logo, cut from the site's logo SVG and its assembly baked as frames; prints the figures `qwl_splash.c` frames it by (*3D models* below). |

Every tool bakes into the game folder's `qwleague/` and
`dist/qwleague/qwleague/`, never the player's `qw/`. In the client,
`qwl_reload` re-reads `gfx/qwl` after a re-bake without a restart.

### Our art

Everything the client ships of its own (pictures, fonts, models, streams,
sounds) lives in `<basedir>/qwleague`, apart from the player's `qw/`, so an
import of their old ezQuake can bring its whole `qw/` without colliding with
ours, and an update replaces a few archives instead of a thousand files.

- **A release packs it** (`tools/qwl_pack.py`) into a few pk3s split by how
  often they change (`qwl-ui`, `qwl-covers`, `qwl-maps`, `qwl-stream`,
  `qwl-models`, `qwl-sound`): every file stored, not compressed (PNG, AVIF
  and MD3 are already), names sorted, one timestamp, so the same art makes
  the same bytes. The big photographic stills go in as AVIF (covers, map
  shots and cards, the characters' and relics' colour maps; never a normal
  or spec map: lighting data), 8-12 times smaller (the encoder is
  deterministic); the client reads a `.png`'s `.avif` first
  (`R_DecodeImageFile`, `QWL_Avif_Still`). A clip's card art
  (`clipthumb/`, `clipround/`, `clipflat/`) isn't shipped: the picture
  loader makes it from the map's shot (`qwl_picload.c`'s `Cut_Make`), and
  the pack skips any left in a folder. Names stay ours: under `gfx/qwl`, `sound/qwl`,
  `progs/<ours>`, `fonts/`, or a charset named `qwleague*`.
- **A dev folder keeps it loose** (`tools/qwl_dev.sh` bakes there), so a
  re-bake shows at once. Where a folder holds both, its pk3s win over its
  loose files, for the engine's search and `qwl_pack.c` alike.
- **Reading it.** The engine finds it through its search path (sounds,
  charsets). Our loaders read on workers, where the engine's zip reader
  can't go (`vfs_zip.c`: one open entry an archive, the main thread's
  allocator, a seek inflates to a temp file), so they go through
  `qwl_pack.c`: at start it reads the archives' directories into a fixed
  index that never changes after, and any thread then reads a file straight
  from its offset with a FILE of its own (`QWL_Pack_Read`,
  `_OpenVFS`). An archive that isn't ours (compressed, encrypted, zip64) or
  lies is left out; the mount runs before the console, so what it found is
  printed from `QWL_Host_Init` (`QWL_Pack_Report`). Adding a source file to `CMakeLists.txt` makes vcpkg rebuild its
ports (~25 min on this box, binary caching is off); editing existing files
is a ~1 minute rebuild.

## 3D models

The UI can draw a static model live, in 3D: the trophy room's relics turn,
tilt and zoom under the pointer. One call does it:

```c
// foot at (fx, fy), h canvas units tall, turned yaw / pitch degrees, zoom >= 1;
// false when it can't be drawn (classic renderer, no file): draw a picture instead
UI_Model(fx, fy, h, "progs/relics/beta-tester.md3", yaw, pitch, zoom, light, lit, alpha);
```

- **How.** The menu's draws are queued and flushed once a frame, so
  `qwl_model3d.c` renders each model when asked into an offscreen atlas
  (refilled every frame) and `UI_Model` queues that rect like any picture,
  with a floor reflection. Drawn at twice the screen's pixels for smooth
  edges; zoom narrows the camera, so close up stays sharp. The models are
  read from their `.md3` outside the engine's model cache: no map, the world
  renderer and the game's own models are untouched. Modern renderer only.
  They load in the background (*Loading* above); a page that shows one
  prefetches it.
- **Engine side.** `qwl_model3d.c` / `.h` and its shader
  (`src/glsl/qwl_model.*.glsl`), plus one-line registrations the renderer's
  tables require, each marked `QWLeague 3D models`: the program and its
  uniforms (`r_program.h`, `gl_program.c`), the vertex buffer (`r_buffers.h`),
  vertex array (`r_vao.h`, `gl_state.c`), rendering state (`r_state.h`,
  `r_states.c`) and the offscreen framebuffer (`gl_framebuffer.c` / `.h`).
  Changing them needs the exe rebuilt (`tools/qwl_dev.sh hot`), not just the
  UI DLL.
- **Files.** A model is four files beside each other under `qwleague/progs/<dir>/`:
  `<name>.md3` (64 Quake units tall, foot at the origin), `<name>.png`
  (colour), `<name>_norm.png` (object-space normals) and `<name>_spec.png`
  (r metal, g roughness); the last two are optional. They're new files in a
  folder of their own: no game model is replaced. They're tracked in
  `assets/qwleague/progs/` (so any checkout gets them with `tools/qwl_dev.sh assets`)
  and ship packed from `dist/qwleague/qwleague/progs/` (`qwl-models.pk3`).
- **Adding one.** Generate it in Meshy, download the textured FBX zip, then

  ```sh
  tools/qwl_model3d.py ~/Downloads/<meshy>.zip <name>        # --dir relics --tris 150000 --size 2048
  ```

  Headless Blender (`tools/blender/qwl_model3d_build.py`) cuts the mesh to
  `--tris` triangles, bakes the full mesh's detail into the normal map, writes
  the maps and the MD3 (`tools/blender/qwl_md3.py`) into
  `D:\qwl-models\export\progs\<dir>\` and installs them into `assets/qwleague/`
  (commit those), the game folder and `dist/`; the zip's files are kept in `D:\qwl-models\source\<dir>\<name>\`.
  ~15 s with a GPU. A relic then needs `model = true` in `relic_defs`
  (`qwl_page_profile_relics.c`); any other page calls `UI_Model`.
- **A tournament's trophy** needs none of that, nor a new client: an admin drops
  Meshy's export (its FBX zip, an `.fbx` or a `.glb`) in the site's admin
  (Trophies), the browser makes the same four files (the colour and shine as
  `.jpg`), and `qwl_trophy.c` fetches them. The
  site draws it with this shader's own body (`frontend/src/lib/three/trophyShader.ts`
  in the web repo): change the look here and copy it there.
- **The splash's logo** isn't a Meshy model: `tools/blender/qwl_logo3d.py`
  builds it from the site's logo SVG (`frontend/static/qwl-logo-anim.svg`),
  bakes the pieces coming together as its frames, and writes a pale-steel
  skin beside it. Run it with headless Blender (`--svg`, `--out`
  `D:\qwl-models\export\progs\intro`), then
  `tools/qwl_model3d.py --install qwl-logo --dir intro`; copy the `SP_LOGO_*`
  figures it prints into `qwl_splash.c`.
- **The look** comes from the colour texture; the shader adds a studio's
  light (key, fill, brighter from above), white highlights on smooth metal and
  keeps the texture's glows lit. `gl_picmip` / `gl_texturemode` don't apply.

## Live UI reload

UI work doesn't need a rebuild-and-restart: the dev client reloads the UI
code while it runs.

```sh
tools/qwl_dev.sh hot     # build + start the dev client (fullscreen, keeps drawing when unfocused)
tools/qwl_dev.sh watch   # leave running; save a UI file -> live in ~1.5 s
```

- `ezquake-hot.exe` is the client without the UI side (`QWL_UI_SOURCES` in
  `CMakeLists.txt`: `screen/`, `match/`, `pages/`, `ui/`); that builds into `qwl_ui.dll`
  beside it. `engine/qwl_hot.c` checks the DLL
  twice a second and, on a new build, saves the screen's state, swaps the
  DLL and restores it (`Menu_QWLeague_Persist` gathers each page's
  `persist` hook; a changed list of names / sizes, or more state than the
  buffer holds, starts fresh instead), then calls the old DLL's
  `Menu_QWLeague_Unload` (its pictures and textures let go) before swapping. A build that fails to compile leaves the last good UI up.
- Cvars and console commands belong to the exe (`engine/qwl_host.c`): the engine
  keeps pointers to them and only takes commands during startup. A new cvar
  or command goes there; its page's `command` hook handles it.
- Changes under `engine/` (the API client, `qwl_host.c`, 3D models) or to
  upstream files still need
  `tools/qwl_dev.sh hot` again (close the dev client first).
- `watch` rebuilds on a save anywhere under `src/qwleague/` and compiles from a
  mirror under `~/.cache/qwl-hot`: reading headers
  over `/mnt/d` makes the same build take 4-6 s.
- Release builds are unchanged: the UI is linked in, there is no DLL, and
  the dev targets are excluded from the default build. The dev exe is built
  without LTO (LTO drops functions the DLL calls) and must not be shipped.
- Art still reloads with `qwl_reload` after `tools/qwl_dev.sh assets`; the dev
  client runs it itself when a bake touches `qwleague/gfx/qwl/baked.stamp`.

## Cvars and commands

| Name | Default | Meaning |
|---|---|---|
| `qwl_startui` | `1` | Open the QWLeague screen at startup and on `togglemenu` while disconnected. `0` restores stock behaviour. |
| `qwl_font` | `qwleague` | Our screens' body font: a charset image (`textures/charsets/<name>.png`) in slots of its own. The console's and the HUD's stays the player's (`gl_consolefont`, povo5 unless they chose another). |
| `qwl_autoshot` | `0` | Dev: walk every screen, write `qwl_*.png` screenshots into the gamedir, quit. |
| `menu_qwleague` | | Open the screen. |
| `qwl_tab <page>` | | Switch page: `home play ladder shop profile clans clips tournaments settings setup` (scripting). |
| `qwl_profile [name [tab]]` | | A player's profile (yours without a name), optionally a tab of it (0-6). |
| `qwl_match <id>` | | A match report. |
| `qwl_mock_comments [0\|1]` | | A made-up thread on a match report's COMMENTS (replies three deep, a placeholder, votes, reactions, one of yours); what you do to it stays local (dev). |
| `qwl_frametime [0\|1]` | | The screen's fps and slowest frame of the last 2 s, top right (dev: sound crackling is frames over the sound buffer). |
| `qwl_clan <n>` | | The clan directory's n-th clan. |
| `qwl_tour <slug> [tab]` | | A tournament, optionally a tab of it (0-4). |
| `qwl_mock idle\|search\|found\|ready\|connecting\|lobby\|ingame [mode]` | | `qwl_mock` (every form below), `qwl_intro`, `qwl_abort`, `qwl_import_mock` and `qwl_update_mock` are the dev build's only (ezquake-hot): a released client doesn't register them. Force a queue state (scripting; the lobby held till the next; `ingame`: in the match, PLAY showing it, its series made up, in your team's voice as `qwl_mock voice`; its words `warmup`, `ready`, `countdown`, `paused`, `timeout`, `custom` set the room's controls' game). |
| `qwl_mock paused [off]` | | Matchmaking paused, made up (dev), till `qwl_mock paused off`: PAUSED in gold under PLAY on every page and, on PLAY, the queues locked with a pause, MATCHMAKING IS PAUSED over them and why along the foot, as when an admin pauses it (the queue stats' `matchmaking_enabled`; an admin's own client says ADMIN BYPASS and still searches). |
| `qwl_mock voice [0\|1\|2\|3\|4]` | | Your team's voice made up, no relay (dev): off, in (one talking, one muted, one deafened), in with a teammate's volume panel up, left (JOIN VOICE), joining (held). Its bar's buttons act on it. |
| `qwl_mock score\|victory\|defeat\|forfeit [mode] [clan [black]] [rankup] [quick]` | | What follows a map, made up: mid-series (board, series score, SWITCHING MAP, the next map presented; typed out of a game, one loaded under it first), or the series over — VICTORY / DEFEAT, then its summary held till NEXT (a click, ENTER, SPACE: on to the progression and feats, held in turn: REQUEUE, MATCH REPORT, ESC), REQUEUE (searching again) or ESC (the menu); a real series' end once its game's been left — won, lost, or won by forfeit. `rankup` (victory): its Elo crossing Master's line, the promotion on the summary. `quick`: a Quick Play game (one map, no rating: the summary's middle QUICK PLAY and what that means, no emblem, Elo or tier bar). `clan`: the sides two clans in made-up kits of two colours each (`black`: the other clan all in QW's black). |
| `qwl_mock end [match] [defeat]` | | The series' end's run (as a real match's) on a past match of ours (1222 else: dev's, its play of the game final; a match the API hasn't: a made-up result, no play of the game), in a game (a local one on dm4 when there's none): a couple of seconds of play, then VICTORY / DEFEAT over the game on a plain dark (TAB the match's board over it), the game going on under it slowed — top speed cut (`QWL_Host_LocalSpeed`; gravity left: cut alone it makes a jump higher, not slower), the mouse turning slower (`QWL_Host_SlowMouse`) — as a real series' end is for the players on this client: KTX's epilogue (`k_qwl_epilogue`, niQQe/ktx `feat/qwl-epilogue`) keeps them playing a few seconds at that top speed before the intermission, its frags not counted, cued by serverinfo `qwl_epilogue`; those on any other client get KTX's intermission at once, as ever, the players hidden from them (and while any wait there, no one fires) — then its final board over the map flown over, its session's play of the game (its demo fetched from the API), the summary. The result is the match's report's (`defeat`: yours the side that lost). |
| `qwl_mock potg [match] [defeat] [lineup]` | | ...straight to its board (over the map's shot, off a server), with `lineup` both sides lined up as PLAY's hero after it, then its play of the game and the summary. ESC / a click moves on from the board and the line-up. |
| `qwl_mock progress [mode] [defeat] [0-3]` | | The progression on its own, made up (its summary seen): the mastery families climbing — three of them over a tier (MATCHES to epic, FRAGS to legendary, the lightning gun to mythic) — and 0-3 achievements unlocked (2 else). |
| `qwl_mock calledoff\|penalty\|notice [mode]` | | A match called off, told, made up: in its game (the verdict), your doing with a cooldown (the verdict and its penalty), or before it started at no cost to you (the notice over the queue box). |
| `qwl_mock capoffer` | | A search with a raise of your max ping offered in it, made up: its buttons only close it. `qwl_mock idle` ends the search. |
| `qwl_mock overlap` | | An official game of yours 40 minutes off, made up: a queue pressed asks about it first, and `qwl_mock found` after shows the ready check's line. `qwl_mock idle` ends it. |
| `qwl_mock intro [map] [mode] [shots] [hold]` | | The VS intro on its own, the queue as it was (`qwl_intro` its shortcut). Typed in a game: over it, then back to the game, as a real match's way in. `hold`: it stays up once it's all in, till ESC / SPACE / ENTER / a click lets it play out. `map`: a further map of a series presented instead (the map flown over, its name in the middle, the announcer), as it follows SWITCHING MAP. |
| `qwl_news [0\|1]` | | HOME's patch notes up / down (alone: toggles). |
| `qwl_mock_loading [0\|1\|2\|3]` | | Dev: every fetch shown on its way (1), failed (2) or with the server unreachable (3), whatever page is up; 0 off (alone: off / on its way). |
| `qwl_debug` | | Print the dimensions the layout is derived from. |
| `qwl_ui_scale` | `0.78` | UI size; smaller values shrink everything and open the layout up. |
| `qwl_ambience` | `1` | The screen's ambience, 0 (off) to 1, and the vote's bed in its place while the lobby's vote is up (`qwl/vote_bed.wav`, faded out from VOTE CLOSED to the reveal); never louder than at game `volume` 0.15 (a fresh install's 0.7 made it blare). The options menu's Sound & Volume: Menu Ambience. |
| `qwl_reload` | | Re-read `gfx/qwl` pictures after a re-bake. |
| `qwl_cfg_load <file>` | | Load a config in `configs/` (`cfg_load`), then `vid_restart` once its lines have run, so the picture's settings take (what LOAD does). |
| `qwl_promo_time` / `qwl_page_time` | `-1` | Dev: freeze the home carousel / page transition at N seconds in (for screenshots). |
| `qwl_tier_preview` | | Show another tier (`diamond`, `master`, `grandmaster`, `challenger`, ...) — for checking the aura. Empty = the account's own. |
| `qwl_login <email> <password>` | | Sign in (console twin of the card on PLAY). Dev build only (the console's history file would keep the password). |
| `qwl_oauth google\|discord` | | Sign in through the browser. |
| `qwl_logout` | | Revoke the session and forget it. |
| `qwl_whoami` | | Print who is signed in and against which host. |

Keys on the screen: `ENTER`/`SPACE` find match / ready, `1 2 3` pick mode,
arrows move, `TAB` next page, `BACKSPACE` cancel queue (in a game none of these
ends a search, only its button), `ESC` back: to HOME,
there to the game you're in, else it asks whether to quit. `` ` `` / `~` console,
and any key bound to `toggleconsole` that the page, an open panel or a text field
doesn't take (signed out, only `` ` `` / `~`, or one of `F2` to `F12`).
Mouse works everywhere.

## Signing in

Signed out, the whole screen is the sign-in (`qwl_signin.c`): the logo
over a form standing on the ground, Google, Discord, or email + password; the
splash glides its logo into place when it opens on it. `qwl_mock signin
[intro|error|browser|busy|reconnect]` shows it signed in, nothing sent. The session is the website's (`qwl_session` + `qwl_csrf`
cookies) and is kept in `<basedir>/qwleague_session.bin`, so the client stays
signed in between runs: on Windows sealed with DPAPI (`CryptProtectData`), so
only the Windows user who saved it, on that PC, can open it, and a copy of
the game folder carries nothing usable (an earlier build's
`qwleague_session.json`, in the clear, is sealed and deleted on the next
start); elsewhere `qwleague_session.json`, owner-only (0600). It stays
beside the game, one per install, so a dev client and the live one keep
their own. The launcher can also hand a session over in the
environment (`QWL_API`, `QWL_SESSION`, `QWL_CSRF`), which wins over the file.
`QWL_API` picks the host (default `https://dev.qwleague.com` till the launch, then
`https://qwleague.com`: a release to prod refuses dev's; `http://localhost:5173`
for `./run-local.sh`). Google / Discord need the backend's loopback hand-off
(`services/client_auth.py`: the loopback with a state and PKCE, which the
client's `OAuth_Job` sends and checks) deployed on that host.

A saved session the server couldn't check isn't dropped. When `/api/me` gets
no answer, or the server's fault (5xx, 408, 429), the state is `QWL_ME_FAILED`
with `retrying` set. The sign-in says RECONNECTING, why, and offers TRY NOW and
SIGN OUT, while `QWL_API_Me` asks again at the retry pace. Any other refusal
(a 403) isn't retried, and a 401 signs out. An answer for a session that
changed meanwhile (a sign-in or sign-out) is dropped.

## Running it

The client needs `id1/pak0.pak` (shareware is enough), plus its own art in
`qwleague/` (*Our art*): the pk3s `tools/qwl_pack.py` makes from
`dist/qwleague/qwleague/`. Both packages ship the shareware `pak0.pak` with
id's licence beside it (`id1/`, from `dist/quake/id1`, not in the repo), so a
fresh install starts with no Quake of the player's. Beside them,
`ezquake-effects.pk3` (`misc/effects`): the four images ezQuake's particle
effects need, all or none, under any of the player's own; and
`ezquake-charsets.pk3` (`misc/charsets`): povo5 and moondid2, the charsets
ezQuake's own `base.pk3` brings, likewise under the player's own. The maps the shareware
hasn't got (dm2, dm3, dm4, dm6) come in with IMPORT, in their `pak1.pak` or,
as most QuakeWorld installs keep them, loose in `qw/maps`. The Windows package is
a folder of its own: unzipped anywhere, it's the game folder.

What it ships stays where it's installed, read-only (an AppImage is sealed,
a signed `.app` can't be written to): the exe, `qwleague/`, and the Quake we
ship in `id1/`, searched under the player's own. What's the player's goes in
their game folder (`qwl_install.c`): `-basedir` when given, else the exe's
folder on Windows (a per-user, writable install), `$XDG_DATA_HOME/qwleague`
(`~/.local/share/qwleague`) on Linux and BSD, `~/Library/Application
Support/QWLeague` on macOS, made if missing. The client's home is
`<game folder>/home`, never the old ezQuake's (`Documents\ezQuake`,
`~/.ezquake`): ezQuake reads its config from the home at start, so the two
would share one.

On Linux the client ships as an AppImage (`tools/package-linux.sh`): the
client in `usr/bin`, our art beside it in `usr/bin/qwleague`, the libraries
it links in `usr/lib` (not GL's: the system's driver), the C++ runtime in
`usr/lib-cxx`, used only where the client can't run with the system's (the GL
driver shares it, and may need a newer one than ours), and glibc's own in
`usr/lib-override` for a system older than the build's (`AppRun` tries the
system's first, `usr/bin/glibc-test`; started through that loader, the
client looks for its art beside it: a link there). `AppRun` keeps a
QWLeague entry in the desktop's menu pointing at the AppImage wherever it's
moved (`QWL_NO_DESKTOP=1`: not), and a `qw://` handler registered from
inside it (`register_qwurl_protocol` writes the mount's path) pointed back
at the AppImage. Build it on the oldest distro it should run on as it is
(CI: Debian stable); our art isn't in the repo, so CI's has none, but it
carries the shareware `pak0.pak` (the pinned one, from the bucket): without
it the client can't start, so never reaches the fetch of the art. The release
puts it at a fixed link, as the installer's:
`dl.qwleague.com/setup/[dev/]QWLeague-x86_64.AppImage` (`qwl_release.py --setup`).

## Updates

An install updates itself (`qwl_update.c`); the API's side and publishing
are the qwleague repo's `docs/client-release.md`. A release is a list of
files (path, sha256, size) the API keeps per platform, the files
themselves in the client-files bucket as `files/<sha256>`, immutable.
`tools/qwl_release.py <package> --platform win64|linux-x86_64` uploads what
the bucket hasn't got, publishes the list, and writes the package's
`qwleague_install.json`: the release it is. Only a game folder with that
index updates; a dev folder has none, and a dev build (`QWL_HOT`), a shot
pass and `qwl_update 0` never ask. The first two look which release is the
newest instead, and toast when it's of another commit than theirs: at start,
at each release, and on coming into a lobby or a match (`Nt_WatchBuild`).

**Releasing is CI's,** as on the web: a push to `dev` publishes to the dev
API, a merge of `dev` into `master` to prod (`client.yml`'s release job,
once every build and test of that run passed; prod while the repository
variable `QWL_RELEASE_PROD` is `on`). It takes the exe and the AppImage that
run built and what's pinned in `release/pinned.json` (the art, the
shareware `pak0.pak`); the version is the day
and the commit (`2026.12.01-ab12cd34`). Each branch's GitHub environment
(`dev`, `production`) holds its API, its release secret and the bucket's
key, and runs only from its own branch: no other branch and no pull request
can read them. Art or sounds changed? Bake them (`tools/qwl_dev.sh assets`,
`tools/qwl_dev.sh sounds`: the package refuses a stale bake or sounds not
built into `dist/`), `tools/package-win.sh`, then
`tools/qwl_release.py dist/qwleague-client-win64 --pin release/pinned.json
--env-file ~/.config/qwleague/release.env` and commit `release/pinned.json`
and `release/pinned.from`: the next push releases it. `release/pinned.from`
is what that pin was made from (the art and sound sources in the repo);
`qwl_check` fails a change to them that isn't pinned since, so new art or a
new sound can't reach `dev` without reaching players.

**Signing.** Windows shows who a signed program is from, and trust in the
signer carries to the next version; an unsigned one starts over with each
build, and Windows 11's Smart App Control may block it. A new signature
doesn't end SmartScreen's warning at once: that takes downloads. The
certificate is Certum's (bought through My-SSL), its key in their cloud, so
signing is by hand, not CI's: log in to SimplySign Desktop on Windows, then
from WSL, after `tools/package-win.sh` (it strips the exe, which breaks a
signature) and `tools/setup/build.sh`:

    tools/qwl_sign.py --name "<the certificate's name>" \
        dist/qwleague-client-win64/ezquake-qwleague.exe dist/QWLeague-Setup.exe

then `tools/qwl_release.py` as ever, with `--signed` for the client: it
refuses an exe that isn't signed. Sign the installer only when it changed:
each signing makes a new file, and `--setup` doesn't put the same program
twice. CI's installer and exe aren't signed. Its installer never replaces a
signed one: the signed one stays, and the run warns when CI's is newer. Its
exe does go out unsigned, so with `QWL_RELEASE_PROD` on, prod's client is
unsigned from the first such release on.

**The source, the GPL's offer.** The client is ezQuake's, so GPL v2: each
release's job first puts the source it's built from in the bucket,
`source/<commit's 9 hex digits>.tar.gz` (`git archive` of the commit: the
code and its build, with the `src/qwprot` submodule's `protocol.h` and the
submodules' commits (`SUBMODULES.txt`); not the big art, the models in
`assets/qwleague/progs` and the art and sound sources in `tools/art` and
`tools/sounds`, which isn't the program's source and ships as it is;
`qwl_release.py --keep`), where a release's client (`QWL_Update_About`)
and the Windows package's README name it. Every package carries `LICENSE.txt`,
and `ezquake/fragfile.dat` (`misc/fragfile`'s: ezQuake's frag messages, without
which no frag is read: no own-frags announcer, tracker frags or weapon counts).
Beside it, the LGPL's: the sources of the libraries the builds bundle, once
per their versions (`source/libs-win64-<key>.tar`, vcpkg's ports fetched
without building; `source/libs-linux-x86_64-<key>.tar`, the Debian source
packages of what the AppImage carries, `tools/linux/lib-sources.sh`), named
by `LIBRARIES.txt` in ours. And the programs unstripped,
`symbols/<commit>/ezquake-qwleague.exe` and `...-linux-x86_64` (the shipped
ones are stripped; Release builds with `-g1`, line tables): a crash's
address is named against them, down to its line
(`addr2line -fe <program> <address>`; Windows reports an offset into the
module: add its `ImageBase`, from `objdump -p`).

**Every release is required.** The install's version goes with every
request to the API (`X-QWL-Client: <platform>/<version>`); the API refuses
an old one any change (426: the queue, a match, anything but a read), so an
old client never reaches a match. A 426, or the `client_release` event the
API sends every signed-in client when a release is published (publishing
also clears the waiting queue; it's refused while a match is under way),
starts the update (`QWL_Update_Required`, `QWL_Update_Frame`; the event only
for this platform's release, put off up to 10 s at random so not every
client asks at once: `QWL_Update_Released`); so does the check at start,
before anyone's signed in. A release follows the API's rules for its files
(`QWLU_PathOk`: no name the client stages with or Windows can't hold; 2 GB
a file at most).

The update: a job fetches the newest release's list and each file that
changed since the install's index, hashed as it comes and refused unless
it's the list's hash (a stolen bucket key can't reach a player), staged as
`<file>.new`, the new index staged last (an update cut short never half
applies; what it staged is removed). At start it's fetched there and then,
the screen showing each step over everything once the splash has played
(`Update_Draw`, in `qwl_splash.c`: found, downloading, installing, each a
second at least; its keys and clicks its own), then UPDATE READY with
RESTART NOW, pressed by itself after 5 s. Found later on (a 426, the
event), nothing is fetched yet: the client locks behind a dialog (UPDATE
REQUIRED, `Update_DrawLock`; nothing under it takes a key or click) till the
player presses UPDATE AND RESTART (`QWL_Update_Go`), then the same steps
and RESTARTING. Neither comes up over a game, a replay or a match under way
(a ready check, a lobby: it waits till they're over). The restart has the
client quit (`QWL_Update_Restart`, its config saved) and start itself again
(an `atexit` handler, after Windows' one-client lock is let go), and that
start puts the staged files in place before
anything's mounted (`QWL_Update_Apply`, from `fs.c`; a file the old one
still holds is tried again a moment), removing the files the old release
had and the new one hasn't. A failed update says why and tries again
after 30 s. `qwl_update_mock 1-5` makes it up (dev: 1-3 at start, 4-5 the lock).

The running program: Windows can't overwrite the running exe but can
rename it, so a new exe is swapped in once all the files are in (the old
as `.old`, removed the next start on Windows, replaced by the next swap
elsewhere), and swapped back when the update's index can't be staged. On
Linux the release carries `QWLeague.AppImage`, an AppImage without the art,
swapped in for the one the player runs (`$APPIMAGE`), the shareware `pak0.pak` in it; the art is in the release too, fetched into the
game folder (`~/.local/share/qwleague`), whose art `qwl_pack.c` reads once
it holds the index. `AppRun` sets `QWL_UPDATE_BOOTSTRAP`: a first start
(no index yet) fetches all of it but what's there already as the release
has it (hashed: the AppImage that's running is, when it's that release's).
An AppImage in a folder the player can't write to is never swapped: a new
one goes into the game folder (`AppImageHome`), the restart starts that one,
and every start of the old one hands over to it (`HandOver`, at
`QWL_Update_Apply`).

## Building

Linux, dynamic:

```sh
mkdir build-linux && cd build-linux
cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_LTO=OFF && ninja
```

Windows, cross-compiled from Linux with the repo's vcpkg preset (static, no
DLLs). Needs the mingw-w64 toolchain and NASM (`sudo apt-get install nasm`:
dav1d's x64 decoding is written in it):

```sh
cmake --preset mingw64-x64-cross
cmake --build --preset mingw64-x64-cross-release
```

Regenerate fonts and art (the TTFs are not in the repo; Google Fonts has both):

```sh
python3 tools/qwl_charset.py IBMPlexSans-Medium.ttf SairaCondensed-ExtraBold.ttf run/qwleague
python3 tools/qwl_assets.py ../qwleague/frontend/static run/qwleague
```

The engine's 2D API has no clipping, gradients or tinting, so anything rounded
or faded is baked into a PNG: `rr-*.png` / `rim-*.png` are 96px rounded
squares drawn as nine-slices, cards carry their own corners and fade.

## Screenshots

`qwl_autoshot 1` walks the `autoshots[]` table in `qwl_screen.c` (every
page and sub-page), waiting on each until the API, the picture decoder and
the animated covers are settled (covers hold their first frame in this
mode), writes one PNG per screen and quits; `tools/qwl_dev.sh shot`
collects them.

The screens are checked like the code (`tools/qwl_shotcheck.py`):

- `tools/qwl_dev.sh approve` takes two passes; the first becomes the
  approved look (`QWL_APPROVED`, default `<game folder>/qwl-shots-approved`,
  outside the repo: it's tens of megabytes), and what differs between the
  two (embers, effects, live models) is masked out of every later check.
- `tools/qwl_dev.sh shotcheck` takes a pass and fails a screen on which more
  than 0.25% of the unmasked pixels changed, writing the new shot with the
  change in magenta to `$QWL_SHOTS/diff/`. Look at the diffs; if the change
  is meant, approve again. `QWL_SHOT_ONLY` narrows both. On WSLg the GL read-back only works with
`LIBGL_ALWAYS_SOFTWARE=1`.

## Next

Matchmaking: the map's stats beyond frags (the board's other columns) and
the match's rating change from the API; a pushed stream (SSE) over the polling, which the
snapshot would take unchanged; premade-team queues on the server; the
profile's stats split by game type (the web's).
