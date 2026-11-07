# QWLeague client — CLAUDE.md

The QWLeague game client is an ezQuake fork. Our own code is under
`src/qwleague/`, plus `src/glsl/qwl_*` and `glc_qwl_world_gamma.*`.
`src/rnnoise/` is vendored third-party code, and everything else in `src/`
is upstream ezQuake. The backend is the qwleague repo (`~/qwleague` in
WSL).

The bar for every change is **code a senior C developer would sign off on
for production**. This file is the standard: how to meet that bar while
writing, not after a review.

- **Rules apply to new and changed code.** Where today's code breaks one,
  it's listed in section 25, *Known debt*. Nothing broken is left
  unlisted, so if you find a violation that isn't there, add it.
- **"Enforced"** means `tools/qwl_dev.sh check` or the build fails on it.
  Everything else is enforced by reading the diff against this file
  (section 24).

The architecture (layers, folders, page interface, loading, live reload,
cvars and commands) is in [QWLEAGUE.md](QWLEAGUE.md).

Contents:
1. [Working in this repo](#1-working-in-this-repo)
2. [Structure: units, layers, headers](#2-structure-units-layers-headers)
3. [Interfaces and contracts](#3-interfaces-and-contracts)
4. [The exe / DLL line and live reload](#4-the-exe--dll-line-and-live-reload)
5. [Size: files, functions, nesting](#5-size-files-functions-nesting)
6. [Names](#6-names)
7. [Formatting](#7-formatting)
8. [The C language](#8-the-c-language)
9. [Integers and floating point](#9-integers-and-floating-point)
10. [Memory and resources](#10-memory-and-resources)
11. [Errors and failure](#11-errors-and-failure)
12. [Logging](#12-logging)
13. [Untrusted input and security](#13-untrusted-input-and-security)
14. [Text, numbers, time, locale](#14-text-numbers-time-locale)
15. [Files, sockets, processes](#15-files-sockets-processes)
16. [Threads](#16-threads)
17. [Clean code](#17-clean-code)
18. [Comments and documentation](#18-comments-and-documentation)
19. [Performance](#19-performance)
20. [Portability](#20-portability)
21. [The UI layer](#21-the-ui-layer)
22. [The API client](#22-the-api-client)
23. [Builds, analysis, tests](#23-builds-analysis-tests)
24. [Before a commit](#24-before-a-commit)
25. [Known debt](#25-known-debt)

---

## 1. Working in this repo

- **Upstream ezQuake.** Our changes to upstream files are hooks:
  - a call into our code;
  - a registration;
  - an entry point the renderer needs.

  Each is marked with a `QWLeague` comment where it sits and listed in
  QWLEAGUE.md's *What is in the fork*. Never reformat, rename or tidy
  upstream code. An upstream behaviour change is a decision: ask first,
  then list it with its reason.
- **Our files outside `src/qwleague/`** (`glc_qwl_world_gamma.*`,
  `src/glsl/qwl_*`) follow this file too. The check doesn't compile them,
  so the review must.
- **Vendored code** (`src/rnnoise/`):
  - It keeps its licence and records its upstream version.
  - It isn't edited: a needed change is a patch file applied in a commit
    of its own.
  - It's included the way its own folder needs (the one path include
    allowed, with a comment saying so).
  - Its warnings stay fenced: system include, or a `#pragma GCC diagnostic`
    push / pop around the include. That's the only allowed use of the
    pragma.
- **Dependencies.** A new library costs build time, attack surface and a
  licence. Add one to `vcpkg.json` only when the alternative is writing
  and owning something hard (a codec, TLS, a font rasteriser), never for a
  few dozen lines. The engine and the OS come first.
- **The dev loop** (`tools/qwl_dev.sh`):
  - `ui` rebuilds `qwl_ui.dll` in seconds, and the running dev client swaps
    it in.
  - `hot` / `build` rebuild the exe; only needed when engine code changed
    (`engine/`, `qwl_api.h`'s structs, an engine struct the DLL reads).
  - `check` runs the review checks.
  - `shotcheck` compares screens against their approved look.

  Do the full build (`ezquake`, `ezquake-hot`, `qwl_ui` through cmake) once
  before a commit.
- **`CMakeLists.txt`.** Touching it makes the next configure rebuild every
  vcpkg port (~25 min) and empties `vcpkg_installed` meanwhile, so compiles
  fail on missing SDL headers until it finishes. Batch source-list
  changes.
- **Commits.**
  - Commit under your own identity (this clone's git config).
  - One logical step per commit, each building on its own. When parts share
    files (`CMakeLists.txt`, `qwl_menu.h`, `qwl_ui.h`, `qwl_api.h`), one
    sectioned commit beats several that don't build.
  - Message: `type(scope): what changed`, where type is `feat`, `fix`,
    `refactor`, `docs`, `chore`, `art` or `build`. The body says why, and
    what a reader must know: a struct shared by the exe and DLL changed, a
    rebuild is needed, something is visible on screen.
  - Large binary art goes in its own `art(...)` commit.
  - Never commit build outputs, sessions (`qwleague_session.json`),
    approved shots, or `.part` / `.tmp` files.
- **Review.** A change to threads, a parser of outside data, security, the
  exe / DLL line or an upstream hook gets a second reader before it's
  pushed.
- **Pushing.** The branch `qwleague-ui` is shared. `git fetch`, rebase on
  `origin/qwleague-ui`, rebuild, check, then push. Never force-push. Never
  push to `upstream` (QW-Group): the repo is private and standalone.
- **Never `git checkout -- <file>`** to undo an experiment in a file with
  other uncommitted work: it wipes that too. Undo by hand.

**For Claude sessions:**
- Don't launch the client unless asked. No `hot`, no full screenshot pass:
  a fullscreen pass takes over the keyboard and cursor. To see a change,
  shot-check only that page: `QWL_SHOT_ONLY=<page> tools/qwl_dev.sh
  shotcheck`.
- "Review and commit" means every uncommitted change in the tree, not just
  this session's.
- Before saying a change is done, go through section 24 against the diff.
  Don't wait to be asked.

## 2. Structure: units, layers, headers

C has no modules, classes or namespaces, so structure comes from
discipline: a **unit** is a header (its interface) plus one or more `.c`
files (its implementation), and everything not in the header is
`static`.

- **One unit, one job.** A unit owns one concern: the picture loader, the
  API client, the ladder page. If you can't say what a file is in one
  sentence, it's two files.
- **Layers, from the top.** Each uses only the layers below it:

  | Layer | Files |
  |---|---|
  | pages | `pages/` |
  | the screen's core and shell | `qwl_screen.c`, `qwl_menu_shell.c`, `qwl_notify.c`, `qwl_friends.c`, `qwl_ground.c`, `qwl_splash.c`, `qwl_frames.c`, `qwl_voice_hud.c` |
  | the match flow | `match/`, reached through `qwl_match.h` |
  | the screen's shared helpers | `qwl_menu_common.c`, `qwl_anim.c`, `qwl_fmt.c`, `qwl_tier.c`, `qwl_mapshot.c`, `qwl_fetch.c`, `qwl_side.c` |
  | the UI framework | `ui/` |
  | the engine side | `engine/` (exceptions below) |

  - The engine side reaches the screen only through the screen's entry
    points (`Menu_QWLeague_*` in `qwl_screen.h`).
  - `qwl_hot.c` loads them from the DLL; `qwl_host.c` routes console
    commands to `Menu_QWLeague_Command`.

  Data flows one way: the API fetches, the state decides, the views draw.
- **No cycles between files.** Two files that call each other in both
  directions are one unit, or a missing third: move the shared piece down
  a layer.
- **Interface and insides.** A unit has one public header and, when it spans
  several files, one private header for what they share: `*_internal.h`, or
  a page's own `qwl_page_<name>.h`. Nothing else crosses files.
- **`static` by default.**
  - A function or variable goes in a header only when another file uses it.
    The check warns on a header export only its own file uses.
  - A type only one file uses is defined in that file.
  - A struct whose fields only its unit touches is opaque: a forward
    declaration in the header, the definition in the `.c`.
- **Global state is small, private and owned.**
  - A unit's state is `static` in its `.c`, ideally one struct (`st`, `mm`,
    `lb`), not a dozen loose variables.
  - Mutable state another file must see is read through a function
    (`Me_Now()`, `Match_Session()`), never an `extern` variable.
  - An `extern` is only for a `const` table, or a value with one writer
    whose owner is named beside it.
  - A value that can be passed as a parameter isn't a global.
- **Headers are self-contained and minimal.**
  - Every header has an include guard and compiles with only `quakedef.h`
    before it: it includes everything else it uses.
  - Prefer a forward declaration (`typedef struct foo_s foo_t;`) to
    including a big header for one pointer type.
  - A header declares; it doesn't define. No function bodies except
    `static inline` one-liners. No data: a table is `extern const` in the
    header and defined once in a `.c` (see `generated/qwl_catalog.c`).
- **Includes.**
  - Bare names (`#include "qwl_ui.h"`, never a path; the folders are on
    `QWL_INCLUDE_DIRS`). The one exception is vendored code that needs its
    own folder, with a comment.
  - Order: `quakedef.h` (the engine needs it first), then the unit's own
    header, then our other headers, then system and library headers.
  - Where `windows.h` comes in, `WIN32_LEAN_AND_MEAN` is defined first.
- **No block-scope `extern`s or prototypes.** Include the header that
  declares it. When upstream has none, write one file-scope `extern` in the
  one file that needs it, with a comment saying why. A shared one goes in
  `qwl_host.h`.
- **Every file opens with a comment saying what it is.** For a split unit,
  it also says where the siblings are.
- **Generated files** say so in their first line and are written only by
  their tool (`tools/qwl_*.py`, `*.mjs`). Fix the tool, never the output.
- **New files.** A new source file goes in `QWL_UI_SOURCES` (screen, match,
  pages, ui) or the engine list in `CMakeLists.txt`. A new page or unit
  gets its row in QWLEAGUE.md's file table.

## 3. Interfaces and contracts

A function's signature and the comment on its declaration are a contract.
Keep them uniform so callers never have to read the body.

- **Return conventions; one per function, never inverted:**

  | Returns | Means |
  |---|---|
  | `qbool` | `true` is success, or "yes" for a predicate |
  | a pointer | `NULL` is "none" or failure |
  | a count, or a slot / region id (`int`) | `>= 0`, with `-1` for "none" or failure |
  | a `status` (HTTP) | as HTTP; `< 0` is a transport failure |
- **Parameter order:** inputs first, outputs last.
  - A buffer is always `(char *dst, size_t n)`, in that order.
  - An error buffer is `(char *err, size_t errn)`, last.
  - Inputs are `const T *`.
- **NULL.** Every pointer parameter must be non-NULL unless its comment
  says "may be NULL". A function that accepts NULL handles it at the top.
- **Ownership in the signature's comment.** Say "returns owned: free with
  X" or "borrowed until Y". A returned pointer into a table or a ring
  buffer says how long it stays valid.
- **Threads in the comment.** Say "main thread", "any thread", or "under
  qwla_mutex".
- **Bad input in the comment.** Say what the function does with a value
  outside its range: clamps, refuses (`false` / `NULL`), or maps to "none".
- **Booleans.** One `qbool` parameter that is data (`visible`, `hot`) is
  fine. A `qbool` that switches what the function does means two
  functions. Never two booleans in a row.
- **Callbacks** take a `void *ctx`, and say on which thread they run.
- **Structs by value** only when small (under ~64 bytes: a rect, a colour,
  a look). Anything bigger goes by `const T *`.
- **Hook tables** (`qwl_page_t`, `qwl_navtabs_t`) use designated
  initialisers (`.draw = Draw_Ladder`), never positional. An optional hook
  is NULL-checked at its one call site.
- **Varargs** are only for printf-likes. A `va_list` is used once
  (`va_copy` to reuse it).

## 4. The exe / DLL line and live reload

In the dev client the UI side (`screen`, `match`, `pages`, `ui`) is a DLL
that is unloaded and reloaded while the exe keeps running. Anything that
outlives the DLL must not point into it.

- **The exe never keeps a pointer into the DLL past the call.** No stored
  function pointer, string literal or static: copy what it needs, as
  `QWL_TableFull` copies names.
- **The DLL never hands a callback to anything that may call it after an
  unload:** a pool job, a curl callback, an SDL callback. Work that
  outlives a frame lives in the exe (`engine/`).
- **Memory is freed on the side that allocated it,** with the matching
  deallocator.
- **What the DLL owns dies with it.** Pictures and textures are freed in
  `Menu_QWLeague_Unload`, and anything new the UI side holds for the
  session goes there too.
- **Engine state the DLL may read:** the frame's `curtime`, `cl`, `cls`,
  and cvars through their `cvar_t`. Any other engine global is reached
  through a `QWL_Host_*` accessor (`QWL_Host_ShowScores`,
  `QWL_Host_PlayerGamma`), never an `extern`.
- **Rebuild together.** Changing a struct either side reads (`qwl_api.h`'s,
  or an engine struct like `cl`, `cls`, `cvar_t`) means rebuilding the
  exe and the DLL together and restarting the client. Never hot-swap a DLL
  built against a changed layout.
- **Upstream reaches us through our headers** (`qwl_screen.h`,
  `qwl_host.h`, `qwl_api.h`, `qwl_voice.h`), plus the renderer entry points
  in upstream headers that QWLEAGUE.md lists. Add to neither without
  listing it there.
- **Persisted state is plain data:** values, fixed char arrays, indexes.
  - Never a pointer, a handle, a texture id or a password.
  - The persist key is a variable's name and size. A persisted struct whose
    fields change but whose size doesn't would restore garbage: rename the
    variable when its layout changes.

## 5. Size: files, functions, nesting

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
  - **No grab-bag files** ("common", "utils", "misc"): they grow without
    limit. Give each helper the home of its concern instead (`qwl_fmt.c`,
    `qwl_anim.c`, `qwl_mapshot.c` ...).
- **Headers: past ~400 lines, split by area** behind the one public header
  (it includes the parts). One header for a whole subsystem makes every
  change rebuild everything.
- **Functions:** the median here is 7 lines and the 90th percentile 32.
  - Past ~50 lines, look for the parts; past 100, have a reason. A long
    draw function splits into the pieces it draws (`St_WinRate`,
    `St_Qwlr` ...); a parser into the objects it parses.
  - **One level of abstraction per function.** A function that lays out a
    page doesn't also compute a win rate.
- **Nesting:** at most three levels of braces inside a function body
  (`if`, `for`, `while`, `switch`; a `case` doesn't add one). Deeper
  means an early return, a `continue`, or a helper.
- **Parameters:** five or fewer. More means they belong together: pass a
  struct (`qwl_rect_t`, a `*_look_t`, a context).
- **Lines:** at most 140 columns at tab width 4. Break at operators or
  between argument groups, never mid-name.

## 6. Names

- **Prefixes stand in for namespaces.**
  - Public calls carry their unit's prefix: `UI_`, `QWL_API_`,
    `QWL_Model3D_`, `QWL_Host_`, `Match_`, a page's `<Page>_`.
  - What a unit's files share among themselves gets an internal prefix so
    it can't collide in the exe's single namespace: `QWLA_` / `qwla_`
    (API), `QWLUI_` / `qwlui_` (framework), `QWLV_` / `qwlv_` (voice),
    `QWLM_` / `qwlm_` (models), `Prof<Tab>_` (profile).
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
  - Cvars and console commands start with `qwl_`.
- **Say what it is.**
  - `Draw_*` draws, `*_Click` handles a click, `*_Persist` persists.
  - A predicate reads as a question: `Queue_OnServer()`,
    `QWL_API_HasSession()`.
  - A count is `n` or `*_count`, a capacity `*_MAX` or `cap`, a length
    `len`.
  - Units go in the name when they aren't obvious: `_sec`, `_ms`, `_px`.
  - An entrance clock is named `*_t0` (the check looks for that name).
- **One name per thing.** Don't call it a "slot" in one file and an
  "entry" in the next.

## 7. Formatting

Match the code as it is. There's no formatter: reformatting a file you
didn't otherwise change is noise in the history.

- **Indent with tabs** (read at width 4). Align with spaces after the tabs,
  never mixed in the indent.
- **Braces:**
  - A function's opening brace goes on its own line.
  - A block's brace goes on the same line as its `if` / `for` / `while` /
    `switch`.
  - `else` starts its own line after the closing brace:

    ```c
    static int Count(const thing_t *t)
    {
    	if (!t) {
    		return 0;
    	}
    	else {
    		return t->n;
    	}
    }
    ```
  - A body of a single short statement may stay on its `if`'s line with no
    braces (`if (!x) return;`). A body on the next line gets braces.
- **Spacing:**
  - a space after keywords (`if (`, `for (`, `while (`, `switch (`, `return`);
  - none between a function and its `(`;
  - spaces around binary operators;
  - the pointer star on the name (`const char *name`, `T *p`).
- **Blank lines:** one between functions, and one after a function's
  declarations where it helps. Never several in a row.
- **Sections:** separate the parts of a long file with a rule comment and a
  heading, as the existing files do:

  ```c
  // ---------------------------------------------------------------------------
  // browser hand-off (Google / Discord)
  ```

## 8. The C language

**Dialect and warnings.**
- **The build is `-std=gnu89 -Wall`.** Only these are errors:
  - `format`, `strict-prototypes`, `old-style-definition`;
  - `unused-function` / `unused-variable` in Release;
  - `strlcpy-strlcat-size`.

  It turns off `pointer-to-int-cast`, `int-to-pointer-cast`,
  `strict-aliasing`, `deprecated-declarations`, `parentheses`,
  `misleading-indentation` and `format-truncation`.
- **`-fvisibility=hidden`:** nothing is exported from the exe or the DLL
  unless it's marked for export.
- **The check adds** `-Wextra -Wshadow -Wdeclaration-after-statement
  -Wmissing-prototypes -Wpointer-arith`, without `unused-parameter`,
  `sign-compare` or `missing-field-initializers`. It compiles our files
  syntax-only, on the Release configuration.
- **Our code builds with zero warnings under both.** The warnings that are
  off are not a licence: the rules below hold even where nothing warns.
- **Language features:**
  - Declarations go at the top of a block.
  - These are fine: `//` comments, `<stdint.h>`, `long long`, `snprintf`,
    `static inline`, and the GNU extensions the code relies on (designated
    and compound initialisers, variadic macros).
  - No variable-length arrays and no `alloca`.
- **Stack buffers stay modest:** a few KB is fine (a request head, a
  path). Tens of KB and up go `static` or on the heap.

**Types.**
- **Sizes:**
  - `size_t` for sizes, lengths and indexes into memory;
  - `int` for small counts the code bounds itself;
  - `<stdint.h>` types (`uint32_t`, `int64_t`) when the width matters: file
    formats, the wire, hashing.
- **Flags:** `qbool` with `true` / `false`. It's the engine's `enum`; never
  include `<stdbool.h>`, never write `qboolean`, never compare a flag
  `== true`.
- **`enum` for a closed set of values,** never a run of `#define`s.
- **`const` wherever it's true:**
  - `const T *` for anything only read;
  - `const char *const` for a table of strings;
  - `static const` for lookup tables.

  Never cast `const` away, except to call an upstream function that lacks
  it, with a comment.
- **Quake bytes are `byte` / `unsigned char`** wherever they're indexed or
  compared. Plain `char` is signed on x86, so `table[c]` with a high-half
  byte indexes negatively.

**Undefined behaviour.** The compiler may assume it never happens, so code
that relies on it breaks under optimisation.
- **Reads:** never an uninitialised variable, never out of bounds, never
  freed memory.
- **Arithmetic and shifts:** the overflow and shift rules in section 9.
- **Type punning through casted pointers** (`*(int *)bytes`). The build
  turns the warning off, but `-O3` keeps optimising as if punning never
  happens. Use `memcpy`, which compiles to a plain load.
- **Alignment:** never assume it for data from a file or the network.
- **Unsequenced modification:** `a[i] = i++`, or a side effect passed to a
  macro that evaluates it twice.
- **NULL:**
  - Never pass NULL to `%s`.
  - Never pass NULL to `memcpy`, `memset` or `qsort`, even with a length of
    0.
- **Pointers:** never form one outside `[base, end]` of its object.
  Overlapping copies use `memmove`.
- **Integer edge cases:** `abs(INT_MIN)` and `INT_MIN / -1` overflow.

**Macros.**
- **Prefer a `static inline` function, an `enum` or a `static const`.**
  Use a macro only for what a function can't do: `PERSIST` stringifies its
  argument, `QWLA_CACHE` builds an initialiser.
- **Hygiene:** parenthesise every argument and the whole body, and wrap
  statements in `do { ... } while (0)`.
- **`min` / `max` / `bound` evaluate their arguments twice.** Never pass a
  call that draws, allocates, advances a ring buffer or measures text:

  ```c
  float tw = UI_TextWidth(t, name);   // not min(UI_TextWidth(t, name), w)
  w = min(tw, w);
  ```
- **Printf-like functions** of ours are declared with
  `__attribute__((format(printf, fmt, args)))`, so `-Werror=format` checks
  their calls.

**Assertions.**
- **Compile-time checks** tie tables, enums and limits together, so a
  change to one that breaks another fails the build:

  ```c
  typedef char clip_hits_fit[HIT_CLIPS_END <= QWL_HITS_CLIPS + 1000 ? 1 : -1];
  ```
- **No runtime `assert()`.** A release build compiles it out, and a debug
  build aborts the game; neither is what a player should get. An invariant
  that can break at run time is checked in code and handled (clamp,
  refuse, `QWL_TableFull`) with a console line.

**`switch`.**
- **On an `enum`:** list every value and give it no `default`, so
  `-Wswitch` flags a new value. Values out of range are rejected at the
  parser.
- **On an `int` or a char:** give it a `default`.
- **Every `case`** ends in `break`, `return`, or a `// falls through`
  comment.

**`goto`** jumps forward only, for one of two things: a single cleanup or
failure block that releases what a function acquired (`goto bad;` in the
model parsers), or out of nested loops (`goto next_glyph;`). Never
backwards, never into a block.

## 9. Integers and floating point

**Integer promotions and shifts.**
- Types narrower than `int` (`byte`, `short`, `uint16_t`) become `int` in
  arithmetic. Shift and combine bytes as unsigned:
  `(uint32_t)b[3] << 24`, `1u << n`, never `1 << 31`.
- Never shift by the type's width or more, never shift a negative value,
  and never shift into the sign bit.

**Overflow.**
- Signed overflow is undefined. `size_t` arithmetic wraps silently, which
  is no better.
- Widening alone isn't a check. A multiplication that sizes memory is
  checked before it's used:

  ```c
  if (n && size > SIZE_MAX / n) return false;   // or __builtin_mul_overflow
  ```
- Offsets and sizes from a file or the network are computed in `int64_t`
  and compared with the real length before use (`QWLM_InFile`).

**Narrowing.**
- Converting an integer to a narrower type wraps without a word. A
  `json_int_t`, `long long`, `size_t`, `curl_off_t`, `ftell`'s `long` or
  `time_t` becomes an `int` only after a range check.
- `strlen()` and `snprintf()`'s return value become an `int` only once
  bounded. `snprintf`'s return is checked against the buffer before it's
  used as a length.
- **Signed and unsigned in one comparison:** `if (i < n - 1)` with
  `size_t n == 0` wraps. Cast deliberately, in one place. The check doesn't
  warn on sign-compare, so this is on you.

**Floating point.**
- **Never compare a computed float with `==`.** Compare with a tolerance
  (relative at large magnitudes), or keep exact quantities as integers
  (frags, ms, ids). A sentinel assigned exactly (`0.0f`, `-1.0f`) may be
  compared exactly.
- **Guard every division by a value that can be zero** (`ends - starts`,
  games played, a width). Check the divisor rather than cleaning up the
  result.
- **`NaN` passes straight through `bound()`, `min()` and `max()`.** A float
  from outside (JSON, a file) goes through `isfinite()` before it's
  clamped, cast or used as a size.
- **Converting a float to an integer** (including `(time_t)`) is undefined
  when the value is out of range: check the range first. So is a `double`
  converted to `float` out of range.
- **Use `float` for screen geometry and animation, `double` for time**
  (`curtime`, `UI_Now()`, timestamps). Never store a time in a `float`: it
  loses precision after a day of uptime.
- **Use `f`-suffixed constants (`0.5f`) and `sinf` / `sqrtf` in `float`
  math,** so it doesn't silently promote to `double`.

## 10. Memory and resources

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
- **Which allocator:**
  - `malloc` / `calloc` / `strdup` return NULL on failure, and every result
    is checked. Use these on worker threads and for any size from outside.
  - The engine's `Q_malloc` / `Q_calloc` / `Q_realloc` / `Q_strdup` end the
    game on failure (`Sys_Error`). Use them only on the main thread, for
    sizes we control. They need no check there.
  - Our code never calls `Sys_Error` itself.
- **Matching deallocators:**

  | Allocated with | Freed with |
  |---|---|
  | `Q_*` | `Q_free` |
  | `malloc` / `calloc` / `strdup` / `json_dumps` | `free` |
  | jansson values | `json_decref` |
  | `curl_slist` | `curl_slist_free_all` |
  | `curl_easy_*` strings | `curl_free` |
  | SDL-owned memory | `SDL_free` |

  jansson references: `json_object_get` borrows; `json_pack`'s `"o"` steals
  a reference and `"O"` adds one.
- **Allocate by the object:**
  - `p = malloc(sizeof(*p))`;
  - `calloc(n, size)` for an array, with `n` and `size` already `size_t`.
    `calloc(a * b, 4)` multiplies in `int` first and defeats the check.
  - Never `p = realloc(p, n)` with the C library's `realloc`: it leaks `p`
    on failure.
- **Sizes from outside are hostile.** A size computed from file or network
  data is checked against a cap (section 9) before it's allocated or looped
  over.
- **Initialise everything.** Use `= { 0 }` for structs and arrays, and a
  `memset` before filling a reused struct. A struct handed to another
  function is fully initialised, not "the fields it reads today".
- **Strings are always bounded.**
  - Use `strlcpy`, `strlcat`, `snprintf`. Never `strcpy`, `strcat`,
    `sprintf`, `gets`, or a `%s` into a fixed buffer without a width (the
    check fails on the first four).
  - Copy fixed-width file strings with `strnlen` / `%.*s`, since they may
    have no NUL.
  - A truncation that would change meaning (a path, a URL, a command) is
    refused, not silently cut.
- **Lifetimes of returned pointers are part of the interface.** Ring
  buffers (`va()`, `UI_Upper()`, the `Fmt*` helpers) are for immediate use.
  Never store one; copy it into a field.
- **Secrets** (password, session, sign-in verifier) are wiped once used,
  including request bodies that carried them.
  - Use `SecureZeroMemory` on Windows and `explicit_bzero` on POSIX.
  - Never a plain `memset` before `free`: the compiler may delete it as a
    dead store.
  - The session token and CSRF token are the one persisted secret, and
    only in the session file (section 13). Never in prefs, configs, the
    live-reload persist, or a log.
- **Every resource is memory too:** GPU textures, file handles, sockets,
  curl handles and decoder contexts each have one owner, a close on every
  path, and an invalid value after it (`INVALID_SOCKET`, `NULL`, a null
  texture ref).
- **Initialise once, shut down in reverse.**
  - One-time initialisation (locks, curl's share handle, pools) happens in
    `QWL_Host_Init` / `QWL_API_Init` on the main thread, never lazily on
    first use.
  - Shutdown runs in reverse order, is safe to call twice, and leaves
    handles invalid.

## 11. Errors and failure

- **Check every return that can fail:** allocation, file and socket I/O,
  `fclose` on a file you wrote, `SDL_Create*`, parsing, `curl_*`. A result
  you deliberately ignore gets a comment saying why.
- **Report up, decide once.**
  - A low-level function returns failure (section 3) and fills
    `char *err, size_t errn`.
  - The level that knows what the player is doing decides what to show and
    logs it once, on the main thread.
  - Below that, don't print.
- **Fail loudly, once.** The deciding level writes one console line naming
  what failed and why (section 12), never a silent `return`. For a request,
  its error text goes through `QWL_API_FailText` and is shown by
  `Draw_Fetch` with TRY AGAIN.
- **One cleanup path.** A function that acquires several things releases
  them in reverse order at one place: a `goto` to a cleanup label, or early
  returns before anything is held.
- **Never leave a half-made thing behind.**
  - A download goes to `.part` and is renamed only when complete.
  - A file write is atomic (section 15).
  - A struct is filled into a local copy and published whole, under its
    lock.
- **No stuck states.** Every wait has a cap and a way out:
  - a server join tries 3 times, then says why;
  - an OAuth wait times out;
  - a loader with no worker still drains.

  A state machine has no state it can't leave.
- **Degrade, don't die.** A missing worker thread, font or picture falls
  back (decode on the main thread, the baked charset, nothing drawn) and
  says so once.
- **No made-up data.** While data isn't in, show `Draw_Fetch`; when it
  failed, say so. No zeros standing in for "unknown", no placeholder rows,
  no "unranked" meaning "not loaded".

## 12. Logging

- **`Com_Printf` is main thread only.** A worker leaves a note under its
  lock, and the main thread prints it (`QWL_TableFull`, `QWLA_AuthFrame`).
- **Three kinds of line, each with its prefix:**
  - for the player: `QWLeague:` (signed in, signed out);
  - the client's own news: `qwl <unit>:` (`qwl clip:`, `qwl stream:`,
    `qwl pictures:`);
  - a problem that needs action: `&cf00qwl&r:` (red).
- **Developer detail** goes through `Com_DPrintf`, which only shows with
  `developer 1`.
- **Log a change, not a state.** A condition is logged when it starts, never
  every frame it holds. A line that can come from a loop is rate-limited
  (once, or once per change).
- **Never log a secret** (token, password, cookie, code).
- **Never echo hostile text verbatim.** Say what was refused, not the
  string. Server text that is logged goes through `QwPlain`, with control
  and colour bytes stripped.

## 13. Untrusted input and security

Everything from the server, a downloaded file, a demo, the filesystem, the
environment or the console is untrusted.

- **Validate at the boundary, once.**
  - The parser clamps every count to its table, maps a team or side
    through `QWLA_JSide` (1, 2, else 0), maps an unknown enum string to
    "none", and runs `isfinite` and range checks on numbers (section 9).
  - Code past the parser may then rely on it, and the parser says so in a
    comment.
  - Unknown JSON keys are ignored; a missing key means "not sent", never a
    crash or a zero.
- **Nothing from outside reaches a command, a path, a URL, a header or a
  shell without an allowlist at the parser:**
  - the qtv host: `[A-Za-z0-9.-]`;
  - map names: `[A-Za-z0-9_-]`;
  - a twitch handle: `[A-Za-z0-9_]`;
  - an HTTP header value (cookie, CSRF token, anything from the session
    file or the environment): `[A-Za-z0-9._~-]`, never CR, LF or `;`.

  Then:
  - Name cached files from trusted data (`match-<id>.mvd`), never from a
    URL's own file name.
  - Never call `system()` or `popen()` (section 15).
  - Never pass outside data as a format string: `Com_Printf("%s", s)`, not
    `Com_Printf(s)`. A format kept in a variable is a `static const char[]`
    literal, never assembled.
- **File formats.** Check every offset and count against the file's length
  before reading (`QWLM_InFile`). Do the arithmetic in 64-bit, and refuse
  a file that lies.
- **Secrets and sign-in.**
  - Compare secrets in constant time.
  - Wipe them (section 10), and never log them.
  - The session file is written owner-only: mode 0600 on POSIX, and on
    Windows under the user's profile, encrypted with DPAPI
    (`CryptProtectData`).
  - Everything read back from that file is validated like network input,
    including the API host it names.
  - `QWL_SESSION` / `QWL_CSRF` are removed from the environment once read,
    so a process we start doesn't inherit them.
  - The OAuth loopback carries a `state` and a PKCE verifier (RFC 8252 /
    7636).
- **Randomness** for anything security-related comes from the OS
  (`BCryptGenRandom`, `/dev/urandom`), never `rand()` or the clock.
- **Cryptography is the OS's** (bcrypt). Implement a primitive only where
  the OS lacks it on a platform we build for, and then with its
  standard's known-answer tests in a harness (section 23).
- **Transport.**
  - TLS peer and host verification is never turned off.
  - The session cookie and `X-CSRF-Token` go only to the configured API
    origin, over https.
  - The API host, from `QWL_API` in the environment or `base` in the
    session file, is refused unless it's `https://`, or an explicit
    loopback dev host. That means `http://` whose parsed host is exactly
    `localhost` or `127.0.0.1` (any port), never a prefix match:
    `http://localhost.evil.example` and `http://127.0.0.1@evil.example`
    are refused.
  - An authenticated request never follows a redirect to another host.
- **Network.**
  - Downloads are http(s) only (`CURLOPT_PROTOCOLS_STR`) and capped
    (`CURLOPT_MAXFILESIZE_LARGE`).
  - A browser opened by us gets an `https://` URL only.
  - The match token stays in userinfo only while you're on that match's
    server.

## 14. Text, numbers, time, locale

**Text: three encodings meet in this client. Know which one a string is
in.**
- **The API's text is UTF-8:** names, titles, news, errors.
  - Store it as UTF-8 and draw it with the `UI_Text*` calls. They fold it
    to what our fonts have (`Plain` in `qwl_ui_text.c`: typographic
    characters to ASCII, the rest `?`).
  - Never cut UTF-8 mid-character: when a stored copy must be shortened,
    back up to the start of a character.
- **Quake text is raw bytes 0–255:** an in-game nick, a team tag, a
  server's strings. The high half is the coloured charset.
  - It travels in JSON as one code point per byte (`CopyBytes` /
    `BytesUTF8` in `qwl_api_auth.c`).
  - It's drawn with `UI_QuakeText` in the player's own charset.
  - It's shown as plain ASCII with `QwPlain`.
  - Never pass Quake bytes to a UTF-8 drawer or the reverse.
- **Console commands are ASCII,** allowlisted (section 13), never
  "escaped".
- **Case:** display text is upper-cased with `UI_Upper` (a ring buffer).
  Compare case-insensitively only on ASCII identifiers (ids, map names),
  never on display names.

**Numbers from text.**
- **Network and files** (server info, JSON strings, files we read): never
  `atoi`, `atof` or `sscanf`. Use `strtol` / `strtod` with an end
  pointer, `errno = 0` before, and a range check after.
- **The player's console and cvars:** `atoi` / `atof` are acceptable,
  provided the result is clamped to its range before use.
- `<ctype.h>` takes only `(unsigned char)` values, and only for ASCII
  meaning.

**Locale.**
- Our code never calls `setlocale`. We rely on the C locale for `strtod`,
  `printf("%f")`, `strftime` and `isalnum`. A library that changes
  `LC_NUMERIC` is a bug to fence off.
- UI copy is English; player names with other characters fold through
  `Plain`.

**Time.**
- **Durations and timeouts use a monotonic clock:** `Sys_DoubleTime()`,
  the engine's `curtime`, `UI_Now()`.
- **Server timestamps.**
  - A server time only shown to the player ("in 2 h", "3 days ago") is
    compared with the local `time()`.
  - A server deadline that drives behaviour (the vote's end, a ready
    check) is mapped onto the monotonic clock when its answer lands, as
    the matchmaking client's `MM_Local` does. A PC clock that's off then
    can't cut a vote short.
- **`localtime` can return NULL and isn't thread-safe.** Call it only
  through `LocalTm`, on the main thread.
- **A `time_t` from a `double`** only after `isfinite` and a range check.
- **Calendar arithmetic** goes through `mktime` normalisation (it handles
  DST), never `+ 86400` for "tomorrow".

## 15. Files, sockets, processes

**Files.**
- Always open in binary mode (`"rb"` / `"wb"`). Check every `fread` /
  `fwrite` against the full count, and check `fclose` on a file written.
- Sizes past 2 GB use `_ftelli64` / `ftello`. On Win64 `ftell` returns a
  32-bit `long`.
- **An atomic replace:**
  1. write `<file>.tmp`;
  2. `fflush`;
  3. `_commit` / `fsync`;
  4. on Windows, `MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING |
     MOVEFILE_WRITE_THROUGH)` (`rename` fails there when the target
     exists), retried briefly on a sharing violation; on POSIX, `rename`,
     then `fsync` the directory.

  A failure at any step is logged once.
- **Paths** are built with `/` under the game directory, and refused (not
  truncated) when they don't fit. A path piece from outside is
  allowlisted (section 13).
- **Files we write** (session, prefs, saved volumes, config backups) have
  a tolerant reader: a missing or unknown field falls back to its
  default, and a bad file is ignored with one log line, never a crash.

**Sockets.**
- `send` / `recv` loop until all is sent or read; a partial send is not a
  send. Every return is checked; on `EINTR` / `WSAEINTR`, retry. Read
  `errno` / `WSAGetLastError()` right after the failing call.
- Every socket has a timeout and is closed on every path. The invalid
  value is `INVALID_SOCKET`.
- **UDP:** a `send` on a UDP socket is one datagram. Check that it returns
  the full length; there's no loop.
- **On POSIX:**
  - Writing to a closed socket raises `SIGPIPE`, which kills the client.
    Call `signal(SIGPIPE, SIG_IGN)` once in `QWL_Host_Init`, before any
    thread starts. Our own stream `send`s also pass `MSG_NOSIGNAL`.
  - Every curl handle sets `CURLOPT_NOSIGNAL`. Its alarm-based DNS timeouts
    aren't thread-safe, and with it set, curl no longer ignores `SIGPIPE`
    for us, which is why the line above is needed.
  - `select` corrupts memory for a descriptor `>= FD_SETSIZE`. Use `poll`
    there.

**Windows paths and URLs.** `fopen`, `MoveFileExA`, `ShellExecuteA` and
the other `*A` calls take the ANSI code page, not UTF-8:
- A path or URL handed to one is ASCII, or comes from the engine itself
  (the game directory).
- Never pass the API's UTF-8 into one. A URL is percent-encoded down to
  ASCII before `ShellExecuteA`.

**Processes.**
- Never `system()` or `popen()`.
- **Windows:** `ShellExecute` with the URL as one argument, after the
  `https://` check.
- **POSIX:** `posix_spawnp`, or a `fork` followed only by async-signal-safe
  calls (`execv` / `execve` with a resolved path, then `_exit`), with
  every descriptor close-on-exec (`O_CLOEXEC`).

## 16. Threads

- **No thread is made mid-session.** Work goes to the pools `QWL_Host_Init`
  starts: `QWLA_Submit` for a request, `QWL_Jobs_Run` for anything long
  (`qwl_pool.h`). Only the pool and the three loaders (picload, stream,
  model3d) call `SDL_CreateThread`, and the check fails anywhere else.
- **The main thread owns the engine.** Workers never call:
  - `va()` (use `QWLA_Va`);
  - `Com_Printf` (leave a note, section 12);
  - `Cbuf_*` or `Cvar_*`;
  - `Q_malloc` and friends (section 10).

  They never read `curtime` or any other main-thread global either. Pass
  in what they need, and hand back results under a lock.
- **Every shared variable has one lock, named beside it in a comment.** It
  is read and written under that lock, every time, reads included.
  - Locks are created once, up front, on the main thread, and checked. A
    failure disables the feature that needs the lock; it never "carries
    on unlocked".
  - When two locks nest, the order is written down and never reversed.
- **`volatile` is not synchronisation.** Use the lock or `SDL_atomic_t`.
  `volatile` is only for a signal flag (`sig_atomic_t`) or a local that
  must survive `setjmp`.
- **Hold a lock briefly.** No I/O, no GPU work and no long copies under a
  lock the workers need. Mark the slot busy (`SLOT_UPLOADING`), release
  the lock, do the work, take the lock again.
- **Work that outlives its asker checks it still matters.** A job stamps
  the generation it was made for (a cache slot's `edits`, the account's
  `qwla_session_gen`) and drops its answer when that has moved.
- **Static buffers.**
  - A function with a `static` buffer is main-thread only, and says so.
  - The one exception is a single-flight job: at most one runs at a time,
    guarded by a named busy flag under the lock, and the comment on the
    buffer names that flag.
- **Non-reentrant C library calls.**
  - `strtok` is banned everywhere; use a manual split.
  - Off the main thread: never `strerror`, `gmtime` / `localtime` /
    `ctime` / `asctime`, `rand`, `inet_ntoa`, `gethostbyname`, or the
    engine's ring-buffer helpers.
  - The environment (`_putenv`, `unsetenv`) changes only during init,
    before the pools start.
- **Condition variables** are waited on in a loop that rechecks the
  predicate: wakeups can be spurious.
- **Library callbacks** (curl's write and header callbacks, SDL audio) run
  on the library's thread. They take no engine lock, never log, and touch
  only the state handed to them.

## 17. Clean code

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
- **Queries don't change state.** A getter that also fetches is named for
  it (`QWLA_CacheWant`).
- **No magic numbers.** A value that means something gets a name:
  - a `#define` beside the code that uses it, with a comment saying what it
    is;
  - a token in `qwl_ui.h` for a colour or a shared size.

  Derive what's derived (`HIT_X0 + X_MAX - 1`, never `+47`).
- **Nothing builds strings, copies or measures what it won't use.**
- **Consistency beats preference.** Match the surrounding code's style,
  naming and comment density, even where you'd do it differently.
- **Leave it better, in scope.** Fix a stale comment or a missed `static`
  you touch, but keep unrelated rewrites out of a focused change.
- **Retiring something** (a cvar, a command, an export, an asset):
  - A saved cvar (`CVAR_ARCHIVE`) lives on in players' configs. Keep the
    old name as an alias for a release, then delete it.
  - Everything else is deleted in the commit that replaces it (section 23).

## 18. Comments and documentation

- **Every file starts with what it is:** the unit, what it owns, and where
  its siblings are.
- **Document public functions at their declaration** in the header, and
  static functions above the definition, when longer than ~15 lines or
  not obvious from the name. The comment says:
  - what the function does and returns;
  - the contract (section 3): ownership, lifetime, thread, bad input.
- **Say what and why, not how.** A value's comment says what it means
  (`// seconds the browser gets`). A tricky line's comment says why it's
  that way. Don't narrate what the code plainly does.
- **Terse, in the codebase's voice.** Short descriptive phrases, the way
  the existing headers read.
- **A change updates every comment and doc it makes wrong:** headers,
  section titles, QWLEAGUE.md, and this file. A stale comment is a bug.
- **No commented-out code, no `#if 0`, no `TODO` / `FIXME`.** Track open
  work in the issue tracker, not the source.

## 19. Performance

The client draws every frame, so per-frame cost is the budget. Be smooth by
construction, not by optimisation later.

- **Nothing loads on the frame that draws it.** Pictures go through
  `UI_Pic` & co and models through `UI_Model`; both load in the background.
  A page warms what it'll need from its `prefetch` hook. Sounds are
  precached at start, not on first play.
- **Per frame:**
  - no allocations;
  - no snapshot copies;
  - no O(n²) over a list (compute a day key once per row, not a date
    string per comparison);
  - nothing recomputed that only changes when its inputs do.

  Cache it, keyed on what it depends on (`gen`, the size, the scale).
- **Budget long work across frames.** Uploads go a band at a time within
  2 ms, glyphs within a per-frame budget.
- **Measure before optimising,** with a profiler (`perf` on the Linux
  build, or the engine's frame timings), not by guessing. Per-frame
  allocations show with `developer 1`. Clear code that's fast enough beats
  clever code.

## 20. Portability

- **Windows (mingw, 64-bit) is the target**, and the code builds for Linux
  too.
- **Keep platform code in one place,** behind `#ifdef _WIN32` with the other
  branch beside it, never scattered through logic.
- **Use the OS's facilities** for crypto, randomness and processes.
- **Never assume** endianness, alignment, struct padding, or the layout of
  `color_t`. Read and write file and wire formats byte by byte (shifts,
  `memcpy`).
- **Never write a struct to disk or the wire with `fwrite` / `memcpy`.**
  Serialise field by field. No `#pragma pack` or bitfields in anything
  persisted, shared across the exe / DLL line, or sent.
- **`long` is 32-bit on Win64.**
  - Print a `size_t` with `%u` after bounding it to `unsigned`, or with
    `PRIu64` (from `<inttypes.h>`) after a cast to `uint64_t`.
  - Never cast a `size_t` to `unsigned long`.
  - mingw's printf needs `__USE_MINGW_ANSI_STDIO` for `%zu` and `%lld`.

## 21. The UI layer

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
  generated `qwl_theme.h`, or a new named token in `qwl_ui.h`. Tokens are
  defined nowhere else.
  - Rules over dark surfaces come in three weights: `COL_RULE_FAINT`,
    `COL_RULE`, `COL_RULE_STRONG`.
  - `UI_Line` applies the overall alpha itself; don't hand-carry it.
  - Cards and tiles are opaque. Dim with a colour filter, never alpha.
  - Information is never carried by colour alone: a side also has its
    position and label.
- **Layout.**
  - Use the constants `PAGE_BOTTOM`, `FOOT_H`, `BAR_H`, `SUBNAV_BOTTOM`
    and `WP()`, plus a page's own named `XX_*` defines.
  - Build a row from rect cuts (`RCutLeft` / `RCutTop` ...), not
    arithmetic.
  - New code sizes in `WP()` (`WP(x)` is `0.855x`). Converting old
    raw-unit code changes its size on screen, so do it only when that's
    meant.
- **Time: three clocks, each for one thing.**
  - **`UI_Now()`** for entrances and anything that eases: `x_t0 =
    UI_Now()`, then `ViewClock(x_t0)`. A stalled frame can't jump it, so an
    entrance still plays in full.
  - **`UI_AnimTime()`** for ambient loops (pulses, drifts, glints). The
    screenshot pass freezes it, so shots repeat.
  - **`curtime`** only for real waits on the engine's clock: a toast's
    life, a retry, an idle timeout, the frame's `dt`. Never an animation.
  - Ease with the frame's real `dt`, never a constant.
- **Live-reload state.**
  - Every file-scope variable in pages, screen and match is either
    `PERSIST`ed in its persist hook (where you are: a scroll, a selection,
    the open clan) or marked `TRANSIENT` (what drawing rebuilds: hit
    tables, caches, entrance clocks). Enforced.
  - A function-local `static` is only for a cache that function alone
    rebuilds (its copy of an API snapshot), or a ring of return buffers
    (`FmtDate`, `UI_Upper`). Either makes the function main-thread only,
    and its comment says so. UI state never hides in one.
- **Click ids.** A page numbers its regions from its own `QWL_HITS_*` base,
  derives each range's end from its named limit, and asserts the whole
  range stays under the next base. A new base goes in `qwl_menu.h`'s enum.
- **Scrolled lists** rely on the clip / `UI_HitBounds` for clickability,
  never `qwl_ui.inert` guards.
- **On screen:** no short accent stripes on cards, and no coloured top-edge
  lines on boxes.

## 22. The API client

- **Pages read snapshots; they never fetch.** Every read goes through a
  `QWL_API_*` getter backed by the keyed cache (`QWLA_CacheGet`).
  - A new read is a `QWLA_CACHE` kind, or `QWLA_CACHE_ME` if it belongs to
    the account. Never a hand-rolled cache with its own static buffer.
  - A cached type starts with the cache's head (`state`, `key`, `gen`);
    `QWLA_CACHE_KIND` checks it at compile time.
  - The getter copies only when the snapshot changed, so the caller keeps
    its copy (a `TRANSIENT` or function-local static) and calls the getter
    every frame. The account is `Me_Now()`, never `QWL_API_Me()` by value in
    draw code.
- **Local edits drop fetches in flight.** An optimistic change calls
  `QWLA_CacheEdited` and goes through `QWLA_Fire`, which holds the
  snapshot's refetch until the change is in.
- **Per-account state starts over when the account changes**
  (`QWLA_SessionChanged`), and a late answer from the previous account is
  dropped.
- **Bodies are built with jansson** (`json_pack` / `json_dumps`), never by
  `snprintf` into JSON. URL parts are encoded (`QWLA_UrlName`).
- **Every request says who it is:** the User-Agent is
  `QWLeague-Client/<version>`.

## 23. Builds, analysis, tests

**Builds and the check.**
- **Zero warnings** in our code, in all three builds: the exe (`ezquake`),
  the dev exe (`ezquake-hot`) and the DLL (`qwl_ui`). Upstream's own
  warnings aren't ours to fix.
- **Debug and release.**
  - Release is `-O3` with link-time optimisation.
  - The dev exe is built without LTO (it drops what the DLL calls) and is
    never shipped. The DLL is built at `-O1`.
  - `#ifdef QWL_HOT` is only for dev conveniences, each named in a
    comment.
- **Hardening (Release).**
  - `-fstack-protector-strong` (with `-lssp` on mingw) and
    `-D_FORTIFY_SOURCE=2`.
  - `--dynamicbase --nxcompat --high-entropy-va` set explicitly, so a
    toolchain change can't drop them.
  - Debug info is split off (`objcopy --only-keep-debug`) and kept with
    each shipped build, for crash triage.
- **`tools/qwl_dev.sh check`** runs before every commit. Fix the cause a
  rule names; never add to its allowlist to get past it.
  - **It fails on:**
    - warnings under the strict set (section 8);
    - `strcpy` / `strcat` / `sprintf` / `vsprintf` / `gets`;
    - a header-declared function nothing calls;
    - a colour literal (`RGBA_TO_COLOR(<number>…)`, `QWL_RGB(0x…)`, a local
      `#define *HEX* 0x…`) on a changed line (`--all` for every line);
    - an `*_t0` timed on `curtime`;
    - a common synchronous load in UI code;
    - `SDL_CreateThread` outside the pool and loaders;
    - page state neither `PERSIST`ed nor `TRANSIENT`.
  - **It warns on** a header export only its own file uses, and on baked
    art no string names. Don't add a warning; the ones it prints today are
    debt.
- **What the check can't see is still the rule.** That's most of this file:
  structure, contracts, size, integers, memory, errors, input, text, files,
  sockets, threads, duplication, comments, dead code.

**Static analysis.** A change to a parser, a buffer, a lock, a socket, or
anything sized from outside also gets `cppcheck` over the files it
touched:

```sh
cppcheck --std=c99 --platform=win64 --enable=warning,style,performance,portability \
    --library=windows,sdl,libcurl --inline-suppr --error-exitcode=1 \
    -D_WIN32 -DRENDERER_OPTION_MODERN_OPENGL -DEZ_FREETYPE_SUPPORT \
    -Isrc -Isrc/qwleague/{screen,match,ui,engine,engine/api,generated} <files>
```

Install it with `sudo apt install cppcheck`. Fix what it finds, or
suppress one finding inline with a comment saying why it's wrong. Engine
and parser changes also pass `gcc -fanalyzer` on the files touched.

**Sanitizers.** mingw's GCC has no AddressSanitizer, so run sanitizers on
code built natively on Linux:
- **Memory and undefined behaviour:**
  `-fsanitize=address,undefined,float-cast-overflow,float-divide-by-zero
  -fno-sanitize-recover=all`. The float checks aren't part of
  `undefined`.
- **Data races:** a separate `-fsanitize=thread` build for the pools, the
  API client, the loaders and voice.
- **Windows-only code:** Dr. Memory.

**Tests.**
- **Code that can run on its own is tested on its own,** in a harness under
  `tools/` built natively with warnings on and the sanitizers above.
  Voice's jitter buffer and mic have `tools/voice/qwl_voice_test.c`; run it
  when voice changes.
- **Pure code gets known-answer tests when it's written:** a parser
  (fixtures captured from the real API), a codec, a hash, base64, a date
  key. A crypto primitive is checked against its standard's vectors.
- **A parser of outside data** (JSON snapshots, `.md3` / `.mdl`, demos, the
  loopback's request parser, voice packets) is also fed truncated,
  oversized and garbage input. It must refuse them without reading out of
  bounds. A fuzzing harness (libFuzzer / AFL++) runs at least 10 minutes
  after a change to such a parser, and its corpus is committed.
- **A bug fixed gets the test that would have caught it,** wherever it can
  run on its own.

**Dead code is deleted, not silenced.**
- Don't `(void)x` an unused local. `(void)p` is only for a parameter a
  callback's signature requires.
- A redesign removes what it replaced, in the same commit: the functions,
  header lines, enum values, hit ids, console commands, assets in
  `tools/qwl_assets.py`, and the words in comments.
- Before deleting an export, grep all of `src/`, since upstream may call
  it. Before deleting art, remember that names built at run time are
  invisible to the art warning.

## 24. Before a commit

1. The full build is warning-free in our code, and `tools/qwl_dev.sh
   check` has 0 failures and no new warnings.
2. Re-read the diff against this file, especially what nothing checks:
   - a file, function or header that outgrew its seam;
   - nesting over three, more than five parameters;
   - a new global, or one made visible to another file;
   - a contract (return, NULL, ownership, thread) not stated;
   - a pointer kept across the exe / DLL line;
   - a table that fills silently;
   - an allocation without an owner, or the wrong allocator;
   - an integer narrowed or multiplied unchecked;
   - a float divided by something that can be zero, or not `isfinite`'d;
   - outside data reaching an index, a path, a command, a header or a
     format string;
   - `atoi` / `sscanf` on outside data;
   - UTF-8 and Quake bytes mixed;
   - an unchecked return (I/O, `send`, `fclose`, `snprintf`);
   - worker code touching the engine;
   - a second copy of a helper;
   - a magic number;
   - a stale comment;
   - leftovers of what the change replaced.
3. Touched a parser, a buffer, a lock or a socket? Run `cppcheck` (and
   `-fanalyzer`) over those files, and the harness under sanitizers if it
   has one.
4. Changed a struct both sides read? Rebuild the exe and the DLL together.
5. Changed what's on screen? Shot-check that page.
6. QWLEAGUE.md (file table, upstream hooks) and this file are still true.
   A rule you broke on purpose, or found broken, is added to section 25.
7. Fetch, rebase on `origin/qwleague-ui`, rebuild, check, push. Never
   force-push.

## 25. Known debt

These break a rule above and stay until they're next touched. Fix one when
you're in it and delete its line; never add to the list without a reason.
Counts are as of this file's last edit.

**Tooling**
- **Nothing automates most of section 23.** There's no CI, no fuzzing
  harness, no sanitizer or `cppcheck` run, no Linux sanitizer build of the
  client, and no `qwl_dev.sh test` that runs the harnesses.
- **The voice harness** is built with mingw and `-w`, and covers the jitter
  buffer and mic only. The wire code (`qwl_voice_net.c`) has only a probe
  that needs a live relay.
- **No format checking** on `Com_Printf`, `va`, `QWLA_Va` or `AuthSay`:
  none carries the printf attribute, so `-Werror=format` checks none of
  their calls.
- **The check's strict pass runs syntax-only on the Release mingw
  configuration,** so warnings that need optimisation don't fire, and the
  `QWL_HOT` and Linux branches aren't compiled by it.
- **Warnings off** in the build (`parentheses`, `misleading-indentation`,
  `format-truncation`, `strict-aliasing`) and in the check (`sign-compare`).
- **Hardening is partial.** There's no `-fstack-protector-strong` or
  `_FORTIFY_SOURCE`. ASLR / DEP come only from the linker's defaults (set
  today, but not explicit). No symbols are kept for crash triage.
- **The SHA-256 in `qwl_api_auth.c`'s** known-answer tests ran once in a
  scratch harness; they aren't kept in `tools/`.

**Structure and size**
- **Big files:**
  - `engine/qwl_model3d.c` (~1270 lines) mixes parsing `.md3` / `.mdl` with
    drawing; split it into a loader and a renderer.
  - `engine/api/qwl_api.h` (~900), `screen/qwl_menu.h` (~580) and
    `ui/qwl_ui.h` (~550) are past the header size; split each by area
    behind its one header.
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
- **`qwl_model3d.c`'s style:**
  - the star on the type (`byte* p`);
  - static functions and variables wearing the shared `QWLM_` / `qwlm_`
    prefix.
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
- **Engine globals the DLL reads beyond section 4's list:**
  - `extern int menuwidth, menuheight` (`ui/qwl_ui.c`);
  - a block-scope `extern cvar_t scr_scaleMenu` (`qwl_screen.c`);
  - `keybindings` (the setup pages).

**Memory, threads, errors**
- **`Q_malloc` / `Q_calloc` on workers:**
  - `KCache_Job`, `SetNick_Job`, `Buy_Job` and `Equip_Job` (API);
  - `Resolve_Job` (clips);
  - `DecodeFrame` (stream);
  - the model parsers (a file buffer up to 1 GB).
- **Plain `memset` wipes** of secrets in `qwl_api.c` and `qwl_api_auth.c`.
- **Locks:**
  - `qwl_clip.c`'s mutex is made lazily in `QWL_Clip_Play`;
  - curl's share locks (`share_locks`, `qwl_api.c`) aren't checked;
  - the API carries on unlocked when its mutex fails.
- **`volatile` as synchronisation:** `cancel_gen` (`qwl_clip.c`) is read by
  workers without the lock.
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
- **Sounds load on first play:** `UI_Sound` calls `S_PrecacheSound`
  as it plays, not at start, so the first play of each can stall a
  frame.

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
  session file go into the `Cookie` / `X-CSRF-Token` headers without the
  header allowlist (`qwl_api.c`), and an over-long one is cut by
  `strlcpy` rather than refused.
- **Console `atoi` / `atof` not yet audited:** about 45 calls on console
  arguments and cvars (the screen, notify, voice and the setup pages). It
  isn't checked that each result is clamped.
- **`streams.txt` parsing** (`qwl_stream.c`) opens the file in text mode
  and reads its lines with `sscanf`.
- **`strtok`** in `qwl_match_servers.c` and `qwl_page_tourn.c`.
- **Calendar days** computed as `time(NULL) + i * 86400` in
  `qwl_page_schedule.c`.
- **Clip downloads' User-Agent** (`QWLeague-Client`, `qwl_clip.c`) carries
  no version. The API's does.
- **The session file** isn't created owner-only on POSIX.

**Style, headers, logging**
- **`WIN32_LEAN_AND_MEAN`** is defined nowhere, though `windows.h` is
  included by `qwl_hot.c`, `qwl_voice_net.c`, `qwl_api.c` and
  `qwl_api_auth.c`.
- **Include order:** `qwl_config.c`, `qwl_voice.c`, `qwl_voice_net.c`,
  `qwl_voice_worker.c` and `qwl_voice_hud.c` put system headers before
  `quakedef.h`. `qwl_voice_jitter.c` and `qwl_voice_mic.c` include no
  engine header at all, since they're also built in the test harness;
  that's allowed.
- **`qwl_hot.c`:**
  - its `Log` is printf-like with no format attribute;
  - it casts a `size_t` to `unsigned long` for `%lu`;
  - it opens its log in text mode.
- **`PAGE_FMT`** (the OAuth loopback page, `qwl_api_auth.c`) is a format
  string held in a `const char *`, so `-Wformat` can't see it.
- **`curtime` driving motion:** a `sin(curtime)` in `qwl_match_state.c`
  and in the mocks, and the replay controls' fade (`qwl_page_replay.c`).
- **Ring-buffer functions** (`FmtThousands`, `FmtDate`, `Fr_Mode`,
  `MrTeamLabel` and others) don't say "main thread" in their comments.
- **A problem line under the player's prefix:** "QWLeague: no API lock"
  (`qwl_api.c`).
- **`UI_Sound`** wears the framework's `UI_` prefix but lives in
  `screen/qwl_menu_common.c`.
