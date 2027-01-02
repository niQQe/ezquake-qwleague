#!/usr/bin/env python3
"""Publishes a client release: its files to the client-files bucket, its
manifest to the API (the qwleague repo's docs/client-release.md).

    tools/qwl_release.py <package folder> --platform win64 [--version V] [--api URL] [--pinned release/pinned.json] [--force] [--dry-run]
    tools/qwl_release.py <package folder> --pin release/pinned.json
    tools/qwl_release.py dist/QWLeague-Setup.exe --setup setup/dev/QWLeague-Setup.exe
    tools/qwl_release.py dist/qwleague-client-linux-x86_64/QWLeague.AppImage --setup setup/dev/QWLeague-x86_64.AppImage
    tools/qwl_release.py dist/source.tar.gz --keep source/<commit's 9 hex digits>.tar.gz

What isn't in the repo is pinned: our art (qwleague/*.pk3, baked on a
developer's machine) and the Quake we ship (id1/: the shareware pak0.pak, its
licence, ezQuake's effect images and charsets), so CI, which can't make them, still releases them. --pin
uploads a package's pinned files and writes their list (path, sha256, size)
to release/pinned.json, which is committed; a release made with --pinned
takes them from that list (already in the bucket) and the rest (the exe,
the AppImage) from the package. CI releases that way: a push to dev
publishes to the dev API, a merge into master to prod
(.github/workflows/client.yml).

The package folder is the install as a player gets it (tools/package-win.sh's
dist/qwleague-client-win64: the exe, qwleague/*.pk3 ...); every file in it is
a file of the release, its path relative to the folder, which is the client's
game folder. Each file goes to the bucket as files/<sha256> unless it's there
already (a release uploads only what changed); then the manifest — the
version, and every file's path, sha256 and size — is published to the API,
where clients fetch it. It also writes the package's own install index,
qwleague_install.json (the release it holds; the client updates only an
install that has one, never a dev folder), which isn't itself a file of the
release.

--setup puts the installer (tools/setup/build.sh's) or the AppImage
(tools/package-linux.sh's) in the bucket at a fixed key, where the website
links it: setup/QWLeague-Setup.exe and setup/QWLeague-x86_64.AppImage for
prod, the same under setup/dev/ for dev; cached briefly, as it's replaced. Only
when it changed (its sha256, kept with it): the build is byte-for-byte the
same for the same code, and an installer that stays the same file builds
Windows' trust in it (SmartScreen counts a file's runs). A signed installer
(tools/qwl_sign.py) stays until another signed one replaces it: the same
program signed again (each signing makes a new file) isn't put, nor is an
unsigned one (CI's), with a warning when it's a newer program (--force: put
either). --signed refuses a release with a Windows program that isn't signed.

--keep puts what a release keeps beside it, once (immutable: one already
there isn't put again): the source it's built from (git archive of its
commit) at source/<commit>.tar.gz, the GPL's offer, which the client names
(QWL_Update_About), as the Windows package's README does; its bundled
libraries' sources at source/libs-<platform>-<key>.tar (the LGPL's: the key
is their versions', so made once for the same ones); and its programs
unstripped, their symbols for a crash's address, at symbols/<commit>/<name>.

Every release is required (clients update and restart at once), so the API
refuses one while a match is under way (--force: anyway, its players
restarted out of it) and one whose files the bucket's public URL doesn't
serve at their size (it checks every new file).

Env:
  QWL_RELEASE_SECRET   the API's QWLEAGUE_CLIENT_RELEASE_SECRET (required to publish)
  QWL_R2_ENDPOINT, QWL_R2_ACCESS_KEY_ID, QWL_R2_SECRET_ACCESS_KEY, QWL_R2_BUCKET
                       the client-files bucket (default qwleague-client) and a key
                       that may write to it — never the repo's
  QWL_RELEASE_STORE    a local folder standing in for the bucket (a local run, the tests)
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.request

import qwl_sign

INDEX = "qwleague_install.json"   # the install's own index: not a file of the release
IMMUTABLE = "public, max-age=31536000, immutable"   # files/<sha256>: by content, never changes
BRIEF = "public, max-age=300"                       # the installer: replaced by each release
SETUP_KEY = re.compile(r"^setup/(dev/)?(QWLeague-Setup\.exe|QWLeague-x86_64\.AppImage)$")   # the downloads, by name
KEEP_KEY = re.compile(r"(source/[0-9a-f]{9}\.tar\.gz"                     # a release's source, by its commit
                      r"|source/libs-(win64|linux-x86_64)-[0-9a-f]{16}\.tar"   # its libraries' sources, by their versions
                      r"|symbols/[0-9a-f]{9}/[A-Za-z0-9_-][A-Za-z0-9._-]{0,63})")   # its programs unstripped
PINNED_DIRS = ("qwleague/", "id1/")   # a package's files pinned by --pin: our art, the Quake we ship
PATH_OK = re.compile(r"^[A-Za-z0-9_-][A-Za-z0-9._-]{0,63}(/[A-Za-z0-9_-][A-Za-z0-9._-]{0,63}){0,7}$")   # the API's rule
CHUNK = 1 << 20


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(CHUNK), b""):
            h.update(block)
    return h.hexdigest()


def package_files(root):
    """Every file under root as {path, sha256, size}, sorted by path; the
    index left out. Stops on a path the API would refuse."""
    files = []
    for dirpath, dirs, names in os.walk(root):
        dirs.sort()
        for n in sorted(names):
            full = os.path.join(dirpath, n)
            rel = os.path.relpath(full, root).replace(os.sep, "/")
            if rel == INDEX or rel.endswith((".part", ".tmp")):
                continue
            if not PATH_OK.match(rel) or len(rel) > 160:
                sys.exit(f"qwl_release: the API won't take the path {rel!r}")
            files.append({"path": rel, "sha256": sha256(full), "size": os.path.getsize(full), "_full": full})
    if not files:
        sys.exit(f"qwl_release: nothing in {root}")
    return files


def signed_program(path):
    """A signed Windows program's hash, whatever its signature (None: another file, or not signed)."""
    prog = qwl_sign.program(path)
    return prog[0] if prog and prog[1] else None


