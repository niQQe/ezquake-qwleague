# QWLeague client — known debt

These break a rule in [c-standard.md](c-standard.md) and stay until they're next touched. Fix one when
you're in it and delete its line; never add to the list without a reason.
Counts are as of this file's last edit.

**Tooling**
- **What the tests can't reach yet.**
  - The thread sanitizer covers the API's cache, not the picture, stream
    and model loaders or voice's worker: those need the engine, and aren't
    split from it yet.
  - The voice wire's AES-GCM (Windows' bcrypt) is tested only against a
    live relay.
  - Nothing runs `gcc -fanalyzer`.
  - Parsers of outside data with no test or fuzz target: the match session
    (`MM_ParseSession`, `qwl_api_matchmaking.c`), the voice
    ticket (`qwl_api_voice.c`), the clip resolver's answer (`qwl_clip.c`),
    and the session and prefs files (`qwl_api.c`).
  - Local fuzzing isn't coverage-guided (no clang on our machines); CI's
    is.
- **No format checking** on `Com_Printf` and `va` (upstream's, declared
  without the printf attribute), so `-Werror=format` checks none of their
  calls.
- **The check's strict pass runs syntax-only on the Release mingw
  configuration,** so warnings that need optimisation don't fire, and the
  `QWL_HOT` and Linux branches aren't compiled by it.
- **Warnings off** in the build (`parentheses`, `misleading-indentation`,
  `format-truncation`, `strict-aliasing`) and in the check (`sign-compare`).
- **Hardening is partial.** There's no `-fstack-protector-strong` or
  `_FORTIFY_SOURCE`. ASLR / DEP come only from the linker's defaults (set
  today, but not explicit). No symbols are kept for crash triage.

**Structure and size**
- **Big headers:** `engine/api/qwl_api.h` (~1000 lines), `screen/qwl_menu.h`
  (~580) and `ui/qwl_ui.h` (~550) are past the header size; split each by
  area behind its one header.
