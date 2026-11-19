#!/usr/bin/env python3
"""The client code's review checks, run before every commit (tools/qwl_dev.sh
check). Fails on what can be checked exactly; warns on what can only be
guessed at.

  python3 tools/qwl_check.py          # the change (git diff HEAD) for the diff rules
  python3 tools/qwl_check.py --all    # ...and every line, for the debt

The change is the working tree against HEAD, or against $QWL_CHECK_BASE
when it's set (CI: the commit before the push).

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
  persist     a variable a page or the screen keeps at file scope that's
              neither in a persist hook (PERSIST) nor marked TRANSIENT: a live
              reload would silently drop it (qwl_menu.h)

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
TOKEN_HEADERS = ('qwl_ui.h', 'qwl_theme.h')   # where colours are named
STRICT = ['-Wextra', '-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-missing-field-initializers',
          '-Wshadow', '-Wdeclaration-after-statement', '-Wmissing-prototypes', '-Wpointer-arith']
BASE = os.environ.get('QWL_CHECK_BASE') or 'HEAD'   # what "the change" is measured from
CPPCHECK = ['--std=c99', '--platform=win64', '--enable=warning,style,performance,portability',
            '--library=windows,sdl,libcurl', '--inline-suppr', '-q', '-j8',
            '--template={file}:{line}: {severity}: {id}: {message}',
            '-D_WIN32', '-DRENDERER_OPTION_MODERN_OPENGL', '-DEZ_FREETYPE_SUPPORT', '-DQWL_HAVE_AVIF',
            '--suppress=variableScope',   # it asks for declarations in the narrowest block; we keep them at a block's top (c-standard.md §7)
            '--suppress=strdupCalled',    # it asks for Windows' _strdup; ours is portable
            '-Isrc'] + ['-Isrc/qwleague/' + d for d in ('screen', 'match', 'ui', 'engine', 'engine/api', 'generated')]
COLOUR = re.compile(r'RGBA_TO_COLOR\(\s*(?:0x[0-9a-fA-F]+|\d+)\s*,|QWL_RGB\(0x(?!ffffff\b|000000\b)[0-9a-fA-F]{6}\b'   # a colour from data (RGBA_TO_COLOR(v[0], ...)) isn't one
                    r'|^\s*#define\s+\w*HEX\w*\s+\(?0x[0-9a-fA-F]{6}\b')                                        # ...nor a token named anywhere but qwl_ui.h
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
        return ['strict: ' + l.replace(ROOT + '/', '') for l in r.stderr.splitlines() if 'warning:' in l or 'error:' in l]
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

def changed_lines():
    """{file: set of line numbers the change adds}, from git diff HEAD (and
    whole files git doesn't track yet)."""
    got = {}
    diff = subprocess.run(['git', '-C', ROOT, 'diff', BASE, '-U0', '--', 'src'], capture_output=True, text=True).stdout
    cur = None
    for l in diff.splitlines():
        if l.startswith('+++ '):
            cur = os.path.join(ROOT, l[6:]) if l.startswith('+++ b/') else None
        elif l.startswith('@@') and cur:
            m = re.search(r'\+(\d+)(?:,(\d+))?', l)
            start, n = int(m.group(1)), int(m.group(2) or 1)
            got.setdefault(cur, set()).update(range(start, start + n))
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
                out.append('colours: %s:%d: a colour literal — name it (COL_* in qwl_ui.h)' % (rel(src), n))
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

def main():
    everything = '--all' in sys.argv[1:]
    exports, statics = check_exports()
    analyzed, unanalyzed = check_analyzer(everything)
    fails = check_strict() + check_strings() + exports + check_colours(everything) + check_smooth() + check_persist() + check_cppcheck(everything)
    fails += analyzed + check_nesting(everything)
    warns = statics + unanalyzed + check_art()
    for l in warns: print('warning ' + l)
    for l in fails: print('FAIL ' + l)
    print('qwl_check: %d failure%s, %d warning%s%s' % (len(fails), '' if len(fails) == 1 else 's', len(warns),
          '' if len(warns) == 1 else 's', '' if everything else ' (colours: the change only; --all for every line)'))
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