class LocalStore:
    """A folder standing in for the bucket: files/<sha256> under it."""
    def __init__(self, root):
        self.root = root

    def has(self, key):
        return os.path.exists(os.path.join(self.root, key))

    def sha256_of(self, key):
        """What's at key, by its sha256 (None: nothing there)."""
        path = os.path.join(self.root, key)
        return sha256(path) if os.path.exists(path) else None

    def signed_program(self, key):
        """The program signed at key, by qwl_sign.program's hash (None: nothing there, or not signed)."""
        path = os.path.join(self.root, key)
        return signed_program(path) if os.path.exists(path) else None

    def put(self, key, full, cache=IMMUTABLE, sha=None):
        dst = os.path.join(self.root, key)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(full, "rb") as src, open(dst + ".tmp", "wb") as out:
            for block in iter(lambda: src.read(CHUNK), b""):
                out.write(block)
        os.replace(dst + ".tmp", dst)


class R2Store:
    """The client-files bucket (S3's API, as the backend's object_storage)."""
    def __init__(self):
        import boto3   # (only when uploading for real)
        need = ["QWL_R2_ENDPOINT", "QWL_R2_ACCESS_KEY_ID", "QWL_R2_SECRET_ACCESS_KEY"]
        missing = [k for k in need if not os.environ.get(k)]
        if missing:
            sys.exit("qwl_release: set " + ", ".join(missing) + " (or QWL_RELEASE_STORE for a local run)")
        self.bucket = os.environ.get("QWL_R2_BUCKET", "qwleague-client")
        self.s3 = boto3.client("s3", endpoint_url=os.environ["QWL_R2_ENDPOINT"], region_name="auto",
                               aws_access_key_id=os.environ["QWL_R2_ACCESS_KEY_ID"],
                               aws_secret_access_key=os.environ["QWL_R2_SECRET_ACCESS_KEY"])

    def has(self, key):
        from botocore.exceptions import ClientError
        try:
            self.s3.head_object(Bucket=self.bucket, Key=key)
            return True
        except ClientError as e:
            if e.response["Error"]["Code"] in ("404", "NoSuchKey", "NotFound"):
                return False
            raise

    def _metadata(self, key):
        """What was put with key's file ({}: nothing there, or put without any)."""
        from botocore.exceptions import ClientError
        try:
            return self.s3.head_object(Bucket=self.bucket, Key=key).get("Metadata", {})
        except ClientError as e:
            if e.response["Error"]["Code"] in ("404", "NoSuchKey", "NotFound"):
                return {}
            raise

    def sha256_of(self, key):
        """What's at key, by the sha256 put with it (None: nothing there, or put without one)."""
        return self._metadata(key).get("sha256")

    def signed_program(self, key):
        """The program signed at key, by the hash put with it (None: nothing there, or not signed)."""
        return self._metadata(key).get("signed-program")

    def put(self, key, full, cache=IMMUTABLE, sha=None):
        extra = {"ContentType": "application/octet-stream", "CacheControl": cache}
        if sha:
            extra["Metadata"] = {"sha256": sha}
            prog = signed_program(full)
            if prog:
                extra["Metadata"]["signed-program"] = prog
        self.s3.upload_file(full, self.bucket, key, ExtraArgs=extra)


