#!/usr/bin/env python3
"""The client code's review checks, run before every commit (tools/qwl_dev.sh
check). Fails on what can be checked exactly; warns on what can only be
guessed at.

  python3 tools/qwl_check.py          # the change (git diff HEAD) for the diff rules
  python3 tools/qwl_check.py --all    # ...and every line, for the debt

The change is the working tree against HEAD, or against $QWL_CHECK_BASE
when it's set (CI: the commit before the push). Upstream's code a merge
brought in isn't part of it (needs the upstream remote); what the merge
wrote itself is, and so is a branch of ours merged in.

Fails on:
  strict      our sources compiled with stricter warnings than the build's
              (-Wshadow, -Wdeclaration-after-statement, -Wmissing-prototypes,
              ...): any warning
  strings     an unbounded string call (strcpy, strcat, sprintf, vsprintf, gets)
  exports     a function a qwl header declares that nothing calls
  colours     a colour literal (RGBA_TO_COLOR(<number>, ...), QWL_RGB(0x...) other
              than white or black, or a local #define naming a hex colour)
              on a line the change adds, outside the token headers — with
              --all, on any line
  smooth      what stalls a frame or eats an entrance (QWLEAGUE.md, "Loading"):
              an entrance clock (a *_t0) on curtime instead of UI_Now(); a
              file or image loaded in a page / the screen / the UI layer
              outside the loaders; a thread made anywhere but the workers
              QWL_Host_Init starts (and the few that predate the rule)
  cppcheck    a cppcheck finding (warning, style, performance, portability)
              in a file the change touches — with --all, in every file of
              ours. Its configuration is the build's (win64, _WIN32, the
              renderer and AVIF on). Suppress a false one inline with
              `// cppcheck-suppress <id> ; why` on the line before.
  nesting     a function of ours (a .c the change touches; with --all, every
              one) whose body nests braces past three deep (c-standard §4:
              an early return, a continue or a helper instead); initialisers'
              braces aren't nesting
  analyzer    a gcc -fanalyzer finding in an engine file the tests build
              natively (tools/tests/run.sh's sources, the API's pings and
              voice, the voice wire) that the change touches — with --all,
              in every one. Built against the stub engine as the tests are.
  rules       what a pattern can see that the standard forbids, on the lines
              the change adds (--all: every line): narrowing JSON numbers,
              JSON bodies by snprintf, min/max/bound around a call, a table
              guard without QWL_TableFull, banned calls (sscanf, strtok,
              setlocale, system, alloca, assert, Sys_Error, ...), text-mode
              fopen, a format from a variable, long lines, too many
              parameters, long functions, a worker touching the engine,
              include order, WIN32_LEAN_AND_MEAN (c-standard.md §22 lists
              them). A deliberate exception: `// qwl-check: allow <rule> ;
              why` on the line or the one over it
  layers      a call, on a line the change adds (--all: any line), from one
              layer of the client into a function defined in a layer above it
              (c-standard.md §1's table, read from there); the engine side
              reaches the screen only through Menu_QWLeague_*. Calls only: a
              variable read across layers isn't seen (§1 keeps externs rare)
  markers     a change to upstream's code with no QWLeague marker on it or
              just above it (--all: every one since upstream/master)
  persist     a variable a page or the screen keeps at file scope that's
              neither in a persist hook (PERSIST) nor marked TRANSIENT: a live
              reload would silently drop it (qwl_menu.h)
  pinned      art or sound sources (qwl_release.py's PIN_SOURCES: tools/art,
              tools/sounds, assets/qwleague, misc/effects, misc/charsets, the bake, the sounds, the packer)
              changed since the last pin (release/pinned.from): what players
              download wouldn't have it. Bake, package, --pin, commit both

Warns on:
  analyzer    no native gcc / pkg-config with sdl2, jansson and opus: the
              analyzer pass skipped
  static      a function a qwl header declares that only the file defining
              it uses (and no macro of its header): it belongs static there
  art         an asset the baker makes (tools/qwl_assets.py) that no string in
              the client names; names built at run time can't always be seen,
              so check before deleting one
"""

import concurrent.futures
import glob
import os
import re
import shlex
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, 'build-mingw64-x64-cross')
QWL = os.path.join(ROOT, 'src', 'qwleague')   # all of ours (QWLEAGUE.md, "What is in the fork")
OURS = sorted(glob.glob(os.path.join(QWL, '**', 'qwl_*.c'), recursive=True))
HEADERS = sorted(os.path.relpath(h, QWL) for h in glob.glob(os.path.join(QWL, '**', 'qwl_*.h'), recursive=True)
                 if os.sep + 'generated' + os.sep not in h)   # every header of ours the tools don't write
TOKEN_HEADERS = ('qwl_ui.h', 'qwl_ui_tokens.h', 'qwl_theme.h')   # where colours are named
STRICT = ['-Wextra', '-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-missing-field-initializers',
          '-Wshadow', '-Wdeclaration-after-statement', '-Wmissing-prototypes', '-Wpointer-arith',
          '-Wfloat-conversion']   # (a double into a float unsaid: a time, a cos() in float maths; §8)
