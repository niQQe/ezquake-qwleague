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
  - `gcc -fanalyzer` (the check's) reaches only the engine files the tests
    build natively; the rest need the engine.
  - Parsers of outside data with no test or fuzz target: the clip
    resolver's answers (`Resolve_Match` / `Resolve_Analysis`, `qwl_clip.c`),
    the session and prefs files (`qwl_api.c`), and KTX's `//qwl orb` line
    (`QWL_Orb_Tell`, `qwl_orb.c`): each needs splitting from its
    engine-tied unit to be tested.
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
- **`-Wdouble-promotion` isn't on:** about 200 places do float maths in
  double (a `0.5` without its `f`, `sin` for `sinf`; §8). Slower, not wrong:
  a sweep of its own before the check takes it.
- **Hardening is partial.** There's no `-fstack-protector-strong` or
  `_FORTIFY_SOURCE`. ASLR / DEP come only from the linker's defaults (set
  today, but not explicit). No symbols are kept for crash triage.

**Structure and size**
- **Big files**, each to split with the next batch of `CMakeLists.txt`
  changes:
  - `pages/qwl_page_setup.c` (~1380 lines) holds the page, its PLAYER tab
    and CONFIGS. PLAYER (`Draw_Who` and what it calls, the cards' clicks and
    drags) is the seam: move it to `qwl_page_setup_player.c`.
  - `match/qwl_match_state.c` (~1045) holds the match's state and joining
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
- **Long functions:** 5 run over 100 lines: model drawing
  (`QWL_Model3D_Draw`, ~165) and the `.mdl` parser (`ParseMDL`), SET UP
  YOUR QUAKE's looks columns (`Col_World`, `Col_Effects`) and its glyphs
  page (`Glyphs_Draw`).
- **Parameters:** 113 function definitions take more than five, most of
  them draw calls (`UI_Model` and `UI_Chips` take 11). The check fails on
  a new one; `qwl_check.py --all` lists them.
- **Long lines:** 532 lines (`.c` and `.h`) run past 140 columns at tab
  width 4, mostly draw calls. The check fails on a new one; `--all` lists
  them.
- **Undocumented functions:** about 215 functions of 15+ lines have no
  comment above their definition.
- **Layers:** the screen's core and shell call up into pages, 30 calls
  (`qwl_check.py --all` lists them; the check fails on a new one): the
  sign-in screen, the news reader, the clip modal and the replay, drawn and
  fed keys and clicks by `qwl_screen.c` by name (`Signin_*`, `News_*`,
  `Clips_*`, `Replay_*`, `Settings_Open` / `_Close`), and pages opened at a
  thing by name (`Profile_Open`, `MatchReport_Open`, `Tournament_Open`,
  from the friends list and notifications). Each wants to reach the page
  through `qwl_page_t` (hooks of its own for a screen-wide modal, an open
  with an argument) instead.

**Upstream**
- **About 45 upstream files are changed,** some by more than a hook:
  `r_texture_load.c`, `r_draw.c`, `glc_framebuffer.c`, `settings_page.c`,
  `glm_framebuffer.c`. Every change site carries a `QWLeague` marker.
- **No clean shutdown:** `host.c` calls `QWL_API_Shutdown`, which hangs up
  the event stream, but the request workers and the other pools aren't
  drained before `curl_global_cleanup`.

**Memory, threads, errors**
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

**Input, text, numbers**
- **`QWL_ParseInt` / `QWL_ParseFloats` and the file helpers**
  (`QWL_Host_FlushFile` / `QWL_Host_ReplaceFile`, `qwl_host.c`) have no tests
  of their own: the host unit needs the engine. They belong in a unit of
  their own, built for the tests, with the next batch of `CMakeLists.txt`
  changes.
- **`crypt32` is linked only by way of a library** (the session file's DPAPI
  calls, `qwl_api.c`): name it in `CMakeLists.txt`'s Windows libraries
  beside `bcrypt` with the next batch of its changes.

**Style, headers, logging**
- **Accepted: the series' end's run is timed on `curtime`**
  (`qwl_match_after.c`), not a UI clock (§20). It waits on the engine: the
  next map's server coming up, its demo playing, the screen held black till
  then, and must count on while nothing of it draws (`UI_Now` stands still
  then). Its motion is the waits', not an animation's.