def default_version():
    try:
        rev = subprocess.check_output(["git", "rev-parse", "--short=8", "HEAD"], text=True,
                                      cwd=os.path.dirname(os.path.abspath(__file__))).strip()
    except (OSError, subprocess.CalledProcessError):
        rev = "local"
    return datetime.date.today().strftime("%Y.%m.%d") + "-" + rev


def publish(api, secret, release, force=False):
    req = urllib.request.Request(api.rstrip("/") + "/api/client/release" + ("?force=true" if force else ""), method="PUT",
                                 data=json.dumps(release).encode(),
                                 headers={"Content-Type": "application/json", "X-Release-Secret": secret})
    try:
        with urllib.request.urlopen(req, timeout=60) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        sys.exit(f"qwl_release: the API refused it ({e.code}): {e.read().decode(errors='replace')[:400]}")


def read_env_file(path):
    """KEY=value lines (# comments) into os.environ, where unset: a local
    key file (~/.config/qwleague/release.env), never printed."""
    with open(os.path.expanduser(path)) as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                os.environ.setdefault(k.strip(), v.strip())


def upload(store, files):
    """Each file to the bucket unless it's there (by hash); returns the bytes sent."""
    sent = 0
    for f in files:
        key = "files/" + f["sha256"]
        if store.has(key):
            continue
        store.put(key, f["_full"])
        sent += f["size"]
        print(f"  up  {f['path']} ({f['size'] / 1e6:.1f} MB)")
    print(f"uploaded {sent / 1e6:.1f} MB (the rest was there already)")
    return sent


# What the pinned art is made from, in the repo: the bake's (tools/qwl_assets.py) and the sounds'
# (tools/qwl_sounds.py) own inputs, and the packer. --pin records them (PINNED_FROM, beside the
# list); qwl_check fails a change to any of them not pinned since: new art or a new sound in a
# commit, but the packs players download without it.
PIN_SOURCES = ("tools/qwl_assets.py", "tools/art", "tools/fonts", "assets/qwleague",
               "tools/qwl_sounds.py", "tools/sounds", "tools/qwl_pack.py", "misc/effects/id1",
               "misc/charsets/id1")
PINNED_FROM = "release/pinned.from"


def pin_sources(root):
    """PIN_SOURCES' files the repo tracks, as '<sha1>  <path>' lines (sorted), read from the tree at root."""
    r = subprocess.run(["git", "-C", root, "ls-files", "-z", "--", *PIN_SOURCES], capture_output=True, check=True)
    lines = []
    for rel in sorted(p for p in r.stdout.decode().split("\0") if p):
        path = os.path.join(root, rel)
        if os.path.isfile(path):   # (deleted in the tree, not yet in the index: gone)
            with open(path, "rb") as f:
                lines.append("%s  %s" % (hashlib.sha1(f.read()).hexdigest(), rel))
    return lines