BASE = os.environ.get('QWL_CHECK_BASE') or 'HEAD'   # what "the change" is measured from
CPPCHECK = ['--std=c99', '--platform=win64', '--enable=warning,style,performance,portability',
            '--library=windows,sdl,libcurl', '--inline-suppr', '-q', '-j8',
            '--template={file}:{line}: {severity}: {id}: {message}',
            '-D_WIN32', '-DRENDERER_OPTION_MODERN_OPENGL', '-DEZ_FREETYPE_SUPPORT', '-DQWL_HAVE_AVIF',
            '--suppress=variableScope',   # it asks for declarations in the narrowest block; we keep them at a block's top (c-standard.md §7)
            '--suppress=strdupCalled',    # it asks for Windows' _strdup; ours is portable
            '-Isrc'] + ['-Isrc/qwleague/' + d for d in ('screen', 'match', 'ui', 'engine', 'engine/api', 'generated')]
COLOUR = re.compile(r'RGBA_TO_COLOR\(\s*(?:0x[0-9a-fA-F]+|\d+)\s*,|QWL_RGB\(0x(?!ffffff\b|000000\b)[0-9a-fA-F]{6}\b'   # a colour from data (RGBA_TO_COLOR(v[0], ...)) isn't one
                    r'|^\s*#define\s+\w*HEX\w*\s+\(?0x[0-9a-fA-F]{6}\b')                                        # ...nor a token named outside the token headers
UNBOUNDED = re.compile(r'\b(strcpy|strcat|sprintf|vsprintf|gets)\s*\(')

def rel(p):
    return os.path.relpath(p, ROOT)

def read(p):
    with open(p, encoding='utf-8', errors='replace') as f:
        return f.read()

def strip_c(text):
    """The code without comments and character literals (a '"' would throw the
    string matching off), lines kept where they were."""
    text = re.sub(r"'(\\.|[^'\\\n])'", "' '", text)
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)

# ---------------------------------------------------------------------------

