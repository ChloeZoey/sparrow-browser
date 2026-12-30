#!/usr/bin/env python3
"""Sparrow's user data: export, import, and reading other browsers' data.

  userdata.py export CONFDIR DATADIR DEST zip|folder PART,PART,...
  userdata.py inspect PATH                       parts found in an export
  userdata.py stage PATH CONFDIR DATADIR PART,... files ready for the next start
  userdata.py browsers                           browsers found on this computer
  userdata.py bookmarks KIND PATH                address, name, folder, favorite (tabs between)
  userdata.py cookies PATH                       from a Firefox-family cookies.sqlite

An export is a zip file or a folder with one subfolder per kind of data.
Results are printed for Sparrow to read; errors go to the last line of stderr.
"""
import datetime, glob, json, os, shutil, sqlite3, stat, sys, tempfile, zipfile
from html import escape

PARTS = ["bookmarks", "settings", "sites", "lists", "tabs", "cookies", "sitedata"]
# part -> (subfolder, [(where it lives, "conf" or "data", name, name in the export)])
LAYOUT = {
    "bookmarks": ("bookmarks", [("data", "bookmarks", "bookmarks.tsv")]),
    "settings": ("settings", [("conf", "config.ini", "config.ini")]),
    "sites": ("site-settings", [("conf", "sites.ini", "sites.ini")]),
    "lists": ("block-lists", [("conf", "custom-lists.ini", "custom-lists.ini"),
                              ("data", "custom", "custom")]),
    "tabs": ("open-tabs", [("data", "session", "session")]),
    "cookies": ("cookies", [("data", "cookies.sqlite", "cookies.sqlite")]),
    # the engine keeps local storage and databases beside its "storage" folder, not in it
    "sitedata": ("site-data", [("data", n, n) for n in ("storage", "localstorage", "databases",
                                                        "serviceworkers")]),
}
FOLDERS = ("custom", "storage", "localstorage", "databases", "serviceworkers")  # the rest: single files
LIMIT = 2 * 1024 ** 3          # no export is read beyond this


def fail(message):
    print(message, file=sys.stderr)
    sys.exit(1)


def is_sqlite(path):
    with open(path, "rb") as f:
        return f.read(16) == b"SQLite format 3\x00"


def copy_file(src, dst):
    """A consistent copy, also of a database that is being written to."""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if is_sqlite(src):
        a = sqlite3.connect("file:%s?mode=ro" % src.replace("%", "%25").replace("?", "%3f").replace("#", "%23"), uri=True)
        b = sqlite3.connect(dst)
        with b:
            a.backup(b)
        a.close()
        b.close()
    else:
        shutil.copyfile(src, dst)
    os.chmod(dst, 0o600)


def copy_tree(src, dst):
    """Files and folders only; links are not followed."""
    if os.path.islink(src):
        return 0
    if os.path.isfile(src):
        if src.endswith(("-wal", "-shm", "-journal")):
            return 0                       # folded into the database copy
        copy_file(src, dst)
        return 1
    n = 0
    if os.path.isdir(src):
        for name in os.listdir(src):
            try:
                n += copy_tree(os.path.join(src, name), os.path.join(dst, name))
            except FileNotFoundError:      # an open page may delete its files meanwhile
                pass
    return n


def bookmarks_html(tsv, out):
    rows = []
    with open(tsv, encoding="utf-8", errors="replace") as f:
        for line in f.read().split("\n"):
            cells = line.split("\t")
            if len(cells) >= 2 and cells[0]:
                rows.append((cells[0], cells[1], cells[2] if len(cells) > 2 else ""))
    folders = [""] + sorted({r[2] for r in rows if r[2]})
    text = ['<!DOCTYPE NETSCAPE-Bookmark-file-1>',
            '<META HTTP-EQUIV="Content-Type" CONTENT="text/html; charset=UTF-8">',
            '<TITLE>Bookmarks</TITLE>', '<H1>Bookmarks</H1>', '<DL><p>']
    for folder in folders:
        if folder:
            text += ["<DT><H3>%s</H3>" % escape(folder), "<DL><p>"]
        text += ['<DT><A HREF="%s">%s</A>' % (escape(u), escape(t)) for u, t, g in rows if g == folder]
        if folder:
            text.append("</DL><p>")
    text.append("</DL><p>")
    with open(out, "w", encoding="utf-8") as f:
        f.write("\n".join(text) + "\n")
    os.chmod(out, 0o600)


