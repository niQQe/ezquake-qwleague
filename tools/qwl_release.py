#!/usr/bin/env python3
"""Publishes a client release: its files to the client-files bucket, its
manifest to the API (the qwleague repo's docs/client-release.md).

    tools/qwl_release.py <package folder> --platform win64 [--version V] [--api URL] [--art release/art.json] [--force] [--dry-run]
    tools/qwl_release.py <package folder> --pin-art release/art.json

Our art (the package's qwleague/*.pk3) is baked on a developer's machine and
isn't in the repo, so CI can't make it. It's pinned instead: --pin-art
uploads a package's art and writes its list (path, sha256, size) to
release/art.json, which is committed; a release made with --art takes the
art from that list (already in the bucket) and the rest (the exe, the
AppImage) from the package. CI releases that way: a push to dev publishes to
the dev API, a merge into master to prod (.github/workflows/client.yml).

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

INDEX = "qwleague_install.json"   # the install's own index: not a file of the release
ART_DIR = "qwleague/"             # our art, in a package: pinned by --pin-art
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


class LocalStore:
    """A folder standing in for the bucket: files/<sha256> under it."""
    def __init__(self, root):
        self.root = root

    def has(self, key):
        return os.path.exists(os.path.join(self.root, key))

    def put(self, key, full):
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

    def put(self, key, full):
        # immutable by content: cached for a year, anywhere
        self.s3.upload_file(full, self.bucket, key, ExtraArgs={
            "ContentType": "application/octet-stream", "CacheControl": "public, max-age=31536000, immutable"})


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


def pin_art(package, out, store):
    """The package's art uploaded and its list written to out (sorted, stable)."""
    art = [f for f in package_files(package) if f["path"].startswith(ART_DIR)]
    if not art:
        sys.exit(f"qwl_release: no art ({ART_DIR}*) in {package}")
    upload(store, art)
    with open(out + ".tmp", "w") as f:
        json.dump([{k: a[k] for k in ("path", "sha256", "size")} for a in art], f, indent=1)
        f.write("\n")
    os.replace(out + ".tmp", out)
    print(f"{len(art)} art files pinned in {out}: commit it")


def pinned_art(path, store):
    """The pinned art's list, each file checked to be in the bucket (it was
    uploaded by --pin-art): stops when one isn't."""
    with open(path) as f:
        art = json.load(f)
    for a in art:
        if not PATH_OK.match(a["path"]) or not a["path"].startswith(ART_DIR):
            sys.exit(f"qwl_release: {path} names {a['path']!r}, not our art")
        if store is not None and not store.has("files/" + a["sha256"]):
            sys.exit(f"qwl_release: {a['path']} ({a['sha256'][:12]}) isn't in the bucket: run --pin-art again")
    return art


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("package")
    ap.add_argument("--platform", choices=["win64", "linux-x86_64", "macos"])
    ap.add_argument("--version", default=None)
    ap.add_argument("--api", default="https://dev.qwleague.com", help="the API to publish to (dev unless you say)")
    ap.add_argument("--art", help="take the art from this pinned list (release/art.json), not the package")
    ap.add_argument("--pin-art", metavar="OUT", help="upload the package's art and write its list to OUT; publish nothing")
    ap.add_argument("--env-file", help="read the keys from this file (KEY=value), e.g. ~/.config/qwleague/release.env")
    ap.add_argument("--dry-run", action="store_true", help="hash and list, upload and publish nothing")
    ap.add_argument("--force", action="store_true", help="publish even while a match is under way (its players restart)")
    a = ap.parse_args()
    if a.env_file:
        read_env_file(a.env_file)
    store = None
    if not a.dry_run:
        store = LocalStore(os.environ["QWL_RELEASE_STORE"]) if os.environ.get("QWL_RELEASE_STORE") else R2Store()
    if a.pin_art:
        if store is None:
            sys.exit("qwl_release: --pin-art uploads: not with --dry-run")
        pin_art(a.package, a.pin_art, store)
        return
    if not a.platform:
        ap.error("--platform is required to publish")

    version = a.version or default_version()
    files = package_files(a.package)
    art = []
    if a.art:
        if any(f["path"].startswith(ART_DIR) for f in files):
            sys.exit(f"qwl_release: the package has its own art and --art was given: one or the other")
        art = pinned_art(a.art, store)
    release = {"platform": a.platform, "version": version,
               "files": sorted([{k: f[k] for k in ("path", "sha256", "size")} for f in files] + art, key=lambda f: f["path"])}
    total = sum(f["size"] for f in release["files"])
    print(f"{a.platform} {version}: {len(release['files'])} files, {total / 1e6:.1f} MB ({len(art)} pinned art)")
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
