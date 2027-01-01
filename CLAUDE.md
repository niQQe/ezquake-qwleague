# QWLeague client — CLAUDE.md

The QWLeague game client is an ezQuake fork. Our own code is under
`src/qwleague/`, plus `src/glsl/qwl_*` and `glc_qwl_world_gamma.*`.
`src/rnnoise/` is vendored third-party code, and everything else in `src/`
is upstream ezQuake. The backend is the qwleague repo (`~/qwleague` in
WSL).

The bar for every change is **code a senior C developer would sign off on
for production.**

| File | What's in it |
|---|---|
| [docs/c-standard.md](docs/c-standard.md) | The full C standard: structure, contracts, size, names, formatting, the language, integers and floats, memory, errors, logging, security, text and time, files and sockets, threads, clean code, comments, performance, portability, the UI and API rules, builds and tests. |
| [docs/known-debt.md](docs/known-debt.md) | Where today's code breaks a rule. Fix a line when you're in that code; add one when you find a violation that isn't listed. |
| [QWLEAGUE.md](QWLEAGUE.md) | The architecture: layers, folders, the page interface, loading, live reload, cvars and commands. |

## Working in this repo
- **Upstream ezQuake.** Our changes to upstream files are hooks:
  - a call into our code;
  - a registration;
  - an entry point the renderer needs.

  Each is marked with a `QWLeague` comment where it sits and listed in
  QWLEAGUE.md's *What is in the fork*. Never reformat, rename or tidy
  upstream code. An upstream behaviour change is a decision: ask first,
  then list it with its reason.