def export(confdir, datadir, dest, form, parts):
    where = {"conf": confdir, "data": datadir}
    stamp = datetime.date.today().isoformat()
    for left in os.listdir(datadir) if os.path.isdir(datadir) else []:
        if left.startswith("export-"):     # one that was killed: it holds cookies
            shutil.rmtree(os.path.join(datadir, left), ignore_errors=True)
    # not in /tmp, which may be held in memory: what sites stored can be large
    with tempfile.TemporaryDirectory(prefix="export-", dir=datadir) as tmp:
        done = []
        for part in parts:
            folder, files = LAYOUT[part]
            n = 0
            for kind, name, as_name in files:
                src = os.path.join(where[kind], name)
                if os.path.exists(src):
                    n += copy_tree(src, os.path.join(tmp, folder, as_name))
            if n:
                done.append(part)
                if part == "bookmarks":
                    bookmarks_html(os.path.join(tmp, folder, "bookmarks.tsv"),
                                   os.path.join(tmp, folder, "bookmarks.html"))
        if not done:
            fail("There is nothing to export in what was chosen.")
        with open(os.path.join(tmp, "manifest.json"), "w") as f:
            json.dump({"app": "sparrow", "version": 1, "made": stamp, "parts": done}, f)
        if form == "zip":
            part_file = dest + ".part"
            fd = os.open(part_file, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
            try:
                with os.fdopen(fd, "wb") as raw, zipfile.ZipFile(raw, "w", zipfile.ZIP_DEFLATED) as z:
                    for root, _, names in os.walk(tmp):
                        for name in names:
                            p = os.path.join(root, name)
                            z.write(p, os.path.relpath(p, tmp))
                    z.close()
                    raw.flush()
                    os.fsync(raw.fileno())
                os.replace(part_file, dest)
            except BaseException:          # a full disk: leave no half export behind
                os.unlink(part_file)
                raise
            print(dest)
        else:
            base = os.path.join(dest, "sparrow-data-" + stamp)
            out, n = base, 1
            while os.path.lexists(out):
                n += 1
                out = "%s-%d" % (base, n)
            try:
                shutil.copytree(tmp, out)
                os.chmod(out, 0o700)
            except OSError as e:           # as above; one reason is enough, not one for every file
                shutil.rmtree(out, ignore_errors=True)
                why = e.args[0][0][2] if isinstance(e, shutil.Error) and e.args and e.args[0] else e
                fail("The export could not be written: %s" % str(why)[:300])
            print(out)


class Export:
    """Reading a zip file or a folder the same way."""

    def __init__(self, path):
        self.zip = None
        self.root = path
        if os.path.isfile(path):
            try:
                self.zip = zipfile.ZipFile(path)
            except zipfile.BadZipFile:
                fail("That file is not a zip file.")
            if sum(i.file_size for i in self.zip.infolist()) > LIMIT:
                fail("That file is too large.")
        try:
            manifest = json.loads(self.read("manifest.json"))
        except (KeyError, OSError, ValueError):
            manifest = {}
        if not isinstance(manifest, dict) or manifest.get("app") != "sparrow":
            fail("That is not a Sparrow data export.")

    def read(self, name):
        if self.zip:
            return self.zip.read(name)
        p = os.path.join(self.root, name)
        if os.path.islink(p) or not os.path.isfile(p):
            raise OSError("not a file")
        with open(p, "rb") as f:
            return f.read(min(LIMIT, os.fstat(f.fileno()).st_size + 1))   # that much is set aside

    def open(self, name):
        return self.zip.open(name) if self.zip else open(os.path.join(self.root, name), "rb")

    def names(self, prefix):
        """Files under a subfolder; anything that could step outside it is skipped."""
        if self.zip:
            found = [i.filename for i in self.zip.infolist()
                     if not i.is_dir() and not stat.S_ISLNK(i.external_attr >> 16)]
        else:
            found = []
            for root, _, names in os.walk(os.path.join(self.root, prefix)):
                found += [os.path.relpath(p, self.root) for p in (os.path.join(root, n) for n in names)
                          if not os.path.islink(p) and os.path.isfile(p)]    # a pipe would never end
        return [n for n in found if n.startswith(prefix + "/") and
                all(p not in ("", ".", "..") for p in n.split("/")) and "\\" not in n]

    def parts(self):
        found = []
        for part in PARTS:
            folder, files = LAYOUT[part]
            tops = ["%s/%s" % (folder, f[2]) for f in files]
            if any(m.startswith(t + "/") if os.path.basename(t) in FOLDERS else m == t
                   for m in self.names(folder) for t in tops):
                found.append(part)
        return found


def check_cookies(path):
    """The engine cannot open any page with a damaged one."""
    try:
        db = sqlite3.connect(path)
        good = db.execute("PRAGMA quick_check(1)").fetchone() == ("ok",) and not db.execute(
            "SELECT 1 FROM moz_cookies WHERE name IS NULL OR value IS NULL OR host IS NULL "
            "OR path IS NULL LIMIT 1").fetchone()
        db.close()
    except sqlite3.Error:
        good = False
    if not good:
        fail("The cookies in that export are damaged. Import it without them.")


def stage(path, confdir, datadir, parts):
    x = Export(path)
    out = {"conf": os.path.join(confdir, "restore-pending"),
           "data": os.path.join(datadir, "restore-pending")}
    for d in out.values():
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d, mode=0o700)
    try:
        stage_files(x, out, parts)
    except BaseException:                  # a full disk, a damaged zip: do not leave it full
        for d in out.values():
            shutil.rmtree(d, ignore_errors=True)
        raise