- **Big files**, each to split with the next batch of `CMakeLists.txt`
  changes:
  - `pages/qwl_page_setup.c` (~1380 lines) holds the page, its PLAYER tab
    and CONFIGS. PLAYER (`Draw_Who` and what it calls, the cards' clicks and
    drags) is the seam: move it to `qwl_page_setup_player.c`.
  - `match/qwl_match_state.c` (~1030) holds the match's state and joining
    its server. The "its server" section (`Server_Join`, `Server_Forget`,
    `Server_JoinWhenDrawn` and their checks) is the seam: move it to
    `qwl_match_join.c`.
  - `pages/qwl_page_setup_controls.c` (~1050) holds CONTROLS' three tabs.
    SHOOTING (`Draw_Shoot` and what it calls: YOUR KEYS, the picked key, its
    weapons' grid; their clicks) is the seam: move it to
    `qwl_page_setup_shoot.c`.
- **Generated headers with data:** `qwl_font.h`, `qwl_anims.h`,
  `qwl_avatars.h` and `qwl_facets.h` define static tables. `qwl_font.h`
  reaches every page through `qwl_menu.h`. Move them to the catalog's
  `extern` + `.c` pattern.
- **Long functions:** 10 run over 100 lines. The longest are model drawing
  and parsing, the replay frame, the tournament INFORMATION tab, and two
  JSON parsers.
- **Nesting:** about 15 functions nest past three, the `Parse_*` functions
  in `qwl_api_games.c` among them.
- **Parameters:** 125 function definitions take more than five, most of
  them draw calls (`UI_Model` and `UI_Chips` take 11).
- **Long lines:** about 640 lines (`.c` and `.h`) run past 140 columns at
  tab width 4, mostly draw calls.
- **Undocumented functions:** about 215 functions of 15+ lines have no
  comment above their definition.
- **Layer violations between the match flow and the screen:**
  - the match views, and the helper `qwl_fetch.c`, call the shell's
    `Draw_Entering` / `Draw_Spinner` (`qwl_menu_shell.c`), which belong
    with the shared helpers;
  - the helper `qwl_menu_common.c` calls the match flow's
    `Match_DrawModeArt`, which belongs with the helpers;
  - `qwl_menu.h` declares the shell and the helpers together, so
    `qwl_match.h`'s include of it reaches both.
- **The model unit's style:**
  - the star on the type (`byte* p`), in `qwl_model3d.c` and
    `qwl_model3d_parse.c`;
  - static functions and variables in `qwl_model3d.c` wearing the shared
    `QWLM_` / `qwlm_` prefix.
- **Cuddled `} else`:** 16 lines across the voice files (`qwl_voice.c`,
  `qwl_voice_jitter.c`, `qwl_voice_mic.c`, `qwl_voice_worker.c`,
  `qwl_api_voice.c`, `qwl_page_settings_voicelab.c`).

**Upstream**
- **About 45 upstream files are changed,** some by more than a hook:
  - `r_texture_load.c`, `r_draw.c`, `glc_framebuffer.c`, `settings_page.c`,
    `glm_framebuffer.c`;
  - `gl_framebuffer.c`, `glm_draw.c`, `settings_page.h`, `r_draw.h`,
    `cl_parse.c`, `glm_misc.c`, `glc_misc.c` and `menu.h` carry no
    `QWLeague` marker;
  - `cl_parse.c` changes demo playback (it continues past missing models)
    without a line in QWLEAGUE.md.
- **No clean shutdown:** our worker pools aren't drained before
  `curl_global_cleanup`, which needs a hook in upstream `host.c`.
- **Engine globals the DLL reads beyond c-standard.md §3's list:**
  - `extern int menuwidth, menuheight` (`ui/qwl_ui.c`);
  - a block-scope `extern cvar_t scr_scaleMenu` (`qwl_screen.c`);
  - `keybindings` (the setup pages).

**Memory, threads, errors**
- **`Q_malloc` / `Q_calloc` on workers:**
  - `KCache_Job` (`qwl_api_cache.c`), `Buy_Job` and `Equip_Job` (API);
  - `Resolve_Job` (clips);
  - `DecodeFrame` (stream);
  - `QWLM_ReadFile`, a model's file buffer up to 1 GB (the parsers
    themselves use malloc).
- **Plain `memset` wipes** of secrets in `qwl_api.c` and `qwl_api_auth.c`.
- **Locks:**
  - curl's share locks (`share_locks`, `qwl_api_http.c`) aren't checked;
  - the API carries on unlocked when its mutex fails;
  - `Local_Channel` (`qwl_host.c`: the ambience, `QWL_Host_LocalSoundPlaying`)
    reads and writes the mixer's `channels` without its lock, which the audio
    thread holds while it mixes: `S_LockMixer` is `static` in `snd_main.c`,
    and taking it needs an upstream hook.
- **Single-flight static buffers** in the API's jobs: the auth jobs and the
  matchmaking beat, session and act jobs. They aren't each named against
  their busy flag.
- **Unchecked returns:**
  - `strdup` in `qwl_ui_draw.c`'s picture cache;
  - `send` in the OAuth loopback (no partial-send loop, no `MSG_NOSIGNAL`);
  - `localtime` in `qwl_config.c`.

  `WriteWhole` (`qwl_api.c`) fails silently.
- **Linux signals:** no `SIGPIPE` handling and no `CURLOPT_NOSIGNAL` on
  worker curl handles.
- **`select`** in `WaitReadable` (the OAuth loopback).
- **Child process:** `OpenURL` on POSIX forks from a worker and calls
  `execlp`, without close-on-exec descriptors.
- **Atomic replace:**
  - The session and prefs files are replaced without a flush or `fsync`,
    and on Windows with `MoveFileExA(REPLACE_EXISTING)` but no
    `WRITE_THROUGH`.
  - A finished clip download is moved into place with
    `remove(path); rename(tmp, path)` (`qwl_clip.c`), which isn't atomic.
