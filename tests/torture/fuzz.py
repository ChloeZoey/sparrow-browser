#!/usr/bin/env python3
"""Hostile input for the Python helpers of Sparrow (tools/make-filters.py and userdata.py),
called directly. See fuzz.sh; to be run in a cage, with -I.

  fuzz.py KIND SECONDS SEED OUT [FUZZ]     KIND: lists, security, clean, exports, browsers

Faults: an exception that is not an exit with a message, much time or memory, a file outside
the folders it may write to, broken promises about the result, and (with FUZZ, the program made
from fuzz.c) lists that the engine refuses as a whole. The inputs are kept in OUT."""
import builtins, collections, contextlib, importlib.util, io, json, os, random, re, resource, shutil
import signal, sqlite3, stat, subprocess, sys, tempfile, time, traceback, zipfile

PROJ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
kind, seconds, seed, out = sys.argv[1], float(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
fuzz = sys.argv[5] if len(sys.argv) > 5 else None
R = random.Random(seed)
fails = collections.Counter()
MB = int(os.environ.get("FUZZ_MB", 3000))       # 1200: as on a computer with little memory
resource.setrlimit(resource.RLIMIT_AS, (MB << 20, MB << 20))


def tool(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), "%s/tools/%s.py" % (PROJ, name))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def fail(name, what, data=None):
    fails[name] += 1
    n = fails[name]
    if n > 4:
        return
    print("FAIL %s: %s" % (name, str(what)[:300]), flush=True)
    if data is not None:
        p = "%s/%s.%s.%d.input" % (out, kind, re.sub(r"[^A-Za-z0-9-]+", "_", name)[:50], n)
        with open(p, "wb") as f:
            f.write(data if isinstance(data, bytes) else data.encode("utf-8", "surrogatepass"))


class Slow(Exception):
    pass


def alarm(*_):
    raise Slow()


signal.signal(signal.SIGALRM, alarm)


def call(name, data, f, *args, limit=20):
    """f's answer; ("exit", message) if it ended with a message; None if it broke."""
    said, err = io.StringIO(), io.StringIO()
    before = time.process_time()
    signal.alarm(limit)
    try:
        with contextlib.redirect_stdout(said), contextlib.redirect_stderr(err):
            r = f(*args)
        r = ("ok", r, said.getvalue())
    except SystemExit as e:
        r = ("exit", e.code, err.getvalue())
    except Slow:
        fail(name + " does not end", "%d s" % limit, data)
        return None
    except BaseException as e:
        at = [t for t in traceback.extract_tb(e.__traceback__) if "/tools/" in t.filename]
        fail("%s: %s in %s" % (name, type(e).__name__, at[-1].name if at else "?"),
             "%s, line %d" % (e, at[-1].lineno if at else 0), data)
        return None
    finally:
        signal.alarm(0)
    took = time.process_time() - before
    if took > 2:
        fail(name + " slow", "%.1f s for %d bytes" % (took, len(data or "")), data)
    return r


ODD = ["\x00", "\x01", "\x0b", "\x0c", "\x1c", "\x1f", "\x7f", "\x85", "\u2028", "\u202e", "\ufeff", "\ufffd", "\ud83d\ude00", "\u4f60",
       "\\", "\"", "'", "/", "//", "*", "**", "^", "^^^", "|", "||", "@@", "$", ",", "~", "=", "#", "##", "#@#", "#?#", "[", "]", "(", ")", "{", "}",
       "{1}", "+", "?", ".", "..", "-", "_", " ", "\t", "%", "<", ">", "&", ";", ":", "!", "a", "A", "0", "\\Q", "\\E", "\\d", "(?i)"]


def mutate(s, words, times=None):
    for _ in range(times or R.choice((1, 1, 2, 3, 8))):
        i = R.randrange(len(s) + 1)
        c = R.randrange(7)
        if c < 3:
            w = R.choice(words) if R.random() < .6 else R.choice(ODD)
            s = s[:i] + w * (1 if R.random() < .95 else R.choice((3, 30, 300))) + s[i:]
        elif c == 3:
            s = s[:i] + s[i + R.randint(1, 12):]
        elif c == 4:
            s = s[:i] + chr(R.choice((R.randrange(128), R.randrange(0x300), R.randrange(0xd800)))) + s[i + 1:]
        elif c == 5:
            j = R.randrange(len(s) + 1)
            s = s[:i] + s[min(i, j):max(i, j)] + s[i:]
        else:
            s = s[:i] + (s[i:i + 1].upper()) + s[i + 1:]
    return s


