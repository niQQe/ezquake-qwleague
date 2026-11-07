# QWLeague client — CLAUDE.md

The QWLeague game client is an ezQuake fork. All of our own code is under
`src/qwleague/`; everything else in `src/` is upstream ezQuake. Its
backend is the qwleague repo (`~/qwleague` in WSL).

The bar for every change is **code a senior C developer would sign off on
for production**. This file is how to meet it while writing, not after a
review. The architecture (layers, folders, page interface, loading, live
reload, cvars and commands) is in [QWLEAGUE.md](QWLEAGUE.md).

Contents:
1. [Working in this repo](#1-working-in-this-repo)
2. [Structure: modules, files, headers](#2-structure-modules-files-headers)
3. [Size: files, functions, nesting](#3-size-files-functions-nesting)
4. [Names](#4-names)
5. [The C language: dialect, types, undefined behaviour](#5-the-c-language)
6. [Memory](#6-memory)
7. [Errors and failure](#7-errors-and-failure)
8. [Untrusted input and security](#8-untrusted-input-and-security)
9. [Threads](#9-threads)
10. [Clean code](#10-clean-code)
11. [Comments and documentation](#11-comments-and-documentation)
12. [Performance](#12-performance)
13. [Portability](#13-portability)
14. [The UI layer](#14-the-ui-layer)
15. [The API client](#15-the-api-client)
16. [Builds, checks, tests](#16-builds-checks-tests)
17. [Before a commit](#17-before-a-commit)
18. [Known debt](#18-known-debt)

---

## 1. Working in this repo

- **Ours vs upstream.** Change upstream ezQuake (anything in `src/` outside
  `src/qwleague/`) only as a one-line hook, marked `QWLeague` where it sits
  and listed in QWLEAGUE.md's *What is in the fork*. Never reformat, rename
  or tidy upstream code. If a fix needs more upstream than that, say so and
  ask.
- **UI changes:** `tools/qwl_dev.sh ui` rebuilds `qwl_ui.dll` in seconds,
  and the running dev client swaps it in. Rebuild the exe (`hot`, `build`)
  only when engine code changed (`engine/`, `qwl_api.h`'s structs). Do the
  full build (`ezquake`, `ezquake-hot`, `qwl_ui` through cmake) once before
  a commit.
- **Don't launch the client unprompted.** No `hot`, no full screenshot
  pass: a fullscreen pass takes over the keyboard and cursor. To see a
  change, shot-check only that page:
  `QWL_SHOT_ONLY=<page> tools/qwl_dev.sh shotcheck`.
- **`CMakeLists.txt`.** Touching it makes the next configure rebuild every
  vcpkg port (~25 min) and empties `vcpkg_installed` meanwhile, so compiles
  fail on missing SDL headers until it finishes. Batch source-list
  changes.
- **Commits.** Commit one step each, as `niQQe <nickewideving@gmail.com>`
  (the repo's config). When parts share files (`CMakeLists.txt`,
  `qwl_menu.h`, `qwl_ui.h`, `qwl_api.h`), one sectioned commit beats
  several that don't build. "Review and commit" means every uncommitted
  change in the tree, not just this session's.
- **Pushing.** The branch `qwleague-ui` is shared. `git fetch`, rebase on
  `origin/qwleague-ui`, rebuild, check, then push. Never force-push. Never
  push to `upstream` (QW-Group): the repo is private and standalone.
- **Never `git checkout -- <file>`** to undo an experiment in a file with
  other uncommitted work: it wipes that too. Undo by hand.

## 2. Structure: modules, files, headers

C has no modules, classes or namespaces, so structure comes from
discipline: a **unit** is a header (its interface) plus one or more `.c`
files (its implementation), and everything not in the header is
`static`.

- **One unit, one job.** A unit owns one concern: the picture loader, the
  API client, the ladder page. If you can't say what a file is in one
  sentence, it's two files.
- **Layers, one way.** `pages/`, `match/` and `screen/` use `ui/` and
  `engine/`; `ui/` uses only `engine/`; `engine/` uses neither (`qwl_hot.c`
  excepted). No cycles: two files that call each other in both directions
  are one unit or a missing third one. Data flows one way: the API
  fetches, the state decides, the views draw.
- **Interface and insides.** A unit has one public header and, when it spans
  several files, one private header for what they share: `*_internal.h`, or
  a page's own `qwl_page_<name>.h`. Nothing else crosses files.
- **`static` by default.** A function or variable goes in a header only
  when another file uses it. A type only one file uses is defined in that
  file. A struct whose fields only its unit touches is opaque (a forward
  declaration in the header, the definition in the `.c`).
- **Headers are self-contained and minimal.**
  - Every header has an include guard and compiles on its own: it includes
    what it uses.
  - Include only what's needed; prefer a forward declaration
    (`typedef struct foo_s foo_t;`) to including a big header for one
    pointer type.
  - A header declares; it doesn't define. No function bodies except `static
    inline` one-liners. No data: a table is `extern const` in the header and
    defined once in a `.c` (see `generated/qwl_catalog.c`).
- **Includes.** Bare names (`#include "qwl_ui.h"`, never a path; the folders
  are on `QWL_INCLUDE_DIRS`). Order: the engine's headers, then ours, then
  system and library headers, each group as the file already has it.
- **No block-scope `extern`s or prototypes.** Include the header that
  declares it. When upstream has none, write one file-scope `extern` in the
  one file that needs it, with a comment saying why. A shared one goes in
  `qwl_host.h`.
- **The UI DLL reaches the engine only through functions the exe exports**,
  never through an engine global. Add a `QWL_Host_*` accessor
  (`QWL_Host_ShowScores`, `QWL_Host_PlayerGamma`).
- **Upstream reaches us only through our headers**: `qwl_screen.h`,
  `qwl_host.h`, `qwl_api.h`, `qwl_voice.h`.
- **Every file opens with a comment saying what it is.** For a split unit,
  it also says where the siblings are.
- **Generated files** say so in their first line and are written only by
  their tool (`tools/qwl_*.py`, `*.mjs`). Fix the tool, never the output.
- **New files.** A new source file goes in `QWL_UI_SOURCES` (screen, match,
  pages, ui) or the engine list in `CMakeLists.txt`. A new page or unit
  gets its row in QWLEAGUE.md's file table.

## 3. Size: files, functions, nesting

C has no hard rule on size. What it has is **cohesion**: a file is as big
as one concern needs, and a function does one thing at one level of
detail. The numbers below are where to look for a seam, not where to cut.

- **Files:** most of ours run 200–900 lines.
  - **Past ~1000 lines, split** along the seam that's already there: a
    parser beside a renderer, a page's modal beside the page, a state
    machine beside its mock. Split into a unit with a private header, as
    the profile, match report and play pages are.
  - **Never split by line count alone.** Two halves that call each other
    everywhere are worse than one long file.
  - **A grab-bag file** ("common", "utils", "misc") grows without limit.
    Give each helper the home of its concern instead (`qwl_fmt.c`,
    `qwl_anim.c`, `qwl_mapshot.c` ...).
- **Headers: past ~400 lines, split by area.** One header for a whole
  subsystem's types makes every change rebuild everything.
- **Functions:** the median here is 7 lines and the 90th percentile 32.
  - Past ~50 lines, look for the parts; past 100, have a reason. A long
    draw function splits into the pieces it draws (`St_WinRate`,
    `St_Qwlr` ...); a parser into the objects it parses.
  - **One level of abstraction per function.** A function that lays out a
    page doesn't also compute a win rate.
- **Nesting:** at most three levels inside a function body. Deeper means an
  early return (`if (!x) return;`), a `continue`, or a helper.
- **Parameters:** five or fewer. More means they belong together: pass a
  struct (`qwl_rect_t`, a `*_look_t`, a context). Never several booleans in
  a row; a reader can't tell `f(x, true, false)` apart.
- **Lines:** keep them readable. Break a long expression at its operators
  rather than letting it run to 200 columns.

## 4. Names

- **Prefixes stand in for namespaces.** Public calls carry their unit's
  prefix: `UI_`, `QWL_API_`, `QWL_Model3D_`, `QWL_Host_`, `Match_`, a
  page's `<Page>_`. What a unit's files share among themselves gets an
  internal prefix so it can't collide in the exe's single namespace:
  `QWLA_` / `qwla_` (API), `QWLUI_` / `qwlui_` (framework), `QWLV_`
  (voice), `Prof<Tab>_` (profile).
- **No unprefixed non-static names.** A global `tab`, `buf` or `t0`
  collides with upstream and reads as a local.
- **A `static` name never wears a shared prefix.** `QWLA_X` says "shared
  across the API"; a file-local helper is plain `X`.
- **Case.**
  - Macros and enum values are `UPPER_CASE`; types end in `_t`.
  - Functions are `Prefix_PascalCase`; locals and fields are `lower_case`,
    short in a short scope and descriptive in a long one.
  - Colour tokens are `COL_*` (a `color_t`) or `QWL_HEX_*` (a hex).
  - A page's click ids are `HIT_*` from its own `QWL_HITS_*` base.
- **Say what it is.**
  - `Draw_*` draws, `*_Click` handles a click, `*_Persist` persists.
  - A predicate reads as a question: `Match_Session()`,
    `Queue_OnServer()`.
  - A count is `n` or `*_count`, a capacity `*_MAX` or `cap`, a length
    `len`.
  - Units go in the name when they aren't obvious: `_sec`, `_ms`, `_px`.
- **One name per thing.** Don't call it a "slot" in one file and an "entry"
  in the next.

## 5. The C language

**Dialect.** The build is `-std=gnu89 -Wall -Werror`, plus the stricter set
`tools/qwl_check.py` adds (`-Wextra -Wshadow
-Wdeclaration-after-statement -Wmissing-prototypes -Wpointer-arith`).
- **Declarations go at the top of a block.** `//` comments, `<stdint.h>`,
  `snprintf` and `static inline` are fine.
- **No variable-length arrays and no `alloca`.** Sizes on the stack are
  constants.
- **Stack buffers stay modest:** a few KB is fine (a request head, a
  path). Tens of KB and up go `static` or on the heap. A `static` buffer
  makes a function non-reentrant and unsafe across threads, so say so.

**Types.**
- `size_t` for sizes, lengths and indexes into memory. `int` for small
  counts the code bounds itself. `<stdint.h>` types (`uint32_t`,
  `int64_t`) when the width matters (file formats, the wire, hashing).
- `qbool` (with `true` / `false`), never `qboolean` or `int` as a flag.
- **`enum` for a closed set of values,** never a run of `#define`s. A
  `switch` on one handles every value or has a `default`.
- **`const` wherever it's true:**
  - `const T *` for anything only read;
  - `const char *const` for a table of strings;
  - `static const` for lookup tables.
- **Never mix signed and unsigned in a comparison without thinking.**
  `if (i < n - 1)` with `size_t n == 0` wraps around. Cast deliberately, at
  one place.

**Undefined behaviour**: the compiler may assume it never happens, so code
that relies on it breaks under optimisation.
- **Signed overflow:** do size arithmetic in 64-bit and check it before
  use.
- **Shifts:** never by the type's width or more, and never shift a
  negative value.
- **Reads:** never an uninitialised variable, never out of bounds, never
  freed memory.
- **Type punning through casted pointers** (`*(int *)bytes`). The build
  has `-Wno-strict-aliasing`, so nothing warns. Use `memcpy`, which the
  compiler turns into a plain load.
- **Unaligned access:** never assume alignment of data from a file or the
  network.
- **`color_t`:** never assume its byte order.
- **Unsequenced modification:** `a[i] = i++`, or an argument with a side
  effect passed to a macro that evaluates it twice.

**Macros.**
- **Prefer a `static inline` function, an `enum` or a `static const`.**
  Use a macro only for what a function can't do: `PERSIST` stringifies
  its argument, `QWLA_CACHE` builds an initialiser.
- **Parenthesise every argument and the whole body.** Wrap statements in
  `do { ... } while (0)`.
- **`min` / `max` / `bound` evaluate their arguments twice.** Never pass a
  call that draws, allocates, advances a ring buffer or measures text.
  Store the value first:

  ```c
  float tw = UI_TextWidth(t, name);   // not min(UI_TextWidth(t, name), w)
  w = min(tw, w);
  ```

**Compile-time checks** tie tables, enums and limits together, so a change
to one that breaks another fails the build:

```c
typedef char clip_hits_fit[HIT_CLIPS_END <= QWL_HITS_CLIPS + 1000 ? 1 : -1];
```

**`switch`.** End every `case` in `break`, `return` or a
`// falls through` comment. Give it a `default` unless it covers the
whole enum.

**`goto`** jumps forward only, for one of two things: a single cleanup
or failure block that releases what a function acquired (`goto bad;` in
the model parsers), or out of nested loops (`goto next_glyph;`). Never
backwards, never into a block.

## 6. Memory

- **Fixed tables first.** The client allocates nothing per frame and has
  about 40 heap allocations in 44k lines. A table sized for the real
  maximum (`QWL_FEED_MAX`, `PIC_SLOTS`) beats a heap that grows, fragments
  and leaks.
- **Every fixed table is bounded, and says when it's full.** It calls
  `QWL_TableFull("what (ITS_LIMIT)", size)`: one console line, once, safe
  from any thread. Never let things quietly not appear.

  ```c
  if (n >= EMIT_MAX) { QWL_TableFull("effect emitters (EMIT_MAX)", EMIT_MAX); return; }
  ```
- **Ownership is explicit.** Every allocation has one owner, named in a
  comment where it isn't obvious, that frees it on every path, error paths
  included.
  - What a unit allocates, it frees: pair `X_Create` / `X_Destroy`,
    `X_Open` / `X_Close`.
  - Job arguments belong to the job: it frees them, and so does the
    submitter if the submit fails.
  - A pointer that outlives the free is set to `NULL`.
- **Check every allocation.** `malloc` / `calloc` / `strdup` results are
  checked. The engine's `Q_malloc` / `Q_calloc` / `Q_realloc` /
  `Q_strdup` end the game on failure (`Sys_Error`), so they need no
  check.
- **Allocate by the object, not the type:** `p = malloc(sizeof(*p))`,
  `memset(p, 0, sizeof(*p))`. Use `calloc(n, size)` for an array (it checks
  the multiplication). Never `p = realloc(p, n)` with the C library's
  `realloc`: it leaks `p` on failure.
- **Sizes from outside are hostile.** A size computed from file or network
  data is done in 64-bit, checked against a cap, and only then allocated
  or looped over.
- **Initialise everything.** `= { 0 }` for structs and arrays, and a
  `memset` before filling a reused struct. A struct handed to another
  function is fully initialised, not "the fields it reads today".
- **Strings are always bounded.**
  - Use `strlcpy`, `strlcat`, `snprintf`. Never `strcpy`, `strcat`,
    `sprintf`, `gets`, or a `%s` into a fixed buffer without a width.
  - Copy fixed-width file strings with `strnlen` / `%.*s`, since they may
    have no NUL.
  - A truncation that would change meaning (a path, a URL, a command) is
    refused, not silently cut.
- **Lifetimes of returned pointers are part of the interface.**
  - Ring buffers (`va()`, `UI_Upper()`, the `Fmt*` helpers) are for
    immediate use. Never store one; copy into a field.
  - A function returning a pointer into a table says how long it stays
    valid.
- **No per-frame copies of a whole snapshot.** API getters copy only when
  the snapshot's `gen` (or key) changed. Hold the caller's copy in a
  persistent `TRANSIENT` static and call the getter each frame. The
  account is `Me_Now()`, never `QWL_API_Me()` by value in draw code.
- **Secrets** (password, session, sign-in verifier) are wiped with
  `memset` once used, including request bodies that carried them. Never
  persist one across a live reload.
- **Resources die with their owner.** What the UI DLL allocates for the
  session (pictures, textures) is freed in `Menu_QWLeague_Unload`. GPU
  textures, file handles, sockets and decoder contexts get the same care
  as memory.

## 7. Errors and failure

- **Check every return that can fail:** allocation, file and socket I/O,
  `fclose` on a file you wrote, `SDL_Create*`, parsing, `curl_*`. A
  result you deliberately ignore gets a comment saying why.
- **Report up, decide once.**
  - A low-level function returns success or failure (`qbool`, a status, or
    `NULL`) and fills an error string the caller passes in
    (`char *err, size_t errn`).
  - The level that knows what the player is doing decides what to show.
  - Don't print and also return an error: one place reports.
- **Fail loudly, once.** Write a console line naming what failed and why,
  never a silent `return`. For a request: its error text through
  `QWL_API_FailText`, shown by `Draw_Fetch` with TRY AGAIN.
- **One cleanup path.** A function that acquires several things releases
  them in reverse order at one place: a `goto` to a cleanup label, or
  early returns before anything is held.
- **Never leave a half-made thing behind.** A download goes to `.part` and
  is renamed only when complete. A file write goes to `.tmp` and is
  renamed over the old one. A struct is filled into a local copy and
  published whole.
- **No stuck states.** Every wait has a cap and a way out:
  - a server join tries 3 times, then says why;
  - an OAuth wait times out;
  - a loader with no worker still drains.

  A state machine has no state it can't leave.
- **Degrade, don't die.** A missing worker thread, font or picture falls
  back (decode on the main thread, the baked charset, nothing drawn) and
  says so once. `Sys_Error` is only for what the engine can't run without.
- **No made-up data.** While data isn't in, show `Draw_Fetch`; when it
  failed, say so. No zeros standing in for "unknown", no placeholder rows,
  no "unranked" meaning "not loaded".

## 8. Untrusted input and security

Everything from the server, a downloaded file, a demo, the filesystem or
the console is untrusted.

- **Validate at the boundary, once.** The parser clamps every count to its
  table, maps a team or side through `QWLA_JSide` (1, 2, else 0), and maps
  an unknown enum string to "none". Code past the parser may then rely on
  it, and the parser says so in a comment.
- **Nothing from outside reaches a command, a path, a URL or a shell
  without an allowlist** at the parser:
  - the qtv host: `[A-Za-z0-9.-]`;
  - map names: `[A-Za-z0-9_-]`;
  - a twitch handle: `[A-Za-z0-9_]`.

  Then:
  - Name cached files from trusted data (`match-<id>.mvd`), never from a
    URL's own file name.
  - Never call `system()` or `popen()`. Use `execlp` / `ShellExecute` with
    the argument as one argument.
  - Never pass outside data as a format string: `Com_Printf("%s", s)`,
    not `Com_Printf(s)`.
- **File formats.** Check every offset and count against the file's length
  before reading (`QWLM_InFile`). Do offset + size arithmetic in 64-bit,
  and refuse a file that lies.
- **Secrets and sign-in.**
  - Compare secrets in constant time.
  - Never log a token, password, cookie or code.
  - The OAuth loopback carries a `state` and a PKCE verifier (RFC 8252 /
    7636).
  - Randomness for anything security-related comes from the OS
    (`BCryptGenRandom`, `/dev/urandom`), never `rand()` or the clock.
- **Network.** Downloads are http(s) only (`CURLOPT_PROTOCOLS_STR`) and
  capped (`CURLOPT_MAXFILESIZE_LARGE`). The match token stays in userinfo
  only while you're on that match's server.

## 9. Threads

- **No thread is made mid-session.** Work goes to the pools `QWL_Host_Init`
  starts: `QWLA_Submit` for a request, `QWL_Jobs_Run` for anything long
  (`qwl_pool.h`). Only the pool and the three loaders (picload, stream,
  model3d) call `SDL_CreateThread`, and the check fails anywhere else.
- **The main thread owns the engine.** Workers never call:
  - `va()` (use `QWLA_Va`);
  - `Com_Printf` (leave a note the main thread prints, as `QWL_TableFull`
    and `QWLA_AuthFrame` do);
  - `Cbuf_*` or `Cvar_*`.

  They never read `curtime` or any other main-thread global either. Pass
  in what they need, and hand back results under a lock.
- **Every shared variable has one lock, named beside it in a comment.** It
  is read and written under that lock, every time, reads included.
  - Locks are created once, up front, on the main thread, and checked.
  - When two locks nest, the order is written down and never reversed.
  - `volatile` is not synchronisation: use the lock or `SDL_atomic_t`.
- **Hold a lock briefly.** No I/O, no GPU work and no long copies under a
  lock the workers need. Mark the slot busy (`SLOT_UPLOADING`), release
  the lock, do the work, take the lock again.
- **Work that outlives its asker checks it still matters.** A job stamps
  the generation it was made for (a cache slot's `edits`, the account's
  `qwla_session_gen`) and drops its answer when that has moved.
- **Shared static buffers are a race.** A function with a `static` buffer
  is main-thread only, and says so.

## 10. Clean code

- **One copy of every rule (DRY).** A helper needed a second time moves to
  its shared home *now*, never "later". Copies drift: the old copies
  disagreed ("BEST OF 1", red/blue vs the clan kit) until they were merged.
  The homes:
  - `qwl_widgets.c`, `qwl_ui_components.c`: widgets and components;
  - `qwl_anim.c`: easing, clocks;
  - `qwl_fmt.c`: text from data;
  - `qwl_tier.c`: tiers, ranks, rarity;
  - `qwl_mapshot.c`: sides, scores, map shots, pressable names;
  - `qwl_fetch.c`: fetch states, empty panels;
  - `qwl_side.c`: side panels.
- **Simple first (KISS).** The plainest code that's correct: a loop over a
  fixed table before a hash, a function before a macro, a struct before a
  framework. Add machinery when a second user needs it, not before.
- **Early returns over nesting.** Handle the error and the trivial case
  first, and leave the main path at the left margin.
- **No flag arguments that switch what a function is.** Not `Nt_Go(n, go)`
  that both asks and acts: write a pure query, and a separate action.
- **Queries don't change state; actions don't return data they compute
  incidentally.** A getter that also fetches is named for it
  (`QWLA_CacheWant`).
- **No magic numbers.** A value that means something gets a name:
  - a `#define` beside the code that uses it, with a comment saying what it
    is;
  - a token in `qwl_ui.h` for a colour or a shared size.

  Derive what's derived (`HIT_X0 + X_MAX - 1`, never `+47`).
- **Nothing builds strings, copies or measures what it won't use.**
- **Consistency beats preference.** Match the surrounding code's style,
  naming and comment density, even where you'd do it differently.
- **Leave it better.** Fix a stale comment or a missed `static` you touch,
  but keep unrelated rewrites out of a focused change.

## 11. Comments and documentation

- **Every file starts with what it is:** the unit, what it owns, and where
  its siblings are. Every non-trivial function has a comment above it
  saying what it does, what it returns, and any lifetime or threading
  rule.
- **Say what and why, not how.** A value's comment says what it means
  (`// seconds the browser gets`). A tricky line's comment says why it's
  that way. Don't narrate what the code plainly does.
- **Terse, in the codebase's voice.** Short descriptive phrases, the way
  the existing headers read.
- **A change updates every comment and doc it makes wrong:** headers,
  section titles, QWLEAGUE.md, and this file. A stale comment is a bug.
- **No commented-out code, no `#if 0`, no `TODO` / `FIXME`.** Track open
  work in the issue tracker, not the source.
- **Interfaces document their contract:**
  - who owns what's returned, and how long a pointer stays valid;
  - which thread may call it;
  - what it does with bad input.

## 12. Performance

The client draws every frame, so per-frame cost is the budget. Be smooth
by construction, not by optimisation later.

- **Nothing loads on the frame that draws it.** Pictures go through
  `UI_Pic` & co and models through `UI_Model`; both load in the
  background. A page warms what it'll need from its `prefetch` hook. The
  check fails a sync file or image load in UI code.
- **Per frame:**
  - no allocations;
  - no snapshot copies;
  - no O(n²) over a list (compute a day key once per row, not a date
    string per comparison);
  - nothing recomputed that only changes when its inputs do.

  Cache it, keyed on what it depends on (`gen`, the size, the scale).
- **Budget long work across frames.** Uploads go a band at a time within
  2 ms, glyphs within a per-frame budget.
- **Measure before optimising** anything that isn't per-frame. Clear code
  that's fast enough beats clever code.

## 13. Portability

- **Windows (mingw) is the target**, and the code builds for Linux too.
- **Keep platform code in one place,** behind `#ifdef _WIN32` with the
  other branch beside it, never scattered through logic.
- **Use the OS's facilities** for crypto, randomness and processes
  (bcrypt, `/dev/urandom`, `ShellExecute` / `execlp`).
- **Never assume** endianness, alignment, struct padding, the size of
  `long`, or the layout of `color_t`. Read and write file and wire formats
  byte by byte (shifts, `memcpy`).

## 14. The UI layer

- **The shell owns navigation.** A page never draws its own tabs. It
  declares them (`qwl_navtabs_t`) as `subnav` (a section's views) or
  `topnav` + `back` (a place stepped into). The core (`qwl_screen.c`) only
  routes: no page logic, click branches, key cases or commands in it.
- **Shared widgets before hand-rolling:**
  - **Boxes and pictures:** `UI_Box` (every box) vs `UI_Card` (a flat fill
    of its own colour), `UI_Pic`, `UI_Model`.
  - **Controls:** `UI_Button`, `UI_ChevronButton`, `UI_Chips`,
    `UI_Dropdown`, `UI_OnOff`, `UI_SliderTrack`, `UI_Tooltip`.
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

  If one doesn't fit, extend it backward-compatibly rather than writing a
  local twin.
- **Colours are tokens.** Use `COL_*` / `QWL_HEX_*` from `qwl_ui.h` and the
  generated `qwl_theme.h`, or a new named token in `qwl_ui.h`. Never a
  literal, and never a local `#define X_HEX 0x...` (the check fails on
  both).
  - Rules over dark surfaces come in three weights: `COL_RULE_FAINT`,
    `COL_RULE`, `COL_RULE_STRONG`.
  - `UI_Line` applies the overall alpha itself; don't hand-carry it.
  - Client cards and tiles are opaque. Dim with a colour filter, never
    alpha.
- **Layout.**
  - Use the constants `PAGE_BOTTOM`, `FOOT_H`, `BAR_H`, `SUBNAV_BOTTOM`
    and `WP()`, plus a page's own named `XX_*` defines.
  - Build a row from rect cuts (`RCutLeft` / `RCutTop` ...), not arithmetic.
  - New code sizes in `WP()` (`WP(x)` is `0.855x`). Converting old raw-unit
    code changes its size on screen, so do it only when that's meant.
- **Time: three clocks, each for one thing.**
  - **`UI_Now()`** for entrances and anything that eases: `t0 = UI_Now()`,
    then `ViewClock(t0)`. A stalled frame can't jump it, so an entrance
    still plays in full. The check fails an entrance on `curtime`.
  - **`UI_AnimTime()`** for ambient loops (pulses, drifts, glints). The
    screenshot pass freezes it, so shots repeat.
  - **`curtime`** only for real waits on the engine's clock: a toast's
    life, a retry, an idle timeout, the frame's `dt`. Never an animation.
  - Ease with the frame's real `dt`, never a constant.
- **Live-reload state.** Every file-scope variable in pages, screen and
  match is either `PERSIST`ed in its persist hook (where you are: a scroll,
  a selection, the open clan) or marked `TRANSIENT` (what drawing rebuilds:
  hit tables, caches, entrance clocks). UI state never hides in a
  function-local `static`; that's only for a cache the function alone
  rebuilds. Never persist a password.
- **Click ids.** A page numbers its regions from its own `QWL_HITS_*` base,
  derives each range's end from its named limit, and asserts the whole
  range stays under the next base. A new base goes in `qwl_menu.h`'s enum.
- **Scrolled lists** rely on the clip / `UI_HitBounds` for clickability,
  never `qwl_ui.inert` guards.
- **On screen:** no short accent stripes on cards, and no coloured top-edge
  lines on boxes.

## 15. The API client

- **Pages read snapshots; they never fetch.** Every read goes through a
  `QWL_API_*` getter backed by the keyed cache (`QWLA_CacheGet`).
  - A new read is a `QWLA_CACHE` kind, or `QWLA_CACHE_ME` if it belongs to
    the account. Never a hand-rolled cache with its own static buffer.
  - A cached type starts with the cache's head (`state`, `key`, `gen`);
    `QWLA_CACHE_KIND` checks it at compile time.
- **Local edits drop fetches in flight.** An optimistic change calls
  `QWLA_CacheEdited` and goes through `QWLA_Fire`, which holds the
  snapshot's refetch until the change is in.
- **Per-account state starts over when the account changes**
  (`QWLA_SessionChanged`), and a late answer from the previous account is
  dropped.
- **Bodies are built with jansson** (`json_pack` / `json_dumps`), never by
  `snprintf` into JSON. URL parts are encoded (`QWLA_UrlName`).
- **Shared structs.** `qwl_api.h`'s structs are shared by the exe and the
  DLL. Change one and both are rebuilt together and the client restarted.
  Never hot-swap a DLL built against a changed layout.

## 16. Builds, checks, tests

- **Zero warnings.** The exe (`ezquake`), the dev exe (`ezquake-hot`) and
  the DLL (`qwl_ui`) build without a warning in our code. Upstream's own
  aren't ours to fix.
- **`tools/qwl_dev.sh check`** runs before every commit, at 0 failures and
  no new warnings. Fix the cause the rule names; never add to a rule's
  allowlist to get past it.
  - **It fails on:**
    - stricter-warning compiles of every file of ours;
    - unbounded string calls;
    - header exports nothing calls;
    - colour literals (including `#define *HEX* 0x...`);
    - a stalling frame (an entrance on `curtime`, a sync load in UI code,
      a stray thread);
    - page state that's neither `PERSIST`ed nor `TRANSIENT`.
  - **It warns on** a header export only its own file uses, and on baked
    art no string names.
- **What the check can't see is still the rule:** everything above about
  structure, size, memory, errors, untrusted input, threads, duplication,
  comments and dead code. Re-read the diff against this file before
  committing.
- **Tests.**
  - Code that can run on its own is tested on its own. Voice's audio and
    wire have `tools/voice/qwl_voice_test.c` (how to build it is in its
    header); run it when voice changes.
  - A parser, a codec or a pure helper (a hash, base64, a date key) gets a
    known-answer test when it's written. A crypto primitive is checked
    against its standard's vectors.
- **Dead code is deleted, not silenced.**
  - Don't `(void)x` an unused local. `(void)p` is only for a parameter a
    callback's signature requires.
  - A redesign removes what it replaced, in the same commit: the
    functions, header lines, enum values, hit ids, console commands,
    assets in `tools/qwl_assets.py`, and the words in comments.
  - Before deleting an export, grep all of `src/`, since upstream may call
    it. Before deleting art, remember that names built at run time are
    invisible to the art warning.

## 17. Before a commit

1. The full build is warning-free in our code, and `tools/qwl_dev.sh
   check` has 0 failures and no new warnings.
2. Re-read the diff against this file, especially what the check can't
   see:
   - a file or function that outgrew its seam;
   - a new table that fills silently;
   - an allocation without an owner;
   - outside data reaching an index, a path or a command;
   - worker code touching the engine;
   - a second copy of a helper;
   - a magic number;
   - a stale comment;
   - leftovers of what the change replaced.
3. Changed `qwl_api.h`'s structs? Rebuild the exe and the DLL together.
4. Changed what's on screen? Shot-check that page.
5. QWLEAGUE.md (file table, upstream hooks) and this file are still true.
6. Fetch, rebase on `origin/qwleague-ui`, rebuild, check, push. Never
   force-push.

## 18. Known debt

These break a rule above and stay until they're next touched. Fix one when
you're in it; don't add to the list.

- **`engine/qwl_model3d.c` (~1270 lines)** mixes parsing `.md3` / `.mdl`
  with drawing. Split it into a loader and a renderer.
- **`engine/api/qwl_api.h` (~900 lines)** declares every snapshot type.
  Split it by area (players, games, matchmaking, ...) behind the one
  public header.
- **`generated/qwl_font.h` and `qwl_anims.h`** define static tables in
  headers. `qwl_font.h` reaches every page through `qwl_menu.h`. Move both
  to the catalog's `extern` + `.c` pattern when their generators next
  change.
- **About 10 functions run over 100 lines**: model drawing and parsing,
  the replay frame, the tournament INFORMATION tab, two JSON parsers.
  Many draw functions take more than five parameters.
- **No clean shutdown of our worker pools** before `curl_global_cleanup`.
  That needs a one-line hook in upstream `host.c`.