- **`Q_calloc(bw * bh, 4)`** in `qwl_text.c` multiplies in `int`.
- **Sounds load on first play:** `UI_Sound` and `UI_SoundMap` call
  `S_PrecacheSound` as they play, not at start, so the first play of each
  can stall a frame. `UI_SoundPreload` loads one ahead; only the
  progression uses it yet.

**Input, text, numbers**
- **Integer narrowing:** `QWLA_JInt` narrows `json_int_t` to `int`
  unchecked, so 4294967297 reads as 1 and passes `QWLA_JSide`.
- **`QWLA_JNum`** narrows `double` to `float` without `isfinite` or a
  range check, and JSON times become `time_t` the same way.
- **`QWLA_CopyStr`** truncates UTF-8 by bytes and can cut a character
  (about 166 callers).
- **`atoi` / `sscanf` on outside data:**
  - KTX's `status` (`qwl_match_state.c`);
  - `teamplay` (`qwl_match_roster.c`);
  - entity strings (`qwl_host.c`);
  - saved voice volumes (`qwl_voice.c`).
- **Environment:** `QWL_SESSION` / `QWL_CSRF` stay in the environment after
  they're read.
- **The API host is accepted unvalidated** from `QWL_API` and from the
  session file's `base` (`qwl_api.c`).
- **The session file** lives in `<basedir>` beside the game, not under
  the user's profile, and isn't encrypted with DPAPI on Windows.
- **Session and CSRF values** from `QWL_SESSION` / `QWL_CSRF` and the
  session file (`qwl_api.c`) go into the `Cookie` / `X-CSRF-Token` headers
  (`qwl_api_http.c`) without the header allowlist, and an over-long one is
  cut by `strlcpy` rather than refused.
- **Console `atoi` / `atof` not yet audited:** about 45 calls on console
  arguments and cvars (the screen, notify, voice and the setup pages). It
  isn't checked that each result is clamped.
- **`streams.txt` parsing** (`qwl_stream.c`) opens the file in text mode
  and reads its lines with `sscanf`.
- **`strtok`** in `qwl_page_tourn.c`.
- **Calendar days** computed as `time(NULL) + i * 86400` in
  `qwl_page_schedule.c`.
- **Clip downloads' User-Agent** (`QWLeague-Client`, `qwl_clip.c`) carries
  no version. The API's does.
- **The session file** isn't created owner-only on POSIX.

**Style, headers, logging**
- **`WIN32_LEAN_AND_MEAN`** is defined nowhere, though `windows.h` is
  included by `qwl_hot.c`, `qwl_voice_net.c`, `qwl_api.c` and
  `qwl_api_auth.c`.
- **Include order:** `qwl_config.c`, `qwl_voice.c` and `qwl_voice_worker.c`
  put a system header before `quakedef.h`; `qwl_voice_net.c` and
  `qwl_sha256.c` (built without the engine for the tests: allowed) put
  system headers before their own.
- **`qwl_hot.c`:**
  - its `Log` is printf-like with no format attribute;
  - it casts a `size_t` to `unsigned long` for `%lu`;
  - it opens its log in text mode.
- **`PAGE_FMT`** (the OAuth loopback page, `qwl_api_auth.c`) is a format
  string held in a `const char *`, so `-Wformat` can't see it.
- **`curtime` driving motion:** a `sin(curtime)` in `qwl_match_state.c`
  and in the mocks, the replay controls' fade (`qwl_page_replay.c`), and
  the series' end's run (`qwl_match_after.c`: its clock runs on `curtime`,
  the UI's standing still while nothing of it draws).
- **Ring-buffer functions** (`FmtThousands`, `FmtDate`, `Fr_Mode`,
  `MrTeamLabel` and others) don't say "main thread" in their comments.
- **A problem line under the player's prefix:** "QWLeague: no API lock"
  (`qwl_api.c`).
- **`UI_Sound`** wears the framework's `UI_` prefix but lives in
  `screen/qwl_menu_common.c`.
