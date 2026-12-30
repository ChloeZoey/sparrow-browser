# Full disks, read-only and missing folders, odd paths. Needs three small file systems, /tmp/small1..3
# (see broken.sh). broken-disk.py [scenario-filter]
import importlib, os, re, sys, time, glob, random, shutil, subprocess, filecmp
sys.path.insert(0, os.environ["T"]); lib = importlib.import_module("broken-lib")
say, url, wait = lib.say, lib.url, lib.wait
ALL = {}
def scenario(f): ALL[f.__name__] = f; return f
def nap(s): time.sleep(s * lib.SLOW)


def small(lane, template="/tmp/good"):
    """The lane's home on its own small disk."""
    d = "/tmp/small%d" % (int(lane.name[1:]) + 1)
    for n in os.listdir(d): subprocess.run("chmod -R u+rwX '%s/%s'; rm -rf '%s/%s'" % (d, n, d, n), shell=True)
    lane.disk = d
    lane.profile(template); h = d + "/home"
    shutil.move(lane.home, h); at(lane, h)

def at(lane, h):
    lane.home = h
    lane.conf, lane.data, lane.cache = (h + "/" + x + "/sparrow" for x in (".config", ".local/share", ".cache"))

def fill(lane, leave=0):
    v = os.statvfs(lane.disk); n = v.f_bavail * v.f_frsize - leave
    with open(lane.disk + "/filler", "ab", buffering=0) as f:
        try:
            while n > 0: n -= f.write(b"F" * min(n, 1 << 20))
        except OSError: pass
def free(lane): os.remove(lane.disk + "/filler")
def text(p):
    try: return open(p, "rb").read()
    except OSError as e: return repr(e).encode()
KEEP = ("conf", "config.ini"), ("conf", "sites.ini"), ("conf", "custom-lists.ini"), ("data", "bookmarks"), ("data", "session"), ("data", "setup.ini")
def keep(lane): return {n: text(getattr(lane, w) + "/" + n) for w, n in KEEP}
def differ(a, b): return ", ".join("%s %d->%d" % (n, len(a[n]), len(b[n])) for n in a if a[n] != b[n]) or "nothing"
def litter(lane): return [r for r in lib.tree(lane.home) if re.search(r"\.[A-Z0-9]{6}$|\.tmp$|\.part$|export-", r)]


@scenario
def full_at_start(lane):
    small(lane); fill(lane); a = keep(lane)
    lane.start(url("a")); ok = lane.shows("a"); nap(1); lane.shot("full-start")
    lane.front(); lane.key("ctrl+d"); nap(0.7); lane.shot("full-bookmark")
    lane.go(url("b")); ok2 = lane.shows("b"); q = lane.quit(); b = keep(lane)
    say("full at start: page %s, second page %s, ended in %s s; changed: %s; litter %s; said %s" % (ok, ok2, q, differ(a, b), litter(lane), lane.said()[:300]))
    free(lane); lane.start(); nap(2); say("   after freeing: tabs %s, %s" % (lane.title(), text(lane.data + "/session")[:40])); lane.quit()

@scenario
def full_first_start(lane):
    small(lane, None); fill(lane)
    lane.start(url("a"), env={"SPARROW_FILTERS": "/tmp/good/.local/share/sparrow/filters"}); ok = lane.shows("a"); nap(0.5); lane.shot("full-first")
    say("first start on a full disk: page %s; ads asked for: %s; said %s; ended %s" % (ok, "/blockme/a.gif" in lib.seen, lane.said()[:400], lane.quit()))

@scenario
def full_first_setup(lane):         # with the first-launch set-up, as a user sees it
    small(lane, None); fill(lane)
    lane.start(env={"SPARROW_FILTERS": "/tmp/good/.local/share/sparrow/filters", "SPARROW_SKIP_SETUP": None}); nap(6); lane.shot("full-setup")
    w = lane.windows(); lane.quit(); lane.start(env={"SPARROW_FILTERS": "/tmp/good/.local/share/sparrow/filters", "SPARROW_SKIP_SETUP": None}); nap(4); lane.shot("full-setup2")
    say("first launch on a full disk: %s then %s; said %s" % (w, lane.windows(), lane.said()[:300])); lane.quit()

