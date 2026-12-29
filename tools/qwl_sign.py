#!/usr/bin/env python3
"""Signs our Windows programs (Authenticode), in place, from WSL.

    tools/qwl_sign.py --name "<the certificate's name>" dist/QWLeague-Setup.exe dist/qwleague-client-win64/ezquake-qwleague.exe

The certificate is Certum's, its key in their cloud: log in to SimplySign
Desktop on Windows first (the code from its phone app), which puts the
certificate where Microsoft's signtool finds it by --name (or QWL_SIGN_NAME),
the name it was issued to. signtool is the Windows SDK's (QWL_SIGNTOOL:
another). Each signature is timestamped, so it outlives the certificate, and
checked as Windows checks it before the file is replaced: one that fails
leaves the file as it was. A file signed already is left alone.

Sign last: after tools/package-win.sh strips the exe (stripping breaks a
signature), before tools/qwl_release.py hashes it.
"""
import argparse
import glob
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys

TIMESTAMP = "http://time.certum.pl"   # (plain http is the protocol's: the answer is signed)
SIGNTOOLS = "/mnt/c/Program Files (x86)/Windows Kits/10/bin/*/x64/signtool.exe"
# a PE file's headers (Microsoft's PE format): where each field is, from its header's start
PE_AT, OPTIONAL_AT, CHECKSUM_AT = 0x3C, 24, 64
DIRECTORIES_AT = {0x10B: 96, 0x20B: 112}   # by the optional header's magic: 32-bit, 64-bit
SECURITY_AT = 4 * 8                        # the certificate table's, the fifth directory
TABLE_ALIGN = 8                            # a signature starts on this, the program padded with zeros up to it


def program(path):
    """(the program's sha256 whatever its signature, whether it carries one),
    or None when it isn't a Windows program. The hash leaves out what signing
    changes: the checksum, the certificate table and where that is. Whether
    the signature is good is signtool's to say."""
    with open(path, "rb") as f:
        data = f.read(2)
        if data != b"MZ":   # (an AppImage: hundreds of MB, not read for nothing)
            return None
        data += f.read()
    try:
        pe = struct.unpack_from("<I", data, PE_AT)[0]
        if data[pe:pe + 4] != b"PE\0\0":
            return None
        opt = pe + OPTIONAL_AT
        security = opt + DIRECTORIES_AT[struct.unpack_from("<H", data, opt)[0]] + SECURITY_AT
        table, size = struct.unpack_from("<II", data, security)
    except (struct.error, KeyError):
        return None
    end = table if size else len(data)
    h = hashlib.sha256(data[:opt + CHECKSUM_AT])
    h.update(data[opt + CHECKSUM_AT + 4:security])
    h.update(data[security + 8:end])
    h.update(bytes(-end % TABLE_ALIGN))
    return h.hexdigest(), size > 0


def find_signtool():
    found = os.environ.get("QWL_SIGNTOOL")
    if found:
        return found
    tools = glob.glob(SIGNTOOLS)
    if not tools:
        sys.exit("qwl_sign: no signtool.exe: install the Windows SDK's signing tools, or set QWL_SIGNTOOL")
    return max(tools, key=lambda p: [int(n) for n in re.findall(r"\d+", p.split("/bin/")[1].split("/")[0])])


def run(signtool, *args):
    """signtool's exit as a bool, its words printed when it fails."""
    r = subprocess.run([signtool, *args], capture_output=True)
    if r.returncode:
        print((r.stdout + r.stderr).decode(errors="replace").strip(), file=sys.stderr)
    return r.returncode == 0


def sign(signtool, name, path):
    """path signed as name, replaced only once the signature checks out."""
    was = program(path)
    if was is None:
        sys.exit(f"qwl_sign: {path} isn't a Windows program")
    if was[1]:
        print(f"{path}: signed already, left alone")
        return
    work = path + ".signing.exe"
    try:
        shutil.copyfile(path, work)
        win = subprocess.check_output(["wslpath", "-w", work], text=True).strip()
        if not run(signtool, "sign", "/n", name, "/fd", "sha256", "/tr", TIMESTAMP, "/td", "sha256",
                   "/d", "QWLeague", "/du", "https://qwleague.com", win):
            sys.exit(f"qwl_sign: {path} not signed: is SimplySign Desktop logged in, and the certificate {name!r}?")
        if not run(signtool, "verify", "/pa", "/tw", win):
            sys.exit(f"qwl_sign: {path} not signed: Windows doesn't trust the signature")
        if program(work) != (was[0], True):
            sys.exit(f"qwl_sign: {path} not signed: signing changed the program itself")
        os.replace(work, path)
    finally:
        if os.path.exists(work):
            os.remove(work)
    print(f"{path}: signed as {name}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--name", default=os.environ.get("QWL_SIGN_NAME"), help="the certificate's name (or QWL_SIGN_NAME)")
    a = ap.parse_args()
    if not a.name:
        ap.error("--name (or QWL_SIGN_NAME) says which certificate")
    signtool = find_signtool()
    for path in a.files:
        if not os.path.isfile(path):
            sys.exit(f"qwl_sign: no {path}")
        sign(signtool, a.name, path)


if __name__ == "__main__":
    main()
