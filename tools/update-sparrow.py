#!/usr/bin/env python3
"""New versions of Sparrow, from its releases on GitHub.

  update-sparrow.py check                         prints the newest version's number
  update-sparrow.py fetch VERSION FOLDER          downloads it, checks it, prints "SHA256 FILE"
  update-sparrow.py unpack FILE SHA256 FOLDER     checks the file again and unpacks it (anybody)
  update-sparrow.py install FILE SHA256           the same as root, then installs it

Sparrow runs "install" through the system's password dialog, from the copy of this file that only
root can change. The zip lies in the user's own folder, so it is read once, checked, and unpacked
from memory: what was checked is what gets installed.

The checksum comes from GitHub like the zip does. It finds damaged downloads and files changed on
this computer; it is no protection against somebody who can publish in Sparrow's own project.
SPARROW_UPDATE_SITE replaces both GitHub addresses, for tests (never for "install").
"""
import hashlib, io, json, os, re, shutil, subprocess, sys, tempfile, urllib.error, urllib.request, zipfile

PROJECT = "ChloeZoey/sparrow-browser"
TEST = os.environ.get("SPARROW_UPDATE_SITE")
LIST = f"{TEST or 'https://api.github.com'}/repos/{PROJECT}/releases?per_page=5"
FILES = f"{TEST or 'https://github.com'}/{PROJECT}/releases/download"
VERSION = re.compile(r"\d{1,5}(\.\d{1,5}){1,3}")
MOST = 60 << 20                 # bytes of a zip (they have 3 MB), four times that once unpacked


def order(version):
    return [int(n) for n in version.split(".")] + [0] * (4 - len(version.split(".")))


def get(url, most):
    if not TEST and not url.startswith("https://"):
        sys.exit("not a secure address")
    request = urllib.request.Request(url, headers={"User-Agent": "updater"})
    with urllib.request.urlopen(request, timeout=60) as answer:
        data = answer.read(most + 1)
    if len(data) > most:
        sys.exit("the answer is larger than it can be")
    return data


def releases():
    """version -> release, of what is published; test versions count, as all have been so far"""
    found = {}
    for r in json.loads(get(LIST, 4 << 20)):
        version = str(r.get("tag_name", "")).removeprefix("v")
        if VERSION.fullmatch(version) and not r.get("draft"):
            found[version] = r
    return found


def name_of(version):
    return f"sparrow-browser-{version}.zip"


def check():
    # one without its zip is still being published
    ready = [v for v, r in releases().items() if any(a.get("name") == name_of(v) for a in r["assets"])]
    if not ready:
        sys.exit("no version found")
    print(max(ready, key=order))


def open_checked(data, sha):
    """The zip as (ZipFile, version), if it is the one with that checksum and looks like Sparrow."""
    if not re.fullmatch("[0-9a-f]{64}", sha) or hashlib.sha256(data).hexdigest() != sha:
        sys.exit("The downloaded file is damaged (its checksum is wrong).")
    z = zipfile.ZipFile(io.BytesIO(data))
    size = 0
    for i in z.infolist():
        parts = i.filename.split("/")
        kind = i.external_attr >> 28            # 0: not said, 8: a file, 4: a folder
        if parts[0] != "sparrow" or ".." in parts or "\\" in i.filename or kind not in (0, 4, 8):
            sys.exit("The downloaded file has something in it that does not belong there.")
        size += i.file_size
    if size > 4 * MOST:
        sys.exit("The downloaded file is too large.")
    said = re.search(rb'^#define SPARROW_VERSION "([\d.]+)"', z.read("sparrow/sparrow.c"), re.M)
    if not said or not VERSION.fullmatch(said[1].decode()):
        sys.exit("The downloaded file is not a version of Sparrow.")
    z.getinfo("sparrow/install.sh")
    return z, said[1].decode()


def fetch(version, folder):
    if not VERSION.fullmatch(version):
        sys.exit("not a version")
    release = releases().get(version) or sys.exit("That version is not there any more.")
    asset = [a for a in release["assets"] if a.get("name") == name_of(version)]
    sha = str(asset[0].get("digest") or "").removeprefix("sha256:") if asset else ""
    if not sha:
        sys.exit("GitHub has no checksum for that version, so it was not downloaded.")
    data = get(f"{FILES}/v{version}/{name_of(version)}", MOST)
    if open_checked(data, sha)[1] != version:
        sys.exit("The downloaded file is another version than it should be.")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder, 0o700)
    path = os.path.join(folder, name_of(version))
    with open(path, "wb") as f:
        f.write(data)
    print(sha, path)


def read_zip(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)      # not a link, not a pipe
    with open(fd, "rb") as f:
        return f.read(MOST + 1)


def unpack(path, sha, folder):
    z, version = open_checked(read_zip(path), sha)
    shutil.rmtree(os.path.join(folder, "sparrow"), ignore_errors=True)
    z.extractall(folder)
    return version


def install(path, sha):
    if os.geteuid() != 0:
        sys.exit("This part needs to be root.")
    here = os.path.dirname(os.path.realpath(__file__))
    try:
        with open(os.path.join(here, "version")) as f:
            now = f.read().strip()
    except OSError:
        now = ""
    os.umask(0o022)
    # not /tmp: that is often memory, of which there is little
    work = tempfile.mkdtemp(prefix="sparrow-update-", dir="/var/tmp")
    try:
        version = unpack(path, sha, work)
        if VERSION.fullmatch(now) and order(version) <= order(now):
            sys.exit(f"Sparrow {version} is not newer than the installed {now}.")
        env = {"PATH": "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", "HOME": "/root",
               "DEBIAN_FRONTEND": "noninteractive", "LANG": os.environ.get("LANG", "C.UTF-8")}
        done = subprocess.run(["sh", "install.sh"], cwd=os.path.join(work, "sparrow"), env=env,
                              stdin=subprocess.DEVNULL)
        if done.returncode:
            sys.exit("The installation did not finish.")
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    todo = {"check": (check, 0), "fetch": (fetch, 2), "unpack": (unpack, 3), "install": (install, 2)}
    what, count = todo.get(sys.argv[1] if len(sys.argv) > 1 else "", (None, 0))
    if not what or len(sys.argv) != count + 2:
        sys.exit(__doc__)
    try:
        what(*sys.argv[2:])
    except urllib.error.HTTPError as e:
        sys.exit(f"GitHub refused ({e.code} {e.reason}).")
    except urllib.error.URLError as e:
        sys.exit(f"GitHub could not be reached ({e.reason}).")
    except (OSError, ValueError, KeyError, TypeError, AttributeError, zipfile.BadZipFile) as e:
        sys.exit(f"{type(e).__name__}: {e}")


if __name__ == "__main__":
    main()