@scenario
def full_while_used(lane):
    small(lane); lane.start(url("a")); lane.shows("a"); nap(1); fill(lane); a = keep(lane)
    lane.front(); lane.key("ctrl+d"); nap(0.7); lane.shot("full-used-bookmark")
    for i in range(3): lane.key("ctrl+t"); nap(0.4); lane.go(url("t%d" % i)); lane.shows("t%d" % i)
    b = keep(lane); say("full while used: changed: %s; litter %s; alive %s" % (differ(a, b), litter(lane), lane.alive()))
    free(lane); lane.key("ctrl+d"); nap(0.5); lane.key("ctrl+t"); nap(0.6); q = lane.quit(); c = keep(lane)
    say("   after freeing: changed: %s; ended in %s; session %r" % (differ(a, c), q, c["session"][-60:]))

@scenario
def full_download(lane):
    small(lane); lane.start(url("a")); lane.shows("a"); nap(1); fill(lane, 3 << 20)
    lane.front(); lib.hold.set(); lane.go(url("/drip/20000/big.dat")); 
    wait(lambda: len(lane.windows()) > 1 or None, 6); nap(0.5); lane.shot("full-dl-ask"); lane.key("Return"); nap(3); lane.shot("full-dl")
    say("download on a full disk: windows %s; files %s; alive %s; said %s" % (lane.windows(),
        [(n, os.path.getsize(lane.home + "/Downloads/" + n)) for n in os.listdir(lane.home + "/Downloads")], lane.alive(), lane.said()[-300:]))
    lane.go(url("b")); say("   page after it: %s" % lane.shows("b"));  say("   ended %s" % lane.quit())

@scenario
def full_compile(lane):             # new block lists, no room for the compiled ones
    small(lane); shutil.rmtree(lane.cache + "/filters")
    for i in range(3): open(lane.data + "/filters/ads-%d.json" % i, "w").write("[" + ",".join(
        '{"trigger":{"url-filter":"block%s%d-%d"},"action":{"type":"block"}}' % ("me" if i == k == 0 else "x", i, k) for k in range(9000)) + ',{"trigger":{"url-filter":"blockme"},"action":{"type":"block"}}]')
    fill(lane, 300_000)
    lane.start(url("a")); ok = lane.shows("a", 40); nap(1); lane.shot("full-compile")
    say("compiling on a full disk: page %s after %.1f s; ads asked for: %s; said %s" % (ok, time.monotonic() - lane.began, "/blockme/a.gif" in lib.seen, lane.said()[:300]))
    lane.quit(); say("   left in the store: %s" % [(n, os.path.getsize(lane.cache + "/filters/" + n)) for n in os.listdir(lane.cache + "/filters")])
    free(lane); lib.seen.clear(); lane.start(url("a2")); say("   after freeing: page %s, ads asked for %s" % (lane.shows("a2", 40), "/blockme/a2.gif" in lib.seen)); lane.quit()

U = ["python3", "-I", lib.PROJ + "/tools/userdata.py"]
PARTS = "bookmarks,settings,sites,lists,tabs,cookies,sitedata"
def tool(*a): r = subprocess.run([*U, *a], capture_output=True, text=True); return r.returncode, (r.stdout.strip() + " | " + r.stderr.strip().split("\n")[-1])

@scenario
def full_export(lane):
    small(lane); out = lane.home + "/out.zip"; open(out, "w").write("an older export"); 
    for left in (0, 5000, 40000, 100000):
        fill(lane, left); r = tool("export", lane.conf, lane.data, out, "zip", PARTS)
        say("export with %d bytes free: %s; the older one there: %s; litter %s" % (left, r, text(out)[:15] == b"an older export", litter(lane))); free(lane)
        fill(lane, left); r = tool("export", lane.conf, lane.data, lane.home, "folder", PARTS)
        say("   as a folder: %s; left behind %s" % (r, [(d, len(lib.tree(d))) for d in glob.glob(lane.home + "/sparrow-data*")])); free(lane)
        for d in glob.glob(lane.home + "/sparrow-data*"): shutil.rmtree(d)

@scenario
def full_import(lane):
    small(lane); print(tool("export", lane.conf, lane.data, lane.disk + "/x.zip", "zip", PARTS))
    for left in (0, 5000, 60000):
        fill(lane, left); r = tool("stage", lane.disk + "/x.zip", lane.conf, lane.data, PARTS)
        say("staging with %d bytes free: %s; pending %s" % (left, r, [len(lib.tree(d + "/restore-pending")) for d in (lane.conf, lane.data)])); free(lane)