def flip(b, times):
    b = bytearray(b)
    for _ in range(times):
        c = R.randrange(4)
        i = R.randrange(len(b)) if b else 0
        if not b:
            break
        if c == 0:
            b[i] ^= 1 << R.randrange(8)
        elif c == 1:
            b[i] = R.choice((0, 1, 255, 127, 128, R.randrange(256)))
        elif c == 2 and R.random() < .3:
            del b[i:i + R.randint(1, 60)]
        else:
            b[i:i + 4] = R.choice((b"\xff\xff\xff\xff", b"\0\0\0\0", b"\xff\xff\xff\x7f", b"\1\0\0\0"))
    return bytes(b)


def end():
    for k, v in fails.most_common():
        print("%s: %d times: %s" % (kind, v, k))
    print("%s: seed %d, %d inputs, %d MB at most" % (kind, seed, inputs,
          resource.getrusage(resource.RUSAGE_SELF).ru_maxrss >> 10), flush=True)
    sys.exit(1 if fails else 0)


inputs = 0
until = time.monotonic() + seconds
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp(prefix="fuzzpy-")


# ---------- block lists ----------

GOOD = """||ads.example.com^
||example.org^$third-party
||example.net/ads/*$script,image,domain=a.example|~b.a.example
@@||good.example^$document
@@||cdn.example/lib.js$script,domain=x.example
/banner/*/img^
/^https?:\\/\\/[a-z]{4}\\.example/
|https://track.example/p?|
-ad-300x250.
&utm_x=$xmlhttprequest,~third-party
||x.example^$popup
||y.example^$~script,match-case
||frames.example^$subdocument,third-party
example.com##.ad-box
example.com,~www.example.com###banner > div:first-child
~news.example##.x
##.cookie-notice
##div[id^="ad"]
example.com#@#.cookie-notice
example.com#?#div:-abp-has(.ad)
example.com##+js(nowebrtc)
0.0.0.0 bad.example
127.0.0.1\tworse.example # note
:: six.example
0.0.0.0 one.example two.example three.example
plain.example
Upper.Example
! comment
# comment
[Adblock Plus 2.0]
@@||w.example^$generichide
b\xfccher.example##.ad
||b\xfccher.example^
example.*##.ad
""".split("\n")
WORDS = ["$script", "$domain=", "a.example", "|", "~", "third-party", "document", "popup", "image", "##", "#@#", ".ad", ":not(.x)", ":is(a,b)",
         ":nth-child(2n+1)", "::before", "[href=\"x\"]", "[a='b' i]", "||", "@@", "^", "*", "0.0.0.0 ", "*.example", "xn--a", "-", "a-.b", ".a", "a..b", "a.", "localhost"]


def host_blocked(host, rules):
    for r in rules:
        t = r["trigger"]
        if r["action"]["type"] != "block":
            continue
        try:
            if re.search(t["url-filter"], "https://%s/" % host):
                return True
        except re.error:
            pass
    return False