def check_strict():
    """Our sources through the build's own compile line, plus STRICT."""
    try:
        cmds = subprocess.run(['ninja', '-C', BUILD, '-f', 'build-Release.ninja', '-t', 'commands'],
                              capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        return ['strict: no build to take the compile line from (%s): run tools/qwl_dev.sh build first' % e]
    line = next((l for l in cmds.splitlines() if '/Release/src/qwleague/pages/qwl_page_home.c.obj -c' in l), None)
    if not line:
        return ['strict: the build has no compile line for src/qwleague/pages/qwl_page_home.c']
    base = shlex.split(re.sub(r' -MD -MT .*$', '', line).replace(' -flto -fno-fat-lto-objects', '')) + ['-fsyntax-only'] + STRICT
    def one(src):
        r = subprocess.run(base + [src], capture_output=True, text=True)
        lines = read(src).split('\n')
        def isfinite_artefact(l):   # (mingw's isfinite() converts its argument to float in a branch it doesn't take)
            m = re.match(r'[^:]+:(\d+):', l.replace(ROOT + '/', ''))
            return '-Wfloat-conversion' in l and m and 'isfinite(' in lines[int(m.group(1)) - 1]
        return ['strict: ' + l.replace(ROOT + '/', '') for l in r.stderr.splitlines()
                if ('warning:' in l or 'error:' in l) and not isfinite_artefact(l)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:   # one at a time over the mount takes minutes
        return [l for got in pool.map(one, OURS) for l in got]

def check_strings():
    out = []
    for src in OURS:
        for n, l in enumerate(strip_c(read(src)).splitlines(), 1):
            m = UNBOUNDED.search(l)
            if m: out.append('strings: %s:%d: %s( — use snprintf / strlcpy / strlcat' % (rel(src), n, m.group(1)))
    return out

def check_exports():
    """Functions a qwl header declares that appear nowhere but their
    declaration and definition (fails), or only in the file that defines
    them (warns: it belongs static there)."""
    code = {p: strip_c(read(p)) for p in glob.glob(os.path.join(ROOT, 'src', '**', '*.[ch]'), recursive=True)}
    # (what the tests reach in by is used)
    code.update({p: strip_c(read(p)) for p in glob.glob(os.path.join(ROOT, 'tools', 'tests', '*.c'))})
    count, users = {}, {}   # name: how often it's written; name: the .c files that write it
    for p, c in code.items():
        for w in re.findall(r'[A-Za-z_]\w*', c):   # (a DLL export looked up by name counts: its name is in a string)
            count[w] = count.get(w, 0) + 1
            if p.endswith('.c'): users.setdefault(w, set()).add(p)
    out, warn = [], []
    for h in HEADERS:
        head = code[os.path.join(QWL, h)]
        for line in head.splitlines():
            if line.lstrip().startswith(('#', 'typedef')): continue
            m = re.match(r'^\s*(?:extern\s+)?(?:const\s+)?[A-Za-z_]\w*[\s*]+\**\s*([A-Za-z_]\w*)\s*\(', line)
            if not m or m.group(1) in ('if', 'for', 'while', 'return', 'sizeof'): continue
            name = m.group(1)
            if count.get(name, 0) <= 2:
                out.append('exports: %s declares %s, which nothing calls: remove it' % (h, name))
            elif len(users.get(name, ())) == 1 and len(re.findall(r'\b%s\b' % name, head)) == 1:   # (one its header's macros call has many users)
                warn.append('static: %s declares %s, which only %s uses: make it static there' % (h, name, rel(next(iter(users[name])))))
    return out, warn

def added_lines(base):
    """{path under ROOT ('src/...'): set of line numbers the working tree adds over base}, from git diff."""
    got = {}
    diff = subprocess.run(['git', '-C', ROOT, 'diff', base, '-U0', '--', 'src'], capture_output=True, text=True).stdout
    cur = None
    for l in diff.splitlines():
        if l.startswith('+++ '):
            cur = l[6:] if l.startswith('+++ b/') else None
        elif l.startswith('@@') and cur:
            m = re.search(r'\+(\d+)(?:,(\d+))?', l)
            start, n = int(m.group(1)), int(m.group(2) if m.group(2) is not None else 1)
            got.setdefault(cur, set()).update(range(start, start + n))   # (a hunk that only deletes: the file, no lines)
    return got

def git_ok(*args):
    """Whether a git command (a query: rev-parse, merge-base --is-ancestor) succeeds in ROOT."""
    return subprocess.run(['git', '-C', ROOT] + list(args), capture_output=True).returncode == 0

def merged_in():
    """Upstream's side of every upstream merge the change holds: a parent after the first, of a merge in BASE..HEAD
    that isn't upstream's own, or MERGE_HEAD while one is under way, that upstream/master holds. Upstream's code
    isn't this change's; what the merge itself wrote (a conflict's resolution) differs from both sides, so it still
    is. Only upstream's: a branch of ours merged in brings code checked nowhere else. Without upstream/master,
    none: every merged line counts (loud, never silently skipped)."""
    if not git_ok('rev-parse', '-q', '--verify', 'upstream/master^{commit}'):
        return []
    sides = []
    if BASE != 'HEAD':
        r = subprocess.run(['git', '-C', ROOT, 'rev-list', '--merges', '--parents', BASE + '..HEAD', '--not', 'upstream/master'],
                           capture_output=True, text=True)
        for l in r.stdout.splitlines():
            sides += l.split()[2:]
    m = subprocess.run(['git', '-C', ROOT, 'rev-parse', '-q', '--verify', 'MERGE_HEAD'], capture_output=True, text=True)
    if m.returncode == 0:
        sides.append(m.stdout.strip())
    return [p for p in sides if git_ok('merge-base', '--is-ancestor', p, 'upstream/master')]

def change():
    """{path under ROOT: set of line numbers the change adds}: added over BASE and over upstream's merged-in side."""
    got = added_lines(BASE)
    for rev in merged_in():
        side = added_lines(rev)
        got = {p: ls & side[p] for p, ls in got.items() if p in side}
    return got

def changed_lines():
    """{file: set of line numbers the change adds}, from change() (and whole
    files git doesn't track yet)."""
    got = {os.path.join(ROOT, p): ls for p, ls in change().items()}
    new = subprocess.run(['git', '-C', ROOT, 'ls-files', '--others', '--exclude-standard', 'src'], capture_output=True, text=True).stdout
    for p in new.split():
        got[os.path.join(ROOT, p)] = None   # all of it
    return got

def check_colours(everything):
    scope = None if everything else changed_lines()
    out = []
    for src in sorted(glob.glob(os.path.join(QWL, '**', 'qwl_*.[ch]'), recursive=True)):
        if src.endswith(TOKEN_HEADERS) or os.sep + 'generated' + os.sep in src: continue
        if scope is not None and src not in scope: continue
        lines = scope.get(src) if scope is not None else None
        for n, l in enumerate(strip_c(read(src)).splitlines(), 1):
            if lines is not None and n not in lines: continue
            if l.lstrip().startswith('#define COL_'): continue
            if COLOUR.search(l):
                out.append('colours: %s:%d: a colour literal — name it (COL_* in qwl_ui_tokens.h)' % (rel(src), n))
    return out

CLOCK = re.compile(r'\b\w+_t0\b[^;]*\bcurtime\b|\bcurtime\b[^;]*\b\w+_t0\b')
SYNC_LOAD = re.compile(r'\b(R_Load\w*Image|R_LoadTexture\w*|FS_LoadTempFile|FS_LoadFile|FS_OpenVFS|fopen)\s*\(')
SYNC_LOAD_OK = ('ui/qwl_ui_draw.c',   # a picture in a pak (no loose file for the loader), once
                'ui/qwl_ui_text.c')   # the baked charsets, the fallback font
THREAD = re.compile(r'\bSDL_CreateThread\s*\(')
THREAD_OK = ('engine/qwl_pool.c',                                                     # the pools: anything else submits a job
             'engine/qwl_picload.c', 'engine/qwl_model3d.c', 'engine/qwl_stream.c')  # loaders with queues of their own

def check_smooth():
    out = []
    for src in OURS:
        r = rel(src)[len('src/qwleague/'):]
        front = r.startswith(('pages/', 'screen/', 'match/', 'ui/'))
        for n, l in enumerate(strip_c(read(src)).splitlines(), 1):
            if front and CLOCK.search(l):
                out.append('smooth: %s:%d: an entrance on curtime — time it on UI_Now(), which a stalled frame can\'t jump' % (rel(src), n))
            if front and r not in SYNC_LOAD_OK and SYNC_LOAD.search(l):
                out.append('smooth: %s:%d: a load on the frame that draws — UI_Pic / UI_Model load in the background (qwl_picload.c)' % (rel(src), n))
            if r not in THREAD_OK and THREAD.search(l):
                out.append('smooth: %s:%d: a thread — one made mid-session stalls the GPU driver: use a worker QWL_Host_Init starts' % (rel(src), n))
    return out

# a file-scope variable: not const / typedef / extern, no parentheses or braces
DECL = re.compile(r'^(?!TRANSIENT\b)(?!(?:static\s+)?(?:const|typedef|extern|return|else|goto|case)\b)(?:static\s+)?(?:unsigned\s+)?'
                  r'[A-Za-z_]\w*[\s*]+[A-Za-z_]\w*[^;(){}]*;', re.M)
PERSISTED = re.compile(r'PERSIST\(\s*\w+\s*,\s*([A-Za-z_][\w.]*)')

def decl_names(decl):
    """The names a declaration declares: its type dropped, initialisers and
    array sizes skipped."""
    body = re.sub(r'^(static\s+)?(unsigned\s+)?[A-Za-z_]\w*', '', decl.strip(), count=1).rstrip(';')
    depth, out = 0, ''
    for ch in body:
        if ch in '{[(': depth += 1
        if depth == 0: out += ch
        if ch in '}])': depth -= 1
    return [m.group(0) for m in (re.search(r'[A-Za-z_]\w*', part.split('=')[0]) for part in out.split(',')) if m]

def check_persist():
    files = sorted(glob.glob(os.path.join(QWL, 'pages', 'qwl_*.c')) + glob.glob(os.path.join(QWL, 'screen', 'qwl_*.c')) + glob.glob(os.path.join(QWL, 'match', 'qwl_*.c')))
    code = {f: strip_c(read(f)) for f in files}
    listed = set(n for c in code.values() for n in PERSISTED.findall(c))
    out = []
    for f, c in code.items():
        for m in DECL.finditer(c):
            names = decl_names(m.group(0))
            if names and not any(n in listed for n in names):
                out.append('persist: %s:%d: %s — PERSIST it in its page\'s persist hook, or mark it TRANSIENT' %
                           (rel(f), c.count('\n', 0, m.start()) + 1, ', '.join(names)))
    return out

def check_cppcheck(everything):
    """cppcheck over the change's .c files of ours (every one with --all)."""
    if everything:
        files = OURS
    else:
        files = sorted(p for p in changed_lines() if p.endswith('.c') and p.startswith(QWL + os.sep) and os.path.exists(p))
    if not files:
        return []
    exe = next((c for c in (os.environ.get('QWL_CPPCHECK'), shutil.which('cppcheck'), os.path.expanduser('~/.local/bin/cppcheck'))
                if c and os.access(c, os.X_OK)), None)   # (qwl_dev.sh takes ~/.local/bin off the PATH: a user's own install is there)
    if not exe:
        return ['cppcheck: not installed — sudo apt install cppcheck (or set QWL_CPPCHECK to it)']
    try:
        r = subprocess.run([exe] + CPPCHECK + [os.path.relpath(f, ROOT) for f in files],
                           cwd=ROOT, capture_output=True, text=True)
    except OSError:
        return ['cppcheck: not installed — sudo apt install cppcheck']
    return ['cppcheck: ' + l for l in (r.stdout + r.stderr).splitlines() if re.match(r'^src/\S+:\d+: ', l)]

NEST_MAX = 3   # brace levels a function's body may nest (c-standard §4)
FUNC_HEAD = re.compile(r'^(?:static\s+)?[A-Za-z_][\w\s*]*?\b(\w+)\s*\([^;]*\)\s*$')

def strip_code(text):
    """The code with its comments, strings and character literals blanked
    (lines kept where they were): what's left is braces that are code."""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'',
                  lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)

def nest_depths(path):
    """(line, name, depth) for each function in path: the deepest its body's
    braces go, an initialiser's ({ after = or , or inside one) not counted."""
    out, depth, fn, start, deepest, inits = [], 0, None, 0, 0, []
    for ln, line in enumerate(strip_code(read(path)).split('\n'), 1):
        m = FUNC_HEAD.match(line)
        if depth == 0 and m:
            fn, start = m.group(1), ln
        for k, ch in enumerate(line):
            if ch == '{':
                before = line[:k].rstrip()
                inits.append(before.endswith(('=', ',')) or (before.endswith('{') and bool(inits) and inits[-1]))
                depth += 1
                if depth == 1:
                    deepest = 0
                elif not any(inits):
                    deepest = max(deepest, depth - 1)
            elif ch == '}':
                depth -= 1
                if inits:
                    inits.pop()
                if depth == 0 and fn:
                    out.append((start, fn, deepest))
                    fn = None
    return out

def check_nesting(everything):
    """Functions nested past NEST_MAX in the change's .c files of ours (every one with --all)."""
    files = OURS if everything else sorted(p for p in changed_lines() if p.endswith('.c') and p.startswith(QWL + os.sep) and os.path.exists(p))
    return ['nesting: %s:%d: %s nests %d deep (at most %d, c-standard §4)' % (rel(p), ln, name, d, NEST_MAX)
            for p in files for ln, name, d in nest_depths(p) if d > NEST_MAX]

TESTS = os.path.join(ROOT, 'tools', 'tests')
# built for the tests another way (included by a test, or by tools/voice/)
ANALYZE_ALSO = ('api/qwl_api_pings.c', 'qwl_voice_net.c')

def analyze_files():
    """The engine files the tests build natively: run.sh's, and ANALYZE_ALSO."""
    eng = os.path.join(QWL, 'engine')
    names = re.findall(r'\$(ENG|API)/([a-z0-9_]+\.c)', read(os.path.join(TESTS, 'run.sh')))
    files = {os.path.join(eng, 'api' if d == 'API' else '', n) for d, n in names}
    files |= {os.path.join(eng, p) for p in ANALYZE_ALSO}
    return sorted(os.path.normpath(p) for p in files if os.path.exists(p))

def analyze_one(f, flags):
    r = subprocess.run(['gcc', '-std=gnu89', '-D_GNU_SOURCE', '-fanalyzer', '-c', f, '-o', os.devnull] + flags,
                       cwd=TESTS, capture_output=True, text=True)
    if r.returncode:   # (it didn't build: say so, not pass as clean)
        first = next((l for l in r.stderr.splitlines() if 'error' in l), r.stderr.strip()[:200])
        return ['analyzer: %s: did not build for the analyzer: %s' % (rel(f), first.replace(ROOT + os.sep, ''))]
    return ['analyzer: %s' % l.replace(ROOT + os.sep, '') for l in r.stderr.splitlines() if '[-Wanalyzer' in l]

def check_analyzer(everything):
    """gcc -fanalyzer over the change's natively built engine files (every one with --all).
    Returns (failures, warnings)."""
    files = analyze_files()
    if not everything:
        touched = {os.path.normpath(p) for p in changed_lines()}
        files = [f for f in files if f in touched]
    if not files:
        return [], []
    cfg = subprocess.run(['pkg-config', '--cflags', 'sdl2', 'jansson', 'opus'], capture_output=True, text=True) \
        if shutil.which('gcc') and shutil.which('pkg-config') else None
    if not cfg or cfg.returncode:
        return [], ['analyzer: skipped: no native gcc / pkg-config with sdl2, jansson and opus']
    eng = os.path.join(QWL, 'engine')
    flags = ['-I' + TESTS, '-I' + os.path.join(TESTS, 'stub'), '-I' + eng, '-I' + os.path.join(eng, 'api')] + shlex.split(cfg.stdout)
    with concurrent.futures.ThreadPoolExecutor() as pool:
        return [l for out in pool.map(lambda f: analyze_one(f, flags), files) for l in out], []

# ---------------------------------------------------------------------------
# rules: what the standard forbids that a pattern can see (c-standard.md, the
# section in each message). On the lines the change adds; with --all, on every
# line of ours. A rule's text is the code with comments blanked ('str': strings
# kept), with strings blanked too ('code'), or as written ('raw').

LINE_MAX = 140   # columns at tab width 4 (§4)
PARAMS_MAX = 5   # a function's parameters (§4)
LONG_FN = 100    # a function's lines past which it needs splitting (§4)
API_DIR = r'engine/api/'

RULES = [
    # name, text, pattern, only in paths matching (None: all of ours), message
    ('narrow', 'code', r'\(\s*(?:int|short|unsigned|float|long)\s*\)\s*(?:json_(?:integer|number)_value|QWLA_JNum)\b', None,
     'a JSON number cast straight to a narrower type: QWLA_JInt / QWLA_JIntOr / QWLA_JIntAt, or a range check first (§8)'),
    ('json-body', 'str', r'\b(?:snprintf|QWLA_Va|va)\s*\([^;]*"\{\\"', None,
     'a JSON body built by formatting text: json_pack / json_dumps (§21)'),
    ('scanf', 'code', r'\bsscanf\s*\(', None, 'sscanf: strtol / strtod with an end pointer and a range check (§13)'),
    ('atoi-api', 'code', r'\bato[if]\s*\(', API_DIR, "atoi / atof on the API's data: strtol / strtod, or the QWLA_J* helpers (§13)"),
    ('rand-api', 'code', r'\brand\s*\(', API_DIR, "rand() in the API: the OS's randomness (QWLA_RandomBytes) (§12)"),
    ('strtok', 'code', r'\bstrtok(?:_r)?\s*\(', None, 'strtok: a manual split (§15)'),
    ('locale', 'code', r'\bsetlocale\s*\(', None, 'setlocale: our code relies on the C locale (§13)'),
    ('shell', 'code', r'\b(?:system|popen|_popen)\s*\(', None, 'system / popen: ShellExecute after the https check, or posix_spawnp (§14)'),
    ('alloca', 'code', r'\b_?alloca\s*\(', None, 'alloca: a fixed buffer, static or the heap (§7)'),
    ('assert', 'code', r'\bassert\s*\(', None, 'a runtime assert: check it in code and handle it, said once (§7)'),
    ('sys-error', 'code', r'\bSys_Error\s*\(', None, 'Sys_Error ends the game: return failure, say it once (§9, §10)'),
    ('qboolean', 'code', r'\bqboolean\b|<stdbool\.h>|[=!]=\s*true\b|\btrue\s*[=!]=', None,
     "the engine's qbool, never compared with == true (§7)"),
    ('volatile', 'code', r'\bvolatile\b(?!\s+sig_atomic_t)', None, 'volatile is not synchronisation: a lock or SDL_atomic_t (§15)'),
    ('todo', 'raw', r'\b(?:TODO|FIXME|XXX)\b|^\s*#\s*if\s+0\b', None, 'TODO / FIXME / #if 0: the issue tracker, not the source (§17)'),
    ('fopen-mode', 'str', r'\bfopen\s*\([^;]*,\s*"[rwa]\+?"\s*\)', None, 'a file opened in text mode: "rb" / "wb" / "ab" (§14)'),
    ('format', 'str', r'\b(?:Com_Printf|Com_DPrintf|Sys_Printf|va)\s*\(\s*[A-Za-z_][^",;]*[,)]', None,
     'a format string from a variable: a literal, the data as "%s" (§12)'),
    ('localtime', 'code', r'\b(?:localtime|gmtime)(?:_r|_s)?\s*\(', None, 'localtime / gmtime: LocalTm / LocalTmAt, main thread (§13)'),
    ('extern-block', 'code', r'^\s+extern\b', None, 'a block-scope extern: one at file scope, or the header that declares it (§1)'),
    ('calloc-int', 'code', r'\b(?:Q_)?calloc\s*\((?![^,]*\(size_t\))[^,]*\*', None,
     'calloc sized by an int multiplication: the counts as size_t, the product checked (§8, §9)'),
    ('realloc-self', 'code', r'\b(\w+)\s*=\s*(?:\([^)]*\)\s*)?(?<!Q_)realloc\s*\(\s*\1\b', None,
     'p = realloc(p, ...) leaks p when it fails: a second pointer (§9; Q_realloc never fails, it ends the game)'),
    ('hook-table', 'code', r'\bqwl_(?:page|navtabs)_t\s+\w+\s*=\s*\{\s*[^.\s}]', None,
     "a hook table's initialiser by position: designated (.draw = ...) (§2)"),
]
RULES = [(n, t, re.compile(p), w, m) for n, t, p, w, m in RULES]

TWICE = re.compile(r'\b(min|max|bound)\s*\(')
TWICE_CALL = re.compile(r'\b(?:Draw_\w+|UI_(?:Text\w*|Paragraph|Button|Upper|Pic\w*|NineSlice\w*|Fill|Region|Sound\w*)|QwPlain|Fmt[A-Z]\w*'
                        r'|va|QWLA_Va|malloc|calloc|strdup|Q_malloc|Q_calloc|Q_strdup|json_dumps|json_pack|TI_\w+)\s*\(')
GUARD = re.compile(r'\b(?:\w+(?:->|\.))?\w*(?:count|_n)\b\s*>=\s*\(?(?:int\s*\)\s*)?\(?[A-Z][A-Z0-9_]*\b[^;{]*\)\s*(?:\{\s*)?(?:break|continue|return)\b')
ALLOW = re.compile(r'qwl-check:\s*allow\s+([a-z-]+)')
WORKER_FN = re.compile(r'^(?:static\s+)?int\s+(\w*(?:_Job|Worker|_Thread))\s*\(')
WORKER_BAN = re.compile(r'\b(?:Com_Printf|Com_DPrintf|va|Cbuf_\w+|Cvar_\w+|Q_malloc|Q_calloc|Q_strdup|Q_free|curtime)\b')
FUNC_DEF = re.compile(r'^(?:static\s+)?(?:const\s+)?[A-Za-z_][\w\s*]*?\b(\w+)\s*\(([^;]*)\)\s*$')

def ours_with_headers():
    return OURS + sorted(glob.glob(os.path.join(QWL, '**', 'qwl_*.h'), recursive=True))

def call_args(line, start):
    """The text inside the parentheses that open at line[start] (to the line's end if they don't close)."""
    depth, i = 0, start
    while i < len(line):
        if line[i] == '(':
            depth += 1
        elif line[i] == ')':
            depth -= 1
            if depth == 0:
                return line[start + 1:i]
        i += 1
    return line[start + 1:]

def fn_spans(code_lines):
    """(name, first line, last line, the head's line) for each function in code (strings and comments blanked)."""
    out, depth, fn, start = [], 0, None, 0
    for ln, line in enumerate(code_lines, 1):
        m = FUNC_DEF.match(line)
        if depth == 0 and m and m.group(1) not in ('if', 'for', 'while', 'switch', 'return', 'sizeof'):
            fn, start = m.group(1), ln
        depth += line.count('{') - line.count('}')
        if depth == 0 and fn and '}' in line:
            out.append((fn, start, ln))
            fn = None
    return out

def allowed(raw, n, name):
    """`// qwl-check: allow <name> ; why` on line n or the one over it: a deliberate exception, said why."""
    return any(m.group(1) == name for k in (n - 1, n - 2) if 0 <= k < len(raw) for m in ALLOW.finditer(raw[k]))

def rule_lines(path, raw, code, strs, lines):
    """The pattern rules, and those a line alone shows (twice, guards, long lines, parameters), over `lines`."""
    out, rp = [], rel(path)
    for n in lines:
        if n > len(raw):
            continue
        texts = {'raw': raw[n - 1], 'code': code[n - 1], 'str': strs[n - 1]}
        for name, kind, pat, where, msg in RULES:
            if (where is None or where in rp.replace(os.sep, '/')) and pat.search(texts[kind]) and not allowed(raw, n, name):
                out.append('%s: %s:%d: %s' % (name, rp, n, msg))
        for m in TWICE.finditer(code[n - 1]):
            args = call_args(code[n - 1], m.end() - 1)
            if TWICE_CALL.search(args) and not allowed(raw, n, 'twice'):
                out.append('twice: %s:%d: %s() evaluates its arguments twice: the call drawn, measured or made once, into a local (§7)' % (rp, n, m.group(1)))
        if GUARD.search(code[n - 1]) and not allowed(raw, n, 'table') and not any('QWL_TableFull' in raw[k] or 'mm_full' in raw[k] or '_full =' in raw[k]
                                                   for k in range(max(0, n - 3), min(len(raw), n + 2))):
            out.append('table: %s:%d: a table that fills without a word: QWL_TableFull (§9)' % (rp, n))
        if len(raw[n - 1].expandtabs(4)) > LINE_MAX:
            out.append('line: %s:%d: %d columns (at most %d, §4)' % (rp, n, len(raw[n - 1].expandtabs(4)), LINE_MAX))
        m = FUNC_DEF.match(code[n - 1])
        if m and path.endswith('.c') and m.group(2).strip() not in ('', 'void') and m.group(2).count(',') + 1 > PARAMS_MAX:
            out.append('params: %s:%d: %s takes %d parameters (at most %d: a struct, §4)' % (rp, n, m.group(1), m.group(2).count(',') + 1, PARAMS_MAX))
    return out

def rule_functions(path, raw, code, touched):
    """What a whole function shows: too long, or a worker touching the engine (only those `touched`, None: all)."""
    out, rp = [], rel(path)
    for name, a, b in fn_spans(code):
        if touched is not None and not any(a <= n <= b for n in touched):
            continue
        if b - a > LONG_FN and not allowed(raw, a, 'long'):
            out.append('long: %s:%d: %s runs %d lines (past %d, split it into its parts, §4)' % (rp, a, name, b - a, LONG_FN))
        if WORKER_FN.match(code[a - 1]):
            for n in range(a, b + 1):
                m = WORKER_BAN.search(code[n - 1])
                if m:
                    out.append('worker: %s:%d: %s, a worker, uses %s: the engine is the main thread\'s (§15)' % (rp, n, name, m.group(0)))
    return out

def rule_file(path, raw, code):
    """What a file as a whole shows: windows.h without WIN32_LEAN_AND_MEAN before it; a system header before its first own."""
    out, rp, lean, ours_seen = [], rel(path), False, False
    for n, line in enumerate(code, 1):
        if re.match(r'\s*#\s*define\s+WIN32_LEAN_AND_MEAN\b', line):
            lean = True
        m = re.match(r'\s*#\s*include\s*([<"])([^>"]+)', raw[n - 1])
        if not m:
            continue
        if allowed(raw, n, 'include-order') or allowed(raw, n, 'lean'):
            continue
        if m.group(2).lower() == 'windows.h' and not lean:
            out.append('lean: %s:%d: windows.h without WIN32_LEAN_AND_MEAN defined first (§1)' % (rp, n))
        if m.group(1) == '"':
            ours_seen = True
        elif not ours_seen and not re.search(r'#\s*if', '\n'.join(raw[:n - 1])):
            out.append('include-order: %s:%d: <%s> before the unit\'s own headers (§1)' % (rp, n, m.group(2)))
    return out

def check_rules(everything):
    changed = None if everything else changed_lines()
    out = []
    for path in ours_with_headers():
        if changed is not None and path not in changed:
            continue
        text = read(path)
        raw, code, strs = text.split('\n'), strip_code(text).split('\n'), strip_c(text).split('\n')
        touched = None if changed is None else changed[path]
        lines = range(1, len(raw) + 1) if touched is None else sorted(touched)
        out += rule_lines(path, raw, code, strs, lines) + rule_functions(path, raw, code, touched)
        out += rule_file(path, raw, code)
    return out

STANDARD = os.path.join(ROOT, 'docs', 'c-standard.md')
ENGINE_ENTRY = re.compile(r'Menu_QWLeague_\w+$')   # the screen's entry points: the engine side's one way up (§1)
DEF_HEAD = re.compile(r'^(?!static\b|typedef\b|extern\b)[A-Za-z_][\w\s*]*?\b([A-Za-z_]\w*)\s*\(')

def layer_table():
    """c-standard.md §1's layers, top first: a list of (folders, files) — the folders as `match/`, the files by name."""
    text, out = read(STANDARD), []
    i = text.index('**Layers, from the top.**')
    for row in text[i:].split('\n')[1:]:
        row = row.strip()
        if out and not row.startswith('|'):
            break
        cells = row.strip('|').split('|')
        if not row.startswith('|') or len(cells) < 2 or set(cells[0].strip()) <= set('-') or cells[0].strip() == 'Layer':
            continue
        names = re.findall(r'`([^`]+)`', cells[1])
        out.append(({n for n in names if n.endswith('/')}, {n for n in names if not n.endswith('/')}))
    return out

def layer_of(path, table):
    """Its rank (0: the bottom), by name before folder (the screen's helpers sit beside its core in screen/); None: no layer."""
    r, base = rel(path).replace(os.sep, '/'), os.path.basename(path)
    for k, (folders, files) in enumerate(table):
        if base in files:
            return len(table) - 1 - k
    for k, (folders, files) in enumerate(table):
        if any('/' + f in '/' + r.split('src/qwleague/', 1)[-1] and r.split('src/qwleague/', 1)[-1].startswith(f) for f in folders):
            return len(table) - 1 - k
    return None

def check_layers(everything):
    table = layer_table()
    ranked = {p: layer_of(p, table) for p in OURS}
    ranked = {p: k for p, k in ranked.items() if k is not None}
    code = {p: strip_c(read(p)).split('\n') for p in ranked}
    defs = {}   # a function of ours the layers export: its file
    for p, lines in code.items():
        for l in lines:
            m = DEF_HEAD.match(l)
            if m and m.group(1) not in ('if', 'for', 'while', 'switch', 'return', 'sizeof') and not l.rstrip().endswith(';'):
                defs.setdefault(m.group(1), p)
    changed = None if everything else changed_lines()
    call = re.compile(r'\b(%s)\s*\(' % '|'.join(sorted(defs, key=len, reverse=True)))
    out = []
    for p, lines in code.items():
        if changed is not None and p not in changed:
            continue
        touched = None if changed is None else changed[p]
        raw = read(p).split('\n')
        for n, l in enumerate(lines, 1):
            if touched is not None and n not in touched:
                continue
            for m in call.finditer(l):
                d = defs[m.group(1)]
                if ranked[d] > ranked[p] and not (ENGINE_ENTRY.match(m.group(1)) and ranked[p] == 0) and not allowed(raw, n, 'layers'):
                    out.append('layers: %s:%d: calls %s (%s), a layer above it (c-standard §1)' % (rel(p), n, m.group(1), rel(d)))
    return out

def upstream_base():
    """Where upstream's code ends and ours begins (git merge-base with upstream/master); None when that isn't known."""
    r = subprocess.run(['git', '-C', ROOT, 'merge-base', 'HEAD', 'upstream/master'], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 and r.stdout.strip() else None

def check_markers(everything):
    """A change to upstream's code (src/ outside src/qwleague, the vendored, our own qwl_ files) with no QWLeague
    marker on it or in the 8 lines over it. The change's hunks; with --all, every hunk since upstream (needs the
    upstream remote: without it, a warning). A merge of upstream's own code isn't a change to it (change())."""
    if everything:
        base = upstream_base()
        if not base:
            return [], ['markers: skipped: no upstream/master to measure from (git fetch upstream)']
        added = added_lines(base)
    else:
        added = change()
    out = []
    for p, lines in sorted(added.items()):
        ours = p.startswith('src/qwleague/') or p.startswith('src/rnnoise/') or '/qwl_' in p or 'qwl_world_gamma' in p
        if ours or not os.path.isfile(os.path.join(ROOT, p)):   # (a submodule's pointer: no lines)
            continue
        src = read(os.path.join(ROOT, p)).split('\n')
        for start in sorted(n for n in lines if n - 1 not in lines):   # each run of added lines
            end = start
            while end + 1 in lines:
                end += 1
            if not any('QWLeague' in x for x in src[max(0, start - 9):end]):
                out.append('markers: %s:%d: a change to upstream\'s code with no QWLeague marker on it or just above (CLAUDE.md)' % (p, start))
    return out, []

def check_art():
    code = '\n'.join(strip_c(read(p)) for p in glob.glob(os.path.join(ROOT, 'src', '**', '*.c'), recursive=True))
    lits = set(re.findall(r'"((?:[^"\\\n]|\\.)*)"', code))
    fmts = [re.compile('^' + re.sub(r'%[-0-9.]*[sdu]', '.+', re.escape(l).replace(r'\%', '%')) + '$')
            for l in lits if '%' in l and re.match(r'^[a-z][a-z0-9/_-]{2,}', l)]   # a format with a fixed head
    a = read(os.path.join(ROOT, 'tools', 'qwl_assets.py'))
    i = a.index('def manifest('); a = a[i:a.index('    return m', i)]
    keys = set(re.findall(r"m\['([^'{}]+)'\]", a)) | set(re.findall(r"'([a-z0-9][a-z0-9/_.-]+)':\s", a))   # every entry, several to a line
    return ['art: %s is baked but no string in the client names it' % k
            for k in sorted(keys) if k not in lits and not any(f.match(k) for f in fmts)]

def check_pinned():
    """pinned: PIN_SOURCES as they are against what the last pin recorded (release/pinned.from)."""
    sys.path.insert(0, os.path.join(ROOT, 'tools'))
    import qwl_release
    rec = os.path.join(ROOT, qwl_release.PINNED_FROM)
    if not os.path.exists(rec):
        return ['pinned: no %s: pin the art (QWLEAGUE.md, "Releasing")' % qwl_release.PINNED_FROM]
    was, now = set(read(rec).splitlines()), set(qwl_release.pin_sources(ROOT))
    moved = sorted({l.split('  ', 1)[-1] for l in was ^ now})
    if not moved:
        return []
    return ['pinned: %d art / sound source%s changed since the last pin (%s%s): players would not get %s; bake, '
            'package, qwl_release.py --pin, commit release/pinned.json and %s (QWLEAGUE.md, "Releasing")'
            % (len(moved), '' if len(moved) == 1 else 's', ', '.join(moved[:4]), ' ...' if len(moved) > 4 else '',
               'it' if len(moved) == 1 else 'them', qwl_release.PINNED_FROM)]

def main():
    everything = '--all' in sys.argv[1:]
    exports, statics = check_exports()
    analyzed, unanalyzed = check_analyzer(everything)
    fails = check_strict() + check_strings() + exports + check_colours(everything) + check_smooth() + check_persist() + check_cppcheck(everything)
    marked, unmarked = check_markers(everything)
    fails += analyzed + check_nesting(everything) + check_rules(everything) + check_layers(everything) + marked + check_pinned()
    warns = statics + unanalyzed + unmarked + check_art()
    for l in warns: print('warning ' + l)
    for l in fails: print('FAIL ' + l)
    print('qwl_check: %d failure%s, %d warning%s%s' % (len(fails), '' if len(fails) == 1 else 's', len(warns),
          '' if len(warns) == 1 else 's', '' if everything else ' (colours: the change only; --all for every line)'))
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