@scenario
def full_restore(lane):             # the staged import, carried out at a start on a full disk
    small(lane); tool("export", lane.conf, lane.data, lane.disk + "/x.zip", "zip", PARTS)
    open(lane.data + "/bookmarks", "w").write("http://now.example/\tNow\t\t0\n")
    r = tool("stage", lane.disk + "/x.zip", lane.conf, lane.data, PARTS); open(lane.data + "/restore-requested", "w").write("yes\n"); fill(lane)
    lane.start(url("a")); ok = lane.shows("a"); lane.quit()
    say("restore on a full disk: %s, page %s; bookmarks %d lines; before-restore: %s; pending: %s" % (r, ok, text(lane.data + "/bookmarks").count(b"\n"),
        sorted(lib.tree(lane.data + "/before-restore")), os.path.exists(lane.data + "/restore-pending")))

def settings_page(lane, i):         # Settings... is above Quit in the menu
    lane.front(); lane.click(882, 37); nap(0.6); lane.key("Up", "Up", "Return"); wait(lambda: "Sparrow settings" in lane.windows(), 6)
    lane.x_do("search", "--name", "^Sparrow settings$", "windowmove", "0", "0"); nap(1.5); lane.click(100, 83 + 31 * i); nap(0.8)

@scenario
def reset_full(lane):               # "Reset Sparrow completely" to get room on a full disk
    for full in (False, True):
        small(lane); c = lane.conf + "/config.ini"; s = open(c).read().replace("gpu=true", "gpu=false"); open(c, "w").write(s)
        was = lib.plant(lane)
        lane.start(url("a"), env={"SPARROW_NO_TEST_OFFER": "1"}); lane.shows("a"); nap(0.5); settings_page(lane, 10); lane.shot("reset-page-%d" % full)
        if full: fill(lane)
        lane.click(330, 434); nap(0.8); lane.shot("reset-ask-%d" % full); lane.key("alt+d"); nap(6); lane.shot("reset-done-%d" % full)
        left, cookie = lib.old_left(lane, was); b = text(lane.data + "/bookmarks"); say("reset, disk full %s: windows %s; bookmarks left %d, old login cookie still there: %s, settings kept %s; old files %d, left %d" % (full, lane.windows(), b.count(b"example/\t"), cookie, b"mark=kept" in text(c), len(was), len(left))); lane.clear()

@scenario
def export_window(lane):            # exporting as a folder to a disk that fills up, as a user sees it
    small(lane); c = lane.conf + "/config.ini"; s = open(c).read().replace("gpu=true", "gpu=false"); open(c, "w").write(s); os.makedirs(lane.disk + "/to")
    lane.start(url("a")); lane.shows("a"); nap(0.5); settings_page(lane, 8); lane.click(260, 188); nap(1); lane.shot("export-1"); fill(lane, 100_000)
    for k in ["Tab"] * 7 + ["Down"]: lane.key(k); time.sleep(0.1)
    nap(0.3); lane.shot("export-2"); lane.key("alt+e"); nap(1.5); lane.shot("export-3"); lane.type("/tmp/small%d/to" % (int(lane.name[1:]) + 1)); nap(0.6); lane.shot("export-4"); lane.key("Return"); nap(0.8); lane.shot("export-5"); lane.key("alt+s"); nap(2.5); lane.shot("export-6")
    say("export window: %s; left behind: %s" % (lane.windows(), [(d, len(lib.tree(d))) for d in glob.glob(lane.disk + "/to/*")]))

@scenario
def readonly_home(lane):
    lane.profile("/tmp/good"); h = lane.home; a = keep(lane)
    subprocess.run("chmod -R a-w '%s'" % h, shell=True); lane.start(url("a")); ok = lane.shows("a"); nap(1); lane.shot("ro-start")
    lane.front(); lane.key("ctrl+d"); nap(0.7); lane.shot("ro-bookmark"); lane.key("ctrl+t"); nap(0.5); lane.go(url("b")); ok2 = lane.shows("b"); m = [oct(os.stat(p).st_mode)[-3:] for p in (lane.conf, lane.data, lane.cache)]
    q = lane.quit(); say("read-only home: page %s, second %s, ended %s; changed %s; folder modes %s; said %s" % (ok, ok2, q, differ(a, keep(lane)), m, lane.said()[:400]))
    subprocess.run("chmod -R u+w '%s'" % h, shell=True)