- **Our files outside `src/qwleague/`** (`glc_qwl_world_gamma.*`,
  `src/glsl/qwl_*`) follow the standard too. The check doesn't compile them,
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
    it in. It, `hot`, `watch` and `install` also copy the committed art
    (`assets/qwleague`) into the game folder's `qwleague/`, so art a pull
    brought shows up (`qwl_reload` for art already on screen).
  - `hot` / `build` rebuild the exe; only needed when engine code changed
    (`engine/`, `qwl_api.h`'s structs, an engine struct the DLL reads).
  - `check` runs the review checks (`cppcheck` among them).
  - `test` runs the tests: our engine units built natively with the
    sanitizers, the API's cache under the thread sanitizer, fuzzing
    (`tools/tests/`). CI runs both on every pull request and
    push to `dev`
    (`.github/workflows/client.yml`); a red run is fixed before the next
    push.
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
    files (`CMakeLists.txt`, the big headers and their parts), one
    sectioned commit beats several that don't build.
  - Message: `type(scope): what changed`, where type is `feat`, `fix`,
    `refactor`, `docs`, `chore`, `art` or `build`. The body says why, and
    what a reader must know: a struct shared by the exe and DLL changed, a
    rebuild is needed, something is visible on screen.
  - Large binary art goes in its own `art(...)` commit.
  - Never commit build outputs, sessions (`qwleague_session.bin` / `.json`),
    approved shots, or `.part` / `.tmp` files.
- **Review.** A change to threads, a parser of outside data, security, the
  exe / DLL line or an upstream hook gets a second reader before it's
  pushed.
- **Branches,** as on the web: `dev` is where work lands (shared, the
  default); `master` is what players get, moved only by merging `dev` into
  it, never committed on directly.
- **Pushing.** `git fetch`, rebase on `origin/dev`, rebuild, check, then
  push. Never force-push. Never push to `upstream` (QW-Group). Into `dev` and
  `master` only the owner pushes directly; everyone else opens a pull
  request, which the owner approves (`.github/CODEOWNERS`) and CI must pass.
- **Written for anyone to read.** The repo is meant to be public: nothing in
  code, comments, commits, issues or pull requests that shouldn't be (keys,
  players' private data, unreleased plans). Describe a design by what it does,
  never by another game it resembles.
- **Never `git checkout -- <file>`** to undo an experiment in a file with
  other uncommitted work: it wipes that too. Undo by hand.

**For Claude sessions:**
- Don't launch the client unless asked. No `hot`, no full screenshot pass:
  a fullscreen pass takes over the keyboard and cursor. To see a change,
  shot-check only that page: `QWL_SHOT_ONLY=<page> tools/qwl_dev.sh
  shotcheck`.
- "Review and commit" means every uncommitted change in the tree, not just
  this session's.
- Before saying a change is done, go through CLAUDE.md's *Before a commit* against the diff.
  Don't wait to be asked.

## The rules that bite most

The whole standard is in [docs/c-standard.md](docs/c-standard.md): **read it
before writing or reviewing C in this repo.** These are the rules broken
most often here, each with its section.

- **Structure** [§1](docs/c-standard.md#1-structure-units-layers-headers):
  - `static` by default; a header carries only what another file uses.
  - Layers only call down. A shared helper's home is the file of its
    concern, never a "common" grab-bag.
- **Size** [§4](docs/c-standard.md#4-size-files-functions-nesting): split a file past
  ~1000 lines at its seam; look for a function's parts past ~50 lines;
  nest at most 3; take at most 5 parameters (else a struct); keep lines
  within 140 columns at tab width 4.
- **Contracts** [§2](docs/c-standard.md#2-interfaces-and-contracts): one return
  convention per function; outputs last as `(dst, n)`; every pointer
  non-NULL unless commented; the declaration's comment says ownership,
  thread and bad input; no flag arguments (a `qbool` that switches what a
  function does means two functions).
- **The exe / DLL line** [§3](docs/c-standard.md#3-the-exe--dll-line-and-live-reload): the
  exe never keeps a pointer into the DLL; persisted state is plain data;
  change a shared struct and you rebuild both.
- **Integers and floats** [§8](docs/c-standard.md#8-integers-and-floating-point):
  - check a size multiplication before using it;
  - narrow an integer only after a range check;
  - guard every division that can be by zero, and `isfinite` every float
    from outside.
- **Memory** [§9](docs/c-standard.md#9-memory-and-resources):
  - fixed tables that call `QWL_TableFull` when full;
  - one owner per allocation, freeing on every path;
  - `malloc` on workers and for outside sizes (`Q_malloc` ends the game);
  - bounded strings only; secrets wiped with `SecureZeroMemory` /
    `explicit_bzero`.
- **Errors** [§10](docs/c-standard.md#10-errors-and-failure): check every return that can
  fail; report up and decide (and log) once; no stuck states; no made-up
  data.
- **Untrusted input** [§12](docs/c-standard.md#12-untrusted-input-and-security):
  - validate once at the parser;
  - allowlist anything that reaches a path, command, URL or header;
  - never a shell, never outside data as a format string;
  - https only, with the API host checked.
- **Text and time** [§13](docs/c-standard.md#13-text-numbers-time-locale):
  - UTF-8 (the API) and Quake bytes (nicks, tags) never mix;
  - `strtol` / `strtod`, not `atoi`, on network and file data;
  - monotonic clocks for durations.
- **Files and sockets** [§14](docs/c-standard.md#14-files-sockets-processes):
  - binary mode;
  - atomic replace through `.tmp`;
  - loop partial sends;
  - `SIGPIPE` ignored on POSIX.
- **Threads** [§15](docs/c-standard.md#15-threads):
  - work goes to the pools;
  - workers never touch the engine (`Com_Printf`, `va`, `Cbuf`, `Q_malloc`,
    `curtime`);
  - one named lock per shared variable;
  - no `volatile` for sync, no `strtok`.
- **Clean code** [§16](docs/c-standard.md#16-clean-code): one copy of every rule, moved to
  its home now; early returns; no magic numbers.
- **The UI** [§20](docs/c-standard.md#20-the-ui-layer):
  - shared widgets before hand-rolling;
  - colours as tokens;
  - `UI_Now()` for entrances, `UI_AnimTime()` for loops, `curtime` only for
    real waits;
  - file-scope state `PERSIST`ed or `TRANSIENT`.
- **The API client** [§21](docs/c-standard.md#21-the-api-client): pages read snapshots
  through the keyed cache; edits through `QWLA_Fire`; per-account state
  resets on account change.
- **Dead code and comments** [§17](docs/c-standard.md#17-comments-and-documentation),
  [§22](docs/c-standard.md#22-builds-analysis-tests):
  - delete, don't silence;
  - a redesign removes what it replaced;
  - a stale comment is a bug;
  - no `TODO` / `#if 0`.

## Before a commit
1. The full build is warning-free in our code, and `tools/qwl_dev.sh
   check` has 0 failures and no new warnings.
2. Re-read the diff against [docs/c-standard.md](docs/c-standard.md),
   especially what nothing checks (the check fails on some of these now:
   nesting, parameters, long lines, silent tables, JSON narrowing, `sscanf`,
   format strings, workers touching the engine; c-standard §22 lists them;
   the rest are still on you):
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
3. `tools/qwl_dev.sh test` passes. Touched a parser? Its tests and fuzz
   target cover the change (a new parser gets both). Touched engine code
   or a parser? Run `gcc -fanalyzer` over the files touched.
4. Changed a struct both sides read? Rebuild the exe and the DLL together.
5. Changed what's on screen? Shot-check that page.
6. QWLEAGUE.md (file table, upstream hooks), this file and the standard
   are still true.
   A rule you broke on purpose, or found broken, is added to [docs/known-debt.md](docs/known-debt.md).
7. Fetch, rebase on `origin/dev`, rebuild, check, push (a pull
   request, unless you're the owner). Never force-push.