def stage_files(x, out, parts):
    count = 0
    for part in parts:
        folder, files = LAYOUT[part]
        inside = x.names(folder)
        for kind, name, as_name in files:
            top = "%s/%s" % (folder, as_name)
            for member in inside:
                if not (member.startswith(top + "/") if as_name in FOLDERS else member == top):
                    continue
                target = os.path.join(out[kind], name + member[len(top):])
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with x.open(member) as src, open(target, "wb") as f:
                    shutil.copyfileobj(src, f, 1 << 18)
                os.chmod(target, 0o600)
                if name == "cookies.sqlite":
                    check_cookies(target)
                count += 1
    if not count:
        fail("Nothing of what was chosen is in that export.")
    print(count)


# ---------- other browsers ----------

HOME = os.path.expanduser("~")
CHROMIUM = [("Google Chrome", [".config/google-chrome"]),
            ("Chromium", [".config/chromium", "snap/chromium/common/chromium",
                          ".var/app/org.chromium.Chromium/config/chromium"]),
            ("Brave", [".config/BraveSoftware/Brave-Browser",
                       ".var/app/com.brave.Browser/config/BraveSoftware/Brave-Browser"]),
            ("Microsoft Edge", [".config/microsoft-edge"]),
            ("Vivaldi", [".config/vivaldi"]),
            ("Opera", [".config/opera"]),
            ("Falkon", [".config/falkon/profiles"])]
FIREFOX = [("Firefox", [".mozilla/firefox", ".config/mozilla/firefox",    # the second from version 147 on
                        ".var/app/org.mozilla.firefox/config/mozilla/firefox",
                        "snap/firefox/common/.mozilla/firefox",
                        ".var/app/org.mozilla.firefox/.mozilla/firefox"]),
           ("LibreWolf", [".librewolf", ".var/app/io.gitlab.librewolf-community/.librewolf"]),
           ("Waterfox", [".waterfox"]),
           ("Pale Moon", [".moonchild productions/pale moon"]),
           ("SeaMonkey", [".mozilla/seamonkey"])]


def browsers():
    found = []
    for name, roots in CHROMIUM:
        for root in roots:
            root = os.path.join(HOME, root)
            for pattern in ("Bookmarks", "*/Bookmarks", "bookmarks.json", "*/bookmarks.json"):
                for p in sorted(glob.glob(os.path.join(glob.escape(root), pattern))):
                    profile = os.path.basename(os.path.dirname(p))
                    label = name if os.path.dirname(p) == root else "%s (%s)" % (name, profile)
                    found.append({"name": label, "kind": "chromium", "path": p, "cookies": ""})
    for name, roots in FIREFOX:
        for root in roots:
            for p in sorted(glob.glob(os.path.join(glob.escape(os.path.join(HOME, root)), "*", "places.sqlite"))):
                folder = os.path.dirname(p)
                profile = os.path.basename(folder).split(".", 1)[-1]
                cookies = os.path.join(folder, "cookies.sqlite")
                found.append({"name": "%s (%s)" % (name, profile), "kind": "firefox", "path": p,
                              "cookies": cookies if os.path.isfile(cookies) else ""})
    print(json.dumps(found))


def web(url):
    return isinstance(url, str) and url.startswith(("http://", "https://")) and len(url) < 4000


def clean(s):
    return " ".join(str(s or "").replace("\0", " ").split())