@scenario
def no_home(lane):
    for what, env in (("HOME missing folder", {"HOME": "/nowhere/at/all"}), ("HOME not set", {"HOME": None}), ("HOME empty", {"HOME": ""}), ("HOME relative", {"HOME": "tmp/rel"}),
                      ("XDG to a file", {"XDG_CONFIG_HOME": "/etc/passwd", "XDG_DATA_HOME": "/etc/passwd", "XDG_CACHE_HOME": "/etc/passwd"}),
                      ("XDG_DATA_HOME on a read-only place", {"XDG_DATA_HOME": "/usr/share"}), ("XDG relative", {"XDG_CONFIG_HOME": "conf", "XDG_DATA_HOME": "data"}),
                      ("XDG all the same", {"XDG_CONFIG_HOME": "/tmp/one", "XDG_DATA_HOME": "/tmp/one", "XDG_CACHE_HOME": "/tmp/one"}),
                      ("TMPDIR missing", {"TMPDIR": "/nowhere"}), ("TMPDIR full", {"TMPDIR": "/tmp/small3"}), ("no XDG_RUNTIME_DIR", {"XDG_RUNTIME_DIR": None}), ("XDG_RUNTIME_DIR missing", {"XDG_RUNTIME_DIR": "/nowhere"})):
        lane.profile("/tmp/good"); n = "p" + str(abs(hash(what)) % 9999)
        if what == "TMPDIR full": lane.disk = "/tmp/small3"; fill(lane)
        lane.start(url(n), env=dict({"SPARROW_FILTERS": "/tmp/good/.local/share/sparrow/filters"}, **env)); ok = lane.shows(n); nap(0.5); lane.shot("odd-" + what.replace(" ", "-"))
        lane.front(); lane.key("ctrl+d"); nap(0.5); q = lane.quit(); say("%s: page %s, ended %s, ads asked for %s; said %s" % (what, ok, q, "/blockme/%s.gif" % n in lib.seen, lane.said()[:260].replace("\n", " / ")))

@scenario
def odd_paths(lane):
    for i, h in enumerate(["with space", "quote'\"s", "per%20cent%s%n", "new\nline", "Ünïcødé-日本", "$(touch x);`id`&", "bad\udcff\udcfebytes", "x" * 200, "-dash", "semi;colon?q#h"]):
        lane.profile("/tmp/good"); new = "/tmp/odd-%s-%d/%s" % (lane.name, i, h); os.makedirs(os.path.dirname(new)); shutil.move(lane.home, new); at(lane, new); a = keep(lane)
        n = "o%d" % i; lane.start(url(n)); ok = lane.shows(n); nap(0.5); lane.front(); lane.key("ctrl+d"); nap(0.5)
        lib.hold.set(); lane.go(url("/drip/50/%s.dat" % n)); wait(lambda: len(lane.windows()) > 1 or None, 6); nap(0.3); lane.key("Return"); nap(1.2)
        q = lane.quit(); g = tool("export", lane.conf, lane.data, new + "/e.zip", "zip", PARTS)
        lane.start(url(n + "again")); ok2 = lane.shows(n + "again"); lane.quit()
        say("home %r: page %s, again %s, ended %s, bookmarked %s, download %s, cookies %s, ads asked for %s, export %s; said %s" % (h[:30], ok, ok2, q, n.encode() in keep(lane)["bookmarks"],
            [(x, os.path.getsize(new + "/Downloads/" + x)) for x in os.listdir(new + "/Downloads")], text(lane.data + "/cookies.sqlite").count(b"127.0.0.1"), "/blockme/%s.gif" % n in lib.seen, g[0] or "ok", lane.said()[:200].replace("\n", " / ")))


if __name__ == "__main__":
    lib.serve(); first = lib.Lane("G"); lib.good_profile(first); first.x.kill()
    pick = re.compile(sys.argv[1] if len(sys.argv) > 1 else ".")
    lib.lanes_run([f for n, f in ALL.items() if pick.search(n)], lambda lane, f: f(lane), int(os.environ.get("LANES", "2")))