def lists():
    global inputs
    mf = tool("make-filters")
    saved, n = [], 0
    while time.monotonic() < until:
        lines = [R.choice(GOOD) for _ in range(R.randint(1, 60))]
        lines = [mutate(l, WORDS) if R.random() < .7 else l for l in lines]
        text = R.choice(("\n", "\n", "\r\n")).join(lines)
        if R.random() < .03:
            text = text * R.randint(2, 200)
        src, d = os.path.join(tmp, "list.txt"), os.path.join(tmp, "f")
        with open(src, "w", encoding="utf-8", errors="surrogatepass", newline="") as f:
            f.write(text)
        shutil.rmtree(d, ignore_errors=True)
        inputs += 1
        r = call("own list", text, mf.custom, d, "abc", src)
        if not r or r[0] == "exit":
            if r and "no usable" not in str(r[1]) and "web page" not in str(r[1]):
                fail("own list ends", r, text)
            continue
        rules = json.load(open(d + "/custom-abc-0.json"))
        hosts = open(d + "/custom-abc.hosts").read().split("\n")[:-1]
        for h in hosts:
            if not re.fullmatch(r"[a-z0-9.-]+", h):
                fail("host list", h, text)
        for rule in rules:
            t = rule["trigger"]
            for d2 in t.get("if-domain", []) + t.get("unless-domain", []):
                if not re.fullmatch(r"\*[a-z0-9.-]+", d2):
                    fail("site of a rule", d2, text)
            if rule["action"]["type"] == "block" and t["url-filter"] in (".*", ".", ""):
                fail("a rule blocks everything", rule, text)
        n += 1
        keep = os.path.join(tmp, "k%d.json" % n)
        shutil.copy(d + "/custom-abc-0.json", keep)
        shutil.copy(src, keep + ".txt")
        saved.append(keep)
        if fuzz and (len(saved) >= 200 or time.monotonic() >= until):
            compile_all(saved)
            saved = []


def refused(rules, why):
    half = os.path.join(tmp, "half.json")
    with open(half, "w") as f:
        json.dump(rules, f)
    return subprocess.run([fuzz, "compile", half], capture_output=True, text=True, errors="replace").stdout.strip().endswith(why)


