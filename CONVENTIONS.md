# QWLeague client — code conventions

The bar for everything under `src/qwleague/`: code a senior C developer
would sign off on for production. Every rule here is either enforced by
`tools/qwl_dev.sh check` or was broken at least once and caught only in
review. The aim is that a change meets the bar as it's written, not after a
review pass finds what slipped.

How the client is put together (the layers, the folders, the page
interface, loading, live reload): [QWLEAGUE.md](QWLEAGUE.md). This file is
the rules. When they disagree, fix whichever is wrong in the same change.

Contents: [Scope](#scope) · [Files and headers](#files-and-headers) ·
[Names](#names) · [The C we write](#the-c-we-write) · [Memory](#memory) ·
[Untrusted input](#untrusted-input) · [Threads](#threads) ·
[Failure](#failure) · [Functions](#functions) · [Comments](#comments) ·
[Dead code](#dead-code) · [The UI](#the-ui) · [The API client](#the-api-client) ·
[Builds and checks](#builds-and-checks) · [Before a commit](#before-a-commit)

---

## Scope

- **Ours is `src/qwleague/`.** Everything else in `src/` is upstream
  ezQuake. Change it only as a one-line hook, marked `QWLeague` where it
  sits, and list the hook in QWLEAGUE.md's *What is in the fork*. Never
  reformat, rename or "tidy" upstream code.
- **Upstream reaches us through our headers only**: `qwl_screen.h`,
  `qwl_host.h`, `qwl_api.h`, `qwl_voice.h`. Don't add a fifth without a
  reason written down in QWLEAGUE.md.
- **`CMakeLists.txt` and `tools/` are ours** where they name our files.
  Touching `CMakeLists.txt` makes the next configure rebuild every vcpkg
  port (~25 min). Batch source-list changes.

## Files and headers

- **A file is one unit, or one part of a unit.** Name it
  `qwl_<unit>[_<part>].c`. When a file mixes concerns, split it by concern,
  not by size. Most of ours run 200-900 lines. Past ~1000, look for a seam:
  a parser beside a renderer, or a page's modal beside the page.
- **Every file opens with a comment saying what it is.** For a split unit,
  say where its siblings are. Generated files say so in their first line and
  are written only by their tool (`tools/qwl_*.py`, `*.mjs`). Fix the tool,
  never the output.
- **One public header per unit; one private header for what its files
  share** (`*_internal.h`, or a page's own `qwl_page_<name>.h`). Nothing
  else crosses files.
- **`static` by default.** A function or variable goes in a header only
  when another file uses it. The check warns on a header export only its
  own file uses.
- **Headers.** Every header has an include guard and includes what it uses.
  A header defines no data. A big table is `extern const` in the header and
  defined once in a `.c` (see `generated/qwl_catalog.c`). Two generated
  headers still break this: `qwl_font.h` (reaches every page through
  `qwl_menu.h`) and `qwl_anims.h`. Move them to the catalog's pattern
  when their generators next change.
- **Bare includes**: `#include "qwl_ui.h"`, never a path. The folders are on
  the include path (`QWL_INCLUDE_DIRS`).
- **No block-scope `extern`s or prototypes.** Include the header that
  declares it. When upstream has no such header, write one file-scope
  `extern` in the one file that needs it, with a comment saying why. A
  shared one goes in `qwl_host.h`.
- **The UI DLL reaches the engine only through functions the exe exports.**
  Never through an engine global. Add a `QWL_Host_*` accessor instead (see
  `QWL_Host_ShowScores`, `QWL_Host_PlayerGamma`).

## Names

- **Public calls carry the unit's prefix**: `UI_`, `QWL_API_`,
  `QWL_Model3D_`, `QWL_Host_`, `Match_`, a page's `<Page>_`. What a unit's
  files share among themselves is prefixed so it can't collide in the exe's
  single namespace: `QWLA_` / `qwla_` (API), `QWLUI_` / `qwlui_`
  (framework), `QWLV_` (voice), `Prof<Tab>_` (profile).
- **No unprefixed globals.** A non-static variable named `tab`, `buf` or
  `page_t0` collides with upstream and reads as a local.
- **A `static` name never wears a shared prefix.** `QWLA_X` says "shared
  across the API"; a file-local helper is plain `X`.
- **Macros and enum values are `UPPER_CASE`; types end in `_t`.** A colour
  token is `COL_*` (a `color_t`) or `QWL_HEX_*` (a hex). A page's click ids
  are `HIT_*`, numbered from its own `QWL_HITS_*` base in `qwl_menu.h`.
- **Name what a thing is, not what it does to the screen.** `Draw_*` draws,
  `*_Click` handles a click, `*_Persist` persists. A predicate reads as a
  question (`Match_Session()`, `Queue_OnServer()`).

## The C we write

- **C89-style blocks:** declarations at the top of a block (the build warns
  `-Wdeclaration-after-statement`). `//` comments, `<stdint.h>` and
  `snprintf` are fine.
- **`qbool`, never `qboolean`.** `const` wherever it's true:
  `const char *const` for a table of strings, and `const T *` for anything
  only read.
- **`min` / `max` / `bound` are macros**: they evaluate their arguments
  twice. Never pass them a call that draws, allocates, advances a ring
  buffer or measures text. Store the value first.

  ```c
  float tw = UI_TextWidth(t, name);   // not min(UI_TextWidth(t, name), w)
  w = min(tw, w);
  ```
- **Sizes and counts.** Use `size_t` for sizes and `int` for counts the code
  bounds itself. Any size computed from file or network data is done in
  64-bit and capped before it is allocated or looped over.
- **No assumptions about layout**: not `color_t`'s byte order, not struct
  padding, not alignment. Read file data with `memcpy` (never
  `*(int *)p`), and copy fixed-width file strings bounded (`strnlen` /
  `%.*s`), since they may have no NUL.
- **Compile-time checks** for invariants between tables, enums and limits.
  The codebase's idiom:

  ```c
  typedef char clip_hits_fit[HIT_CLIPS_END <= QWL_HITS_CLIPS + 1000 ? 1 : -1];
  ```
- **Strings:** `strlcpy`, `strlcat`, `snprintf`. Never `strcpy`, `strcat`,
  `sprintf` or `gets` (the check fails on them). A truncation that would
  change meaning (a path, a URL, a command) is refused, not silently cut.

## Memory

- **Fixed tables first.** Most of the client allocates nothing per frame,
  and there are about 40 heap allocations in 44k lines. Keep it that way.
- **Every fixed table is bounded, and says when it's full.** It calls
  `QWL_TableFull("what (ITS_LIMIT)", size)` (one console line, once; safe
  from any thread) instead of things quietly not appearing.

  ```c
  if (n >= EMIT_MAX) { QWL_TableFull("effect emitters (EMIT_MAX)", EMIT_MAX); return; }
  ```
- **Every allocation has one owner that frees it on every path**, error
  paths included. Job arguments belong to the job: it frees them, and so
  does the submitter if the submit fails. `malloc` / `calloc` / `strdup`
  results are checked. The engine's `Q_malloc` / `Q_calloc` / `Q_realloc`
  / `Q_strdup` end the game on failure (`Sys_Error`), so they need no
  check.
- **Every SDL create is checked** (mutex, cond, thread). A failure is
  logged and degrades to something that still works, such as decoding on
  the main thread. Never a NULL handle that spins or deadlocks.
- **Never `p = realloc(p, n)` with the C library's `realloc`** (it leaks
  `p` on failure). Keep the old pointer until the new one is checked, or
  use `Q_realloc`.
- **Ring buffers** (`va()`, `UI_Upper()`, the `Fmt*` helpers) are for
  immediate use. Never store a pointer into one; copy into a field.
- **No per-frame copies of a whole snapshot.** API getters copy only when
  the snapshot's `gen` (or key) changed, so hold the caller's copy in a
  persistent `TRANSIENT` static and call the getter every frame. The
  account comes from `Me_Now()`, never `QWL_API_Me()` by value in draw
  code.
- **Secrets** (password, session, sign-in verifier) are wiped
  (`memset`) as soon as they've been used, including request bodies that
  carried them. Never persist one across a live reload.
- **Resources the DLL owns die with it.** Pictures and textures are freed in
  `Menu_QWLeague_Unload`. Anything new the UI side allocates for the
  session gets freed there too.

## Untrusted input

Everything from the server, a downloaded file, a demo or the filesystem is
untrusted.

- **Validate at the parser, once, before anything can index or size with
  it.** Clamp counts to the table. Map a team or side through `QWLA_JSide`
  (1, 2, else 0). Map an unknown enum string to "none". Code past the parser
  may then rely on it, and the parser says so in a comment.
- **Never build a console command, a path, a URL or a shell line from
  server data** without an allowlist of characters at the parser:
  - the qtv host `[A-Za-z0-9.-]`;
  - map names `[A-Za-z0-9_-]`;
  - a twitch handle `[A-Za-z0-9_]`.

  Name cached files from trusted data (`match-<id>.mvd`), never from a URL.
  Never call `system()` or open a shell. Use `execlp` / `ShellExecute` with
  the argument as one argument.
- **File formats:** check every offset and count against the file's length
  before reading (`QWLM_InFile`), and refuse a file that lies.
- **Show nothing made up.** While data isn't in, `Draw_Fetch`; when it
  failed, say so. No zeros standing in for "unknown", no placeholder
  tournaments, no "unranked" for "not loaded".

## Threads

- **No thread is made mid-session.** Work goes to the pools `QWL_Host_Init`
  starts: `QWLA_Submit` for a request, `QWL_Jobs_Run` for anything long
  (`qwl_pool.h`). Only the pool and the three loaders (picload, stream,
  model3d) call `SDL_CreateThread`, and the check fails anywhere else.
- **The main thread owns the engine.** Workers never call `va()` (use
  `QWLA_Va`), `Com_Printf`, `Cbuf_*` or `Cvar_*`, and never read `curtime`
  or any other main-thread global. Pass what they need in, and hand
  results back under a lock.
- **Shared state is read and written under its lock, every time**, reads
  included (`QWLM_State`, `QWL_Clip_Active`). Locks are created once, up
  front, on the main thread, never lazily inside `Lock()`.
- **No GPU work and no long copies while holding a lock the workers need.**
  Mark the slot busy (`SLOT_UPLOADING`), release the lock, do the work,
  take the lock again.
- **Work that outlives its asker checks it still matters.** A job stamps
  the generation it was made for (the cache slot's `edits`, the account's
  `qwla_session_gen`) and drops its answer when that has moved.

## Failure

- **Fail loudly, once.** A console line naming what failed and why, not a
  silent return. A table full: `QWL_TableFull`. A request: its error text
  through `QWL_API_FailText`, shown by `Draw_Fetch` with TRY AGAIN.
- **A stuck state is a bug.** Every wait has a cap and a way out:
  - joining a server tries 3 times, then says why;
  - an OAuth wait times out;
  - a loader with no worker still drains.
- **A failure never leaves a half-made thing behind.** A download goes to
  `.part` and is renamed only when complete. A file write goes to `.tmp`
  and is renamed over the old one.

## Functions

- **One job each, and short.** The median here is 7 lines and the 90th
  percentile 32. Past ~60 lines, look for the seam; past 100, have a
  reason. A long draw function splits into the parts it draws
  (`St_WinRate`, `St_Qwlr` ...).
- **No flag arguments that both ask and act** (`Nt_Go(n, go)`). Write a pure
  query, plus a separate action. A `qbool` parameter that switches what a
  function *is* means two functions.
- **Nothing builds strings, copies or measures what it won't use.**
- **One copy of every rule.** A helper needed a second time moves to its
  shared home *now*, never "later": `qwl_widgets.c`, `qwl_ui_components.c`,
  or the `screen/` file of its concern:
  - `qwl_anim.c`: easing, clocks
  - `qwl_fmt.c`: text from data
  - `qwl_tier.c`
  - `qwl_mapshot.c`: sides, scores, map shots, pressable names
  - `qwl_fetch.c`
  - `qwl_side.c`: side panels

  `qwl_menu_common.c` is only for what has no home. Copies drift: the old
  ones disagreed ("BEST OF 1", red/blue vs the clan kit) before they were
  merged.

## Comments

- **Terse, descriptive, in the codebase's voice**: say what a thing is, and
  why when that isn't obvious. The file header says what the file is. A
  comment beside a value says what it means (`// seconds the browser gets`).
- **A change updates every comment it makes wrong**, including headers,
  section titles and the docs. A stale comment is a bug.
- **No commented-out code, no `#if 0`, no `TODO`.** Track open work in the
  issue tracker, not the source.

## Dead code

- **Delete it**; don't silence an unused local with `(void)x`. If it's
  needed again, it's in git. `(void)p` is only for a parameter a callback's
  signature requires.
- **A redesign removes what it replaced, in the same commit.** That covers
  the old functions, their header lines, enum values, hit ids, console
  commands, assets in `tools/qwl_assets.py` and the words in comments. Grep
  for them.
- **Rapid tweak runs leave residue** (unused fields, dead parameters, id
  counts, comments about removed layers). Sweep for it at the end of a run.
- **Before deleting an export, grep all of `src/`**: upstream and other
  people's work in progress may call it. Before deleting art, remember that
  names built at run time are invisible to the check's art warning.

## The UI

- **Layers:**
  - `pages/`, `match/` and `screen/` use `ui/` and `engine/`;
  - `ui/` uses only `engine/`;
  - `engine/` uses neither (`qwl_hot.c` excepted).
- **The shell owns navigation.** A page never draws its own tabs. It
  declares them (`qwl_navtabs_t`) as `subnav` (a section's views) or
  `topnav` + `back` (a place stepped into). The core (`qwl_screen.c`) only
  routes: no page logic, click branches, key cases or commands in it.
- **Shared widgets before hand-rolling:**
  - **Boxes and pictures:** `UI_Box` (every box) vs `UI_Card` (a flat fill
    of its own colour), `UI_Pic`, `UI_Model`.
  - **Controls:** `UI_Button`, `UI_ChevronButton`, `UI_Chips`, `UI_Dropdown`,
    `UI_OnOff`, `UI_SliderTrack`, `UI_Tooltip`.
  - **Scrolling and motion:** `qwl_scroll_t` + `UI_ScrollThumb`,
    `qwl_glide_t`, `UI_GrowBegin`/`End` (everything pressable outside the
    nav grows under the pointer), `UI_HoverK`.
  - **Live status:** `UI_Pulse`/`UI_PulseK`, `UI_LivePulse`,
    `UI_ProgressSweep`.
  - **Players:** `UI_PlayerSlip`, `UI_MvpBadge`, `UI_LiveBadge`.
  - **Panels:** `Draw_Panel`, `Draw_Fetch`, `Draw_EmptyPanel`,
    `Draw_DayHeading`.
  - **A match's sides:** `SideLightOf`/`SideSwatchOf`/`SideKitOf`,
    `Draw_SeriesScore`, `FmtSeriesLen`.
  - **Map shots and names:** `Draw_MapShot` + `ShotBoard_Init` +
    `Draw_ShotBoard`, `qwl_names_t` (pressable names).
  - **Formatting and data:** `RankColor`, `RarityColor`, `LocalTm`,
    `DayKey`, `KdRatio`, `qwl_continents`, `Draw_Embers`, `Me_Now`.

  If one doesn't fit, extend it (backward-compatibly) rather than writing a
  local twin.
- **Colours are tokens.** Use `COL_*` / `QWL_HEX_*` from `qwl_ui.h` and the
  generated `qwl_theme.h`, or add a new named token in `qwl_ui.h`. Never a
  literal in UI code, and never a local `#define X_HEX 0x...` (the check
  fails on both). Rules over dark surfaces come in three weights:
  `COL_RULE_FAINT`, `COL_RULE`, `COL_RULE_STRONG`. `UI_Line` applies the
  overall alpha itself, so don't hand-carry it.
- **Layout constants, not magic numbers.** Use `PAGE_BOTTOM`, `FOOT_H`,
  `BAR_H`, `SUBNAV_BOTTOM`, `WP()` and a page's own named `XX_*` defines.
  New code sizes in `WP()`; don't convert old raw-unit code unless it's
  meant to change size (`WP(x)` is `0.855x`).
- **Time, three clocks, each for one thing:**
  - **`UI_Now()`** for entrances and anything that eases: `t0 = UI_Now()`,
    then `ViewClock(t0)`. A stalled frame can't jump it, so an entrance
    still plays in full. The check fails an entrance on `curtime`.
  - **`UI_AnimTime()`** for ambient loops (pulses, drifts, glints). The
    screenshot pass freezes it, so shots repeat.
  - **`curtime`** only for real waits on the engine's clock: a toast's
    life, a retry, an idle timeout, the frame's `dt`. Never for an
    animation.
  - Ease with the frame's real `dt`, never a constant.
- **Smooth by construction.** Nothing loads on the frame that draws it:
  pictures through `UI_Pic` & co, models through `UI_Model`, warmed from
  the page's `prefetch` hook (`UI_PreloadModel`).
- **Live-reload state.** Every file-scope variable in pages, screen and
  match is either `PERSIST`ed in its persist hook (where you are: a
  scroll, a selection, the open clan) or marked `TRANSIENT` (what drawing
  rebuilds: hit tables, caches, entrance clocks). UI state never hides in
  a function-local `static`; a function-local static is only for a cache
  the function alone rebuilds. Never persist a password.
- **Click ids.** A page numbers its regions from its own `QWL_HITS_*` base,
  derives each range's end from the named limit (`HIT_X0 + X_MAX - 1`,
  never `+47`), and asserts the whole range fits under the next base.
- **Scrolled lists** rely on the clip / `UI_HitBounds` for clickability,
  never `qwl_ui.inert` guards.

## The API client

- **Pages read snapshots; they never fetch.** Every read goes through a
  `QWL_API_*` getter backed by the keyed cache (`QWLA_CacheGet`). A new
  read is a `QWLA_CACHE` kind (`QWLA_CACHE_ME` if it belongs to the
  account), not a hand-rolled cache with its own static buffer.
- **A cached type starts with the cache's head** (`state`, `key`, `gen`).
  `QWLA_CACHE_KIND` checks this at compile time.
- **Local edits drop fetches in flight.** An optimistic change calls
  `QWLA_CacheEdited` and goes through `QWLA_Fire`, which holds the
  snapshot's refetch until the change is in.
- **Per-account state starts over when the account changes**
  (`QWLA_SessionChanged`). A late answer from the previous account is
  dropped.
- **Shared structs.** `qwl_api.h`'s structs are shared by the exe and the
  DLL. Change one and both are rebuilt together and the client restarted.
  Never hot-swap a DLL built against a changed layout.
- **Bodies are built with jansson** (`json_pack` / `json_dumps`), never by
  `snprintf` into JSON.

## Builds and checks

- **Zero warnings.** The exe (`ezquake`), the dev exe (`ezquake-hot`) and
  the DLL (`qwl_ui`) build without a warning in our code. Upstream's own
  warnings aren't ours to fix.
- **`tools/qwl_dev.sh check` before every commit**, at 0 failures. Fix the
  cause the rule names; never add to a rule's allowlist to get past it.
  It fails on:
  - stricter-warning compiles of every file of ours;
  - unbounded string calls;
  - header exports nothing calls;
  - colour literals (including `#define *HEX* 0x...`);
  - a stalling frame (an entrance on `curtime`, a sync load in UI code, a
    stray thread);
  - page state that's neither `PERSIST`ed nor `TRANSIENT`.

  It warns on a header export only its own file uses, and on baked art no
  string names.
- **What the check can't see is still the rule:** everything above about
  memory, untrusted input, threads, duplication, comments and dead code.
  Re-read the diff against this file before committing.
- **Tests.** Voice's audio and wire are tested on their own
  (`tools/voice/qwl_voice_test.c`); run them when voice changes. A parser or
  a cache that can be tested on its own should be.
- **On screen.** After a change to what's on screen, shot-check the page(s)
  changed (`QWL_SHOT_ONLY=<page> tools/qwl_dev.sh shotcheck`), and approve
  only what's meant.

## Before a commit

1. `tools/qwl_dev.sh check`: 0 failures. The full build is warning-free in
   our code.
2. Re-read the diff against this file, especially what the check can't
   see:
   - a new table that fills silently;
   - server data reaching an index, a path or a command;
   - a second copy of a helper;
   - a stale comment;
   - leftovers of what the change replaced.
3. Changed `qwl_api.h`'s structs? Rebuild exe + DLL together.
4. Docs: QWLEAGUE.md's file table and hooks, and this file, still true.
5. On the shared branch: fetch, rebase on `origin/qwleague-ui`, rebuild,
   check again, push. Never force-push.
