---
name: qwl-review
description: Pre-commit review of the QWLeague client fork (D:\hobby\ezquake-qwleague) — every uncommitted change checked and fixed against the fork's C standard (structure, contracts, memory, reuse, errors, input, threads, UI and API rules, conventions, code quality) so it passes for a senior C developer, then the full build, check and tests. Use when the user says review, "pass a senior C developer", "check the code", or before any client commit. Args: "commit" also commits; "push" also commits and pushes.
---

# QWLeague client — pre-commit review

The bar: **code a senior C developer would sign off on for production.** This
is not a list of findings. Find the problems and fix them, then prove the
tree builds and passes.

The fork is at `/mnt/d/hobby/ezquake-qwleague` (branch `qwleague-ui`, shared
with Javve). Run everything from there.

## 1. Load the rules (always, even if you think you know them)
Read these in full before you look at any code:
- `CLAUDE.md`: the working loop, *The rules that bite most*, and *Before a commit*.
- `docs/c-standard.md`: the whole standard, §1–§22.
- `docs/known-debt.md`: what's already known. Don't re-report it. Fix a debt
  line when the diff touches that code.
- `QWLEAGUE.md`: only when the diff adds a file or an upstream hook, or
  changes the exe / DLL line.

## 2. Scope
- `git fetch`, then `git log --oneline HEAD..origin/qwleague-ui`. Note
  incoming commits; don't review them as ours.
- In scope: **every uncommitted change in the tree** (`git status`,
  `git diff`, untracked `.c` / `.h`), not just this session's. Read each
  changed function whole, plus its callers when a contract changed.

## 3. Review, by axis
Go through each changed file along every axis. Cite the standard's section
for anything you change.
1. **Structure** (§1, §4): `static` by default; headers carry only what other
   files use; layers call down only; a helper lives in the file of its
   concern. Files past ~1000 lines get split at the seam (if that would touch
   `CMakeLists.txt` mid-iteration, add a known-debt line instead). Functions
   past ~50 lines get split into parts; nesting at most 3; at most 5
   parameters; no flag arguments; lines within 140 columns.
2. **Contracts** (§2): one return convention; outputs last as `(dst, n)`;
   the declaration comment states NULL, ownership, thread and bad input.
3. **The exe / DLL line** (§3): no pointer kept into the DLL; persisted state
   is plain data; a shared struct changed means both get rebuilt.
4. **Integers and floats** (§8): size multiplications checked; narrowing
   only after a range check; every division guarded; outside floats checked
   with `isfinite`.
5. **Memory** (§9): one owner per allocation, freed on every path; the right
   allocator (`malloc` on workers and for outside sizes); fixed tables call
   `QWL_TableFull`; bounded strings only; secrets wiped.
6. **Errors** (§10): every fallible return checked (I/O, `send`, `fclose`,
   `snprintf`); failures reported up and logged once; no stuck states; no
   made-up data.
7. **Untrusted input and security** (§12–§14): validated once at the parser;
   allowlists for paths, commands, URLs and headers; no outside data as a
   format string; `strtol` / `strtod`, never `atoi` / `sscanf`, on outside
   data; UTF-8 and Quake bytes never mixed; binary mode; atomic replace via
   `.tmp`.
8. **Threads** (§15): workers never touch the engine (`Com_Printf`, `va`,
   `Cbuf`, `Q_malloc`, `curtime`); one named lock per shared variable.
9. **Reuse and clean code** (§16): shared widgets before hand-rolled ones;
   no second copy of a helper (search `ui/`, `screen/qwl_menu_common.c` and
   the page's siblings); early returns; no magic numbers (named, or
   commented where the house style allows).
10. **Comments and dead code** (§17, §22): the redesign removes what it
    replaced; no stale comments; no `TODO` or `#if 0`; delete, don't silence.
    File-header comments still describe the file.
11. **UI and API** (§20, §21): colours as tokens; `UI_Now()` for entrances,
    `UI_AnimTime()` for loops; file-scope state `PERSIST`ed or `TRANSIENT`;
    pages read snapshots through the keyed cache; edits via `QWLA_Fire`.
    Client look rules: cards fully opaque (no alpha dimming); no short accent
    stripes; no coloured top-edge lines.
12. **Conventions and quality**: names, comment voice and density, and
    formatting match the surrounding code. Readable at a glance.

Fix every finding in place. When a fix would change behaviour the user can
see, or would be large, ask first. Something deliberately left goes into
`docs/known-debt.md` in the same change.

## 4. Prove it
In order, and don't stop at the first failure: fix it and rerun.
1. The full build: `cmake --build --preset mingw64-x64-cross-release
   --target ezquake ezquake-hot qwl_ui`. Name all three: the dev exe and the
   DLL are `EXCLUDE_FROM_ALL`, so the preset alone builds only `ezquake`, and
   CI builds all three. Our code must build without warnings.
2. `tools/qwl_dev.sh check`: 0 failures, no new warnings.
3. `tools/qwl_dev.sh test`. A touched parser needs its tests and fuzz target
   to cover the change. Touched engine or parser code: run `gcc -fanalyzer`
   over those files.
4. Re-read the final diff once against CLAUDE.md's *Before a commit* list.
5. Check that `QWLEAGUE.md`, `CLAUDE.md` and the standard are still true.

**Never launch the client** (no `hot`, no `shot`, no `shotcheck`) unless the
user asks. Say which screens changed so they can look.

## 5. Report, then commit only if asked
Report briefly:
- what you fixed, by axis;
- what went to known-debt;
- build, check and test results;
- incoming commits on origin.

Then:
- No arg: stop. Offer to commit.
- `commit`: one commit per logical step, `type(scope): what changed`, the
  body saying why. Large art goes in its own `art(...)` commit. Never commit
  build outputs, sessions or shots.
- `push`: commit as above, then `git fetch`, rebase on
  `origin/qwleague-ui`, rebuild, check, fetch again and push. Never
  force-push.
