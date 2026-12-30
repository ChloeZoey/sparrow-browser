#!/usr/bin/env python3
"""Makes the zip for testers: release/sparrow-test-DATE.zip. Only what is listed here goes in,
so tests, QA notes and build products stay behind. Uses no temporary folder.

On GitHub it must be called sparrow-browser-VERSION.zip in a release with the tag vVERSION, with the version of
sparrow.c: "Update now" looks for exactly that (tools/update-sparrow.py)."""
import datetime, glob, os, subprocess, sys, zipfile

release = os.path.dirname(os.path.abspath(__file__))
project = os.path.dirname(release)
# compiled afresh every time, so the program can never be older than the sources beside it
for arch in ("amd64", "arm64"):
    subprocess.run([os.path.join(release, "build-prebuilt.sh"), arch], check=True)

wanted = ["*.c", "*.h", "*.js", "Makefile", "sparrow.desktop", "README.md", "docs/*.md",
          "icons/**/*", "light/**/*", "filters/**/*", "portal/*.tsv",
          "tools/make-filters.py", "tools/make-portal.py", "tools/get-ytdlp.py",
          "tools/userdata.py", "tools/update-sparrow.py", "tools/sparrow-launcher.sh", "LICENSE"]

files = {}
for pattern in wanted:
    found = [p for p in glob.glob(os.path.join(project, pattern), recursive=True)
             if os.path.isfile(p) and not p.endswith(".js.h")]
    if not found:
        sys.exit(f"nothing matches {pattern}: not making an incomplete package")
    for p in found:
        files[os.path.relpath(p, project)] = p
for name in ("install.sh", "TESTERS.txt"):
    files[name] = os.path.join(release, name)
files["postmarketos/APKBUILD"] = os.path.join(release, "postmarketos", "APKBUILD")
for name in ("sparrow", "ext/sparrow-images.so"):
    files[name] = os.path.join(release, "prebuilt", name)
    files["arm64/" + name] = os.path.join(release, "prebuilt", "arm64", name)

# nothing that points at the computer it was made on
home = os.path.expanduser("~").encode()
private = [name for name, path in files.items() if home in open(path, "rb").read()]
if private:
    sys.exit("these files contain this computer's home folder path: " + ", ".join(private))

out = os.path.join(release, f"sparrow-test-{datetime.date.today():%Y-%m-%d}.zip")
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name in sorted(files):
        z.write(files[name], "sparrow/" + name)
with zipfile.ZipFile(out) as z:
    if z.testzip():
        sys.exit("the zip is damaged")
    print(f"{out}: {len(z.namelist())} files, {os.path.getsize(out) // 1024} KB")