def pin(package, out, store):
    """The package's pinned files (PINNED_DIRS) uploaded and their list written to out (sorted, stable);
    what they were made from (PIN_SOURCES) recorded beside it, in PINNED_FROM."""
    pinned = [f for f in package_files(package) if f["path"].startswith(PINNED_DIRS)]
    for d in PINNED_DIRS:
        if not any(f["path"].startswith(d) for f in pinned):
            sys.exit(f"qwl_release: no {d}* in {package}: a release needs them all")
    upload(store, pinned)
    with open(out + ".tmp", "w") as f:
        json.dump([{k: p[k] for k in ("path", "sha256", "size")} for p in pinned], f, indent=1)
        f.write("\n")
    os.replace(out + ".tmp", out)
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    rec = os.path.join(root, PINNED_FROM)
    with open(rec + ".tmp", "w") as f:
        f.write("\n".join(pin_sources(root)) + "\n")
    os.replace(rec + ".tmp", rec)
    print(f"{len(pinned)} files pinned in {out}: commit it, and {PINNED_FROM}")


def keeps_signed(store, key, path):
    """Whether the signed installer at key stays rather than path's file (said why): the same program, or not signed."""
    there = store.signed_program(key)
    prog = qwl_sign.program(path)
    if not there or not prog:
        return False
    if prog[0] == there:
        print(f"{path}: the program signed at {key} already, not put")
        return True
    if not prog[1]:
        print(f"::warning::{path} isn't signed and {key}'s is: not put, players keep the older installer till a signed one "
              "is (tools/qwl_sign.py)")
        return True
    return False