def emit(url, title, folder, fav):
    if web(url) and not any(c in url for c in "\t\r\n\0"):
        print("%s\t%s\t%s\t%d" % (url, clean(title), clean(folder), fav))


def chromium_bookmarks(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        roots = json.load(f).get("roots", {})

    def walk(node, folder, bar, depth):
        if not isinstance(node, dict) or depth > 30:
            return
        if node.get("type") == "url" or ("url" in node and "children" not in node):
            emit(node.get("url"), node.get("name"), folder, bar and depth == 1)
            return
        for child in node.get("children") or []:
            inner = folder
            if isinstance(child, dict) and child.get("children") is not None:
                name = clean(child.get("name"))
                inner = "%s / %s" % (folder, name) if folder else name
            walk(child, inner, bar, depth + 1)

    for key, node in roots.items():
        walk(node, "", key == "bookmark_bar", 0)


def open_copy(path, tmp):
    """The other browser may be running and holding its database: read a copy."""
    copy = os.path.join(tmp, "db.sqlite")
    shutil.copyfile(path, copy)
    if os.path.isfile(path + "-wal"):
        shutil.copyfile(path + "-wal", copy + "-wal")
    db = sqlite3.connect(copy)
    db.text_factory = lambda b: b.decode("utf-8", "replace")   # one odd title must not end it all
    return db


def firefox_bookmarks(path):
    with tempfile.TemporaryDirectory() as tmp:
        db = open_copy(path, tmp)
        nodes = {r[0]: r for r in db.execute(
            "SELECT b.id, b.type, b.parent, b.title, b.position, p.url, b.guid "
            "FROM moz_bookmarks b LEFT JOIN moz_places p ON b.fk = p.id")}
        db.close()
    roots = {"root________", "menu________", "toolbar_____", "unfiled_____", "mobile______"}
    for node in sorted(nodes.values(), key=lambda r: (r[2] or 0, r[4] or 0)):
        ident, kind, parent, title, _, url, guid = node
        if kind != 1:
            continue
        folders, p, seen, bar, tags = [], parent, 0, False, False
        while p in nodes and seen < 30:
            g = nodes[p][6]
            tags = tags or g == "tags________"
            bar = bar or (seen == 0 and g == "toolbar_____")
            if g not in roots:
                folders.append(clean(nodes[p][3]))
            p, seen = nodes[p][2], seen + 1
        if not tags:
            emit(url, title, " / ".join(reversed(folders)), bar)


def cookies(path):
    now = datetime.datetime.now().timestamp()
    with tempfile.TemporaryDirectory() as tmp:
        db = open_copy(path, tmp)
        columns = {r[1] for r in db.execute("PRAGMA table_info(moz_cookies)")}
        query = ("SELECT host, path, name, value, expiry, isSecure, isHttpOnly, %s FROM moz_cookies"
                 % ("sameSite" if "sameSite" in columns else "0"))
        if "originAttributes" in columns:
            query += " WHERE originAttributes = ''"        # not those of containers
        for host, p, name, value, expiry, secure, only, same in db.execute(query):
            try:
                expiry = int(expiry or 0)
            except ValueError:
                continue
            if expiry > 10 ** 11:                          # newer versions use milliseconds
                expiry //= 1000
            cells = [host, p, name, value]
            if expiry <= now or any(not isinstance(c, str) or "\t" in c or "\n" in c or "\0" in c or "\ufffd" in c
                                    for c in cells):
                continue
            print("\t".join(cells + [str(expiry), str(int(bool(secure))), str(int(bool(only))),
                                     str(int(same or 0))]))
        db.close()


def main(argv):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")     # whatever the system's language
    try:
        cmd = argv[0]
        if cmd == "export":
            export(argv[1], argv[2], argv[3], argv[4], [p for p in argv[5].split(",") if p in PARTS])
        elif cmd == "inspect":
            print(",".join(Export(argv[1]).parts()))
        elif cmd == "stage":
            stage(argv[1], argv[2], argv[3], [p for p in argv[4].split(",") if p in PARTS])
        elif cmd == "browsers":
            browsers()
        elif cmd == "bookmarks":
            {"firefox": firefox_bookmarks, "chromium": chromium_bookmarks}[argv[1]](argv[2])
        elif cmd == "cookies":
            cookies(argv[1])
        else:
            fail("unknown command")
    except Exception as e:                 # a damaged file can bring any of a dozen kinds
        fail("%s: %s" % (type(e).__name__, e))


if __name__ == "__main__":
    main(sys.argv[1:])