def compile_all(files):
    p = subprocess.run([fuzz, "compile"] + files, capture_output=True, text=True, errors="replace", timeout=1200)
    if p.returncode:
        fail("the engine's compiler broke", "%d %s" % (p.returncode, p.stderr[-300:]))
    for line in p.stdout.splitlines():
        w = line.split(" ", 3)
        path = w[2].rstrip(":")
        if w[0] == "REFUSED":
            rules, why = json.load(open(path)), line.rpartition(": ")[2].strip()
            if why == "Empty extension.":       # nothing but selectors the engine does not know
                continue
            while len(rules) > 1:               # the one to blame
                a, b = rules[:len(rules) // 2], rules[len(rules) // 2:]
                if refused(a, why):
                    rules = a
                elif refused(b, why):
                    rules = b
                else:
                    break
            nul = len(rules) == 1 and "\0" in rules[0]["trigger"]["url-filter"]
            fail("the engine refuses a list" + (" with a NUL" if nul else ""), "%s: %s" % (line.partition(": ")[2], json.dumps(rules)[:250]), open(path + ".txt", "rb").read())
        elif float(w[1]) > 3:
            fail("the engine takes long over a list", line, open(path + ".txt", "rb").read())
    for f in files:
        os.unlink(f)
        os.unlink(f + ".txt")


# ---------- lists of dangerous sites, cleaning rules ----------

def security():
    global inputs
    mf = tool("make-filters")
    base = ["# Title: x", "# Updated: 2026-12-29T00:00:00Z"] + ["0.0.0.0 h%d.example" % i for i in range(130)]
    while time.monotonic() < until:
        lines = [mutate(l, ["0.0.0.0 ", "127.0.0.1\t", "a.example", "# Updated:", "#", " b.example"]) if R.random() < .3 else l for l in base]
        text = "\n".join(lines)
        mf.fetch = lambda url: text
        d = os.path.join(tmp, "sec")
        shutil.rmtree(d, ignore_errors=True)
        inputs += 1
        r = call("dangerous sites", text, mf.security, d)
        if not r or not os.path.exists(d + "/phishing.hosts"):
            continue
        got = open(d + "/phishing.hosts", encoding="utf-8").read().split("\n")[:-1]
        if got != sorted(set(got)) or len(got) < 100:
            fail("host list", len(got), text)
        have = set(got)
        for l in lines:
            m = re.fullmatch(r"0\.0\.0\.0 ([a-z0-9.-]+)", l)
            if m and m[1] not in have and m[1] not in mf.LOCAL:
                fail("a dangerous site is lost", l, text)
        for h in got:
            if re.search(r"\s", h):
                fail("not a host in the list", h, text)


def clean():
    global inputs
    mf = tool("make-filters")
    base = {"providers": {"p%d" % i: {"urlPattern": "^https?:\\/\\/(?:[a-z0-9-]+\\.)*?s%d\\.example" % i, "completeProvider": False,
            "rules": ["utm_[a-z]*", "ref"], "referralMarketing": ["tag"], "rawRules": ["\\/ref=[^/?]*"], "exceptions": ["^https?:\\/\\/x"],
            "redirections": ["^https?:\\/\\/a\\/\\?u=([^&]+)"], "forceRedirection": False} for i in range(101)}}
    base["providers"]["globalRules"] = {"urlPattern": ".*", "rules": ["(?:%3F)?utm(?:_[a-z_]*)?"]}
    text0 = json.dumps(base)
    while time.monotonic() < until:
        if R.random() < .5:
            text = mutate(text0, ["null", "[]", "{}", "1", "\"", ",", ":", "\\n", "\\t", "\\r", "\\u0000", "\\ud800", "\"rules\":"], 6)
        else:
            d = json.loads(text0)
            for _ in range(5):
                p = d["providers"][R.choice(list(d["providers"]))]
                p[R.choice(list(p))] = R.choice((None, [], 1, "x\ny", ["a\rb"], ["\ud800"], [None], {"a": 1}, ["x" * 9000], [["a"]], True))
            text = json.dumps(d)
        mf.fetch = lambda url: text
        d = os.path.join(tmp, "clean")
        shutil.rmtree(d, ignore_errors=True)
        inputs += 1
        r = call("cleaning rules", text, mf.clean_rules, d)
        if r and r[1]:
            for l in open(d + "/clean.rules", encoding="utf-8", newline="").read().split("\n")[:-1]:
                if not re.match(r"[PXQWD]\t", l) and l != "y":        # "x\ny" as the site of a group: skipped later
                    fail("cleaning rules: odd line", repr(l), text)


# ---------- exports, whole and damaged ----------

def tree(top):
    r = {}
    for root, dirs, names in os.walk(top):
        for n in dirs + names:
            p = os.path.join(root, n)
            st = os.lstat(p)
            r[p] = (st.st_mode, st.st_size, st.st_mtime_ns) if not stat.S_ISDIR(st.st_mode) else (st.st_mode, 0, 0)
    return r


def good_cookies(path):
    db = sqlite3.connect(path)
    db.execute("CREATE TABLE moz_cookies (id INTEGER PRIMARY KEY, name TEXT, value TEXT, host TEXT, path TEXT,"
               "expiry INTEGER, lastAccessed INTEGER, isSecure INTEGER, isHttpOnly INTEGER, sameSite INTEGER, originAttributes TEXT DEFAULT '')")
    for i in range(20):
        db.execute("INSERT INTO moz_cookies (name,value,host,path,expiry,lastAccessed,isSecure,isHttpOnly,sameSite) VALUES (?,?,?,?,?,1,1,0,0)",
                   ("n%d" % i, "v", ".h%d.example" % i, "/", 4000000000))
    db.commit()
    db.close()


NAMES = ["manifest.json", "bookmarks/bookmarks.tsv", "settings/config.ini", "site-settings/sites.ini", "block-lists/custom-lists.ini",
         "block-lists/custom/a.txt", "open-tabs/session", "cookies/cookies.sqlite", "site-data/storage/x/y", "site-data/localstorage/z.sqlite3",
         "site-data/databases/a/b", "site-data/serviceworkers/r"]
PATHS = ["../", "/", "//", "./", "..", "\\", "..\\", "site-data/storage/", "block-lists/custom/", "a", "\x00", "\n", "~", "x" * 300, "/x" * 200, "C:", "\u4f60"]


def exports():
    global inputs
    ud = tool("userdata")
    ck = os.path.join(tmp, "ck.sqlite")
    good_cookies(ck)
    ckb = open(ck, "rb").read()
    area = os.path.join(tmp, "area")
    while time.monotonic() < until:
        shutil.rmtree(area, ignore_errors=True)
        conf, data = area + "/conf", area + "/data"
        os.makedirs(conf)
        os.makedirs(data)
        inputs += 1
        contents = {n: (b'{"app": "sparrow", "version": 1}' if n == "manifest.json" else ckb if "cookies" in n else b"text\n") for n in NAMES}
        if R.random() < .2:
            contents["cookies/cookies.sqlite"] = flip(ckb, R.randint(1, 20))
        if R.random() < .1:
            contents["manifest.json"] = R.choice((b"[]", b"1", b"{", b"\xff\xfe", b'{"app":["sparrow"]}', b"[" * 100000, b'{"app": "sparrow", "x": ' + b"9" * 5000 + b"}"))
        odd = R.random() < .8
        if R.random() < .6:                     # a zip
            src = area + "/in.zip"
            b = io.BytesIO()
            import warnings
            warnings.simplefilter("ignore")
            with zipfile.ZipFile(b, "w", R.choice((zipfile.ZIP_DEFLATED, zipfile.ZIP_STORED, zipfile.ZIP_BZIP2, zipfile.ZIP_LZMA))) as z:
                for n, c in contents.items():
                    for again in range(R.choice((1, 1, 1, 2))):
                        name = mutate(n, PATHS, 1) if odd and n != "manifest.json" and R.random() < .4 else n
                        i = zipfile.ZipInfo(name[:60000])
                        if R.random() < .1:
                            i.external_attr = R.choice((0o120777, 0o040755, 0o010644, 0o4777)) << 16
                        try:
                            z.writestr(i, c, z.compression)
                        except (ValueError, UnicodeEncodeError):
                            pass
            raw = b.getvalue()
            if R.random() < .5:
                raw = flip(raw, R.choice((1, 1, 2, 5, 20)))
            if R.random() < .05:
                raw = raw[:R.randrange(len(raw))]
            with open(src, "wb") as f:
                f.write(raw)
            keep = raw
        else:
            src = area + "/in"
            for n, c in contents.items():
                p = os.path.join(src, n)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                x = R.random()
                try:
                    if odd and x < .1:
                        os.symlink(R.choice(("/etc/passwd", "../../secret", ".", "/", "nowhere", ck)), p)
                    elif odd and x < .13:
                        os.mkfifo(p)
                    elif odd and x < .17:
                        os.makedirs(p)
                    else:
                        with open(p, "wb") as f:
                            f.write(c)
                except FileExistsError:
                    pass
            if odd and R.random() < .3:         # a whole folder is a link
                n = R.choice(("site-data", "site-data/storage", "block-lists/custom", "settings"))
                shutil.rmtree(os.path.join(src, n), ignore_errors=True)
                os.makedirs(area + "/secret", exist_ok=True)
                open(area + "/secret/config.ini", "w").write("secret")
                os.symlink(area + "/secret", os.path.join(src, n))
            keep = json.dumps(sorted(tree(src).items()), default=str)
        before = tree(area)
        call("look at an export", keep, ud.Export, src)
        parts = [p for p in ud.PARTS if R.random() < .8]
        r = call("import", keep, ud.main, ["stage", src, conf, data, ",".join(parts)])
        now = tree(area)
        for p in now:
            if p in before and now[p] != before[p] or p not in before and not p.startswith((conf + "/restore-pending", data + "/restore-pending")):
                fail("a file outside its place", p, keep)
            if stat.S_ISLNK(now[p][0]) and p.startswith((conf, data)):
                fail("a link was brought in", p, keep)
            if p.startswith((conf, data)) and stat.S_ISREG(now[p][0]) and "secret" in open(p, errors="replace").read():
                fail("a linked folder is read", p, keep)
        for p in before:
            if p not in now:
                fail("a file is gone", p, keep)
        left = [p for p in now if p.startswith((conf + "/restore-pending", data + "/restore-pending"))]
        if (not r or r[0] == "exit") and left:
            fail("a failed import leaves files", left[:3], keep)
        c = data + "/restore-pending/cookies.sqlite"
        if r and r[0] == "ok" and os.path.exists(c):
            try:
                sqlite3.connect(c).execute("SELECT count(*), sum(length(host)+length(name)+length(value)) FROM moz_cookies").fetchone()
            except sqlite3.Error as e:
                fail("damaged cookies pass", e, keep)


# ---------- other browsers ----------

def places(path):
    db = sqlite3.connect(path)
    db.executescript("""CREATE TABLE moz_places (id INTEGER PRIMARY KEY, url LONGVARCHAR);
        CREATE TABLE moz_bookmarks (id INTEGER PRIMARY KEY, type INTEGER, fk INTEGER, parent INTEGER, position INTEGER, title LONGVARCHAR, guid TEXT);""")
    db.executemany("INSERT INTO moz_places VALUES (?,?)", [(i, "https://p%d.example/" % i) for i in range(30)])
    rows = [(1, 2, None, 0, 0, "", "root________"), (2, 2, None, 1, 0, "menu", "menu________"), (3, 2, None, 1, 1, "toolbar", "toolbar_____"),
            (4, 2, None, 1, 2, "tags", "tags________"), (5, 2, None, 3, 0, "Folder", "abc")]
    rows += [(10 + i, 1, i, R.choice((2, 3, 4, 5)), i, R.choice(("T%d" % i, None, "a\tb\nc", "x\x00y", "\u202e")), "g%d" % i) for i in range(30)]
    db.executemany("INSERT INTO moz_bookmarks VALUES (?,?,?,?,?,?,?)", rows)
    db.commit()
    db.close()


CHROME = {"roots": {"bookmark_bar": {"children": [{"type": "url", "name": "A", "url": "https://a.example/"}, {"type": "folder", "name": "F", "children": [
    {"type": "url", "name": "B\tb", "url": "https://b.example/"}]}], "name": "Bar", "type": "folder"}, "other": {"children": [], "type": "folder"}, "sync_metadata": "x"}}


def check_rows(name, r, cells, keep):
    if not r or r[0] == "exit":
        return
    try:
        r[2].encode("utf-8", "replace")
    except UnicodeError as e:
        fail(name + ": not UTF-8", e, keep)
    for l in r[2].split("\n")[:-1]:
        c = l.split("\t")
        if len(c) != cells:
            fail(name + ": a broken line", repr(l), keep)
        elif "\x00" in l:
            fail(name + ": a NUL, at which Sparrow stops reading", repr(l), keep)
        elif cells == 4 and not c[0].startswith(("http://", "https://")):
            fail(name + ": address", c[0], keep)


def browsers():
    global inputs
    ud = tool("userdata")
    p1, p2 = os.path.join(tmp, "places.sqlite"), os.path.join(tmp, "ck.sqlite")
    places(p1)
    good_cookies(p2)
    b1, b2, src = open(p1, "rb").read(), open(p2, "rb").read(), os.path.join(tmp, "in")
    sys.stdout.reconfigure(errors="replace")
    while time.monotonic() < until:
        inputs += 1
        c = R.randrange(3)
        if c == 0:
            if R.random() < .7:
                raw = mutate(json.dumps(CHROME), ["null", "[]", "{}", "1", "1e999", "\"", ",", ":", "\\u0000", "\\ud800", "\\n", "\"children\":", "\"url\":", "\"type\":", "[" * 3000], 3).encode("utf-8", "replace")
            else:
                raw = flip(json.dumps(CHROME).encode(), 5)
            if R.random() < .01:
                raw = b'{"roots":' + b'{"children":[' * R.choice((500, 20000)) + b"]}" * 500 + b"}"
            open(src, "wb").write(raw)
            check_rows("Chromium's bookmarks", call("Chromium's bookmarks", raw, ud.main, ["bookmarks", "chromium", src]), 4, raw)
        elif c == 1:
            raw = flip(b1, R.choice((0, 1, 2, 8, 40)))
            open(src, "wb").write(raw)
            check_rows("Firefox's bookmarks", call("Firefox's bookmarks", raw, ud.main, ["bookmarks", "firefox", src]), 4, raw)
        else:
            raw = flip(b2, R.choice((0, 1, 2, 8, 40)))
            open(src, "wb").write(raw)
            check_rows("Firefox's cookies", call("Firefox's cookies", raw, ud.main, ["cookies", src]), 8, raw)


class Said(io.StringIO):
    def reconfigure(self, **_):         # what userdata.py does with the real one
        pass


io.StringIO = Said
try:
    {"lists": lists, "security": security, "clean": clean, "exports": exports, "browsers": browsers}[kind]()
finally:
    shutil.rmtree(tmp, ignore_errors=True)
end()