def pinned_files(path, store):
    """The pinned list, each file checked to be in the bucket (--pin uploaded
    it): stops when one isn't."""
    with open(path) as f:
        pinned = json.load(f)
    for p in pinned:
        if not PATH_OK.match(p["path"]) or not p["path"].startswith(PINNED_DIRS):
            sys.exit(f"qwl_release: {path} names {p['path']!r}, not a pinned file")
        if store is not None and not store.has("files/" + p["sha256"]):
            sys.exit(f"qwl_release: {p['path']} ({p['sha256'][:12]}) isn't in the bucket: run --pin again")
    return pinned


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("package")
    ap.add_argument("--platform", choices=["win64", "linux-x86_64", "macos"])
    ap.add_argument("--version", default=None)
    ap.add_argument("--api", default="https://dev.qwleague.com", help="the API to publish to (dev unless you say)")
    ap.add_argument("--pinned", help="take the pinned files (art, id1) from this list (release/pinned.json), not the package")
    ap.add_argument("--pin", metavar="OUT", help="upload the package's pinned files (art, id1) and write their list to OUT; publish nothing")
    ap.add_argument("--setup", metavar="KEY", help="upload a download (package: the installer's exe, or the AppImage) to KEY "
                    "(setup/[dev/]QWLeague-Setup.exe or QWLeague-x86_64.AppImage); publish nothing")
    ap.add_argument("--keep", metavar="KEY", help="upload what a release keeps beside it (package: the file) to KEY, once: "
                    "source/<commit>.tar.gz, source/libs-<platform>-<key>.tar, symbols/<commit>/<name>; publish nothing")
    ap.add_argument("--env-file", help="read the keys from this file (KEY=value), e.g. ~/.config/qwleague/release.env")
    ap.add_argument("--dry-run", action="store_true", help="hash and list, upload and publish nothing")
    ap.add_argument("--signed", action="store_true", help="refuse a release with a Windows program that isn't signed (tools/qwl_sign.py)")
    ap.add_argument("--force", action="store_true", help="publish even while a match is under way (its players restart); "
                    "with --setup, replace a signed installer whatever this one is")
    a = ap.parse_args()
    if a.env_file:
        read_env_file(a.env_file)
    store = None
    if not a.dry_run:
        store = LocalStore(os.environ["QWL_RELEASE_STORE"]) if os.environ.get("QWL_RELEASE_STORE") else R2Store()
    if a.setup:
        if (store is None or not SETUP_KEY.match(a.setup) or not os.path.isfile(a.package)
                or os.path.splitext(a.package)[1] != os.path.splitext(a.setup)[1]):   # (an AppImage never at the exe's key)
            sys.exit("qwl_release: --setup takes a file and setup/[dev/]QWLeague-Setup.exe or QWLeague-x86_64.AppImage, not with --dry-run")
        sha = sha256(a.package)
        if store.sha256_of(a.setup) == sha:
            print(f"{a.package}: the same as {a.setup}'s, not put")
            return
        if not a.force and keeps_signed(store, a.setup, a.package):
            return
        store.put(a.setup, a.package, cache=BRIEF, sha=sha)
        print(f"{a.package} ({os.path.getsize(a.package) / 1e6:.1f} MB) put at {a.setup}")
        return
    if a.keep:
        if store is None or not KEEP_KEY.fullmatch(a.keep) or not os.path.isfile(a.package):
            sys.exit("qwl_release: --keep takes a file and source/<commit>.tar.gz, source/libs-<platform>-<key>.tar "
                     "or symbols/<commit>/<name>, not with --dry-run")
        if store.has(a.keep):
            print(f"{a.keep} is there already, not put")
            return
        store.put(a.keep, a.package)
        print(f"{a.package} ({os.path.getsize(a.package) / 1e6:.1f} MB) put at {a.keep}")
        return
    if a.pin:
        if store is None:
            sys.exit("qwl_release: --pin uploads: not with --dry-run")
        pin(a.package, a.pin, store)
        return
    if not a.platform:
        ap.error("--platform is required to publish")

    version = a.version or default_version()
    files = package_files(a.package)
    unsigned = [f["path"] for f in files if a.signed and qwl_sign.program(f["_full"]) and not signed_program(f["_full"])]
    if unsigned:
        sys.exit("qwl_release: not signed (tools/qwl_sign.py): " + ", ".join(unsigned))
    pinned = []
    if a.pinned:
        if any(f["path"].startswith(PINNED_DIRS) for f in files):
            sys.exit("qwl_release: the package has its own pinned files (art, id1) and --pinned was given: one or the other")
        pinned = pinned_files(a.pinned, store)
    release = {"platform": a.platform, "version": version,
               "files": sorted([{k: f[k] for k in ("path", "sha256", "size")} for f in files] + pinned, key=lambda f: f["path"])}
    total = sum(f["size"] for f in release["files"])
    print(f"{a.platform} {version}: {len(release['files'])} files, {total / 1e6:.1f} MB ({len(pinned)} pinned)")
    if a.dry_run:
        for f in release["files"]:
            print(f"  {f['sha256'][:12]}  {f['size']:>12}  {f['path']}")
        return

    secret = os.environ.get("QWL_RELEASE_SECRET", "")
    if not secret:
        sys.exit("qwl_release: set QWL_RELEASE_SECRET (the API's QWLEAGUE_CLIENT_RELEASE_SECRET)")
    upload(store, files)
    r = publish(a.api, secret, release, a.force)
    with open(os.path.join(a.package, INDEX + ".tmp"), "w") as out:
        json.dump(release, out, separators=(",", ":"))
    os.replace(os.path.join(a.package, INDEX + ".tmp"), os.path.join(a.package, INDEX))
    print(f"published {r.get('platform')} {r.get('version')} (release {r.get('id')}) to {a.api}; {INDEX} written")
    zipped = a.package.rstrip("/\\") + ".zip"
    if os.path.exists(zipped):   # the package's zip made again, the index in it: an install from it updates itself
        base = os.path.abspath(a.package.rstrip("/\\"))
        shutil.make_archive(base, "zip", base)
        print(f"{zipped} made again with {INDEX}")


if __name__ == "__main__":
    main()
