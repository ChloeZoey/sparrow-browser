#!/usr/bin/env python3
"""Install or update yt-dlp, which mpv needs to play web videos.

Usage: get-ytdlp.py DESTINATION

Downloads the latest official release from GitHub, checks it against the
release's SHA-256 list, confirms it runs, then puts it in place. The previous
copy stays if anything fails.
"""
import glob, hashlib, os, subprocess, sys, tempfile, urllib.request

BASE = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/"


def get(name):
    req = urllib.request.Request(BASE + name, headers={"User-Agent": "updater"})
    return urllib.request.urlopen(req, timeout=120).read()


def main():
    dest = os.path.abspath(sys.argv[1])
    data = get("yt-dlp")
    wanted = [line.split()[0] for line in get("SHA2-256SUMS").decode().splitlines()
              if line.split()[1:] == ["yt-dlp"]]
    if wanted != [hashlib.sha256(data).hexdigest()]:
        sys.exit("checksum mismatch, nothing installed")
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    for old in glob.glob(glob.escape(dest) + ".new.*"):    # interrupted attempts
        os.unlink(old)
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(dest), prefix="yt-dlp.new.")
    try:
        os.write(fd, data)
        os.close(fd)
        os.chmod(tmp, 0o755)       # without this mpv reports "not found"
        subprocess.run([tmp, "--version"], check=True, capture_output=True, timeout=120)
        os.replace(tmp, dest)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


if __name__ == "__main__":
    main()
