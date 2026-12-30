# Odd systems and odd settings: no fonts or icons, languages, wrong clocks, very many bookmarks and tabs, few
# open files or processes, settings out of range. broken-odd.py [scenario-filter]; needs broken-shim.so
import importlib, os, re, sys, time, signal, random, shutil, subprocess, glob
sys.path.insert(0, os.environ["T"]); lib = importlib.import_module("broken-lib")
say, url, wait = lib.say, lib.url, lib.wait
ALL = {}
def scenario(f): ALL[f.__name__] = f; return f
def nap(s): time.sleep(s * lib.SLOW)
SHIM = os.environ.get("SHIM", lib.TT + "/broken-shim.so")
def rss(p):
    try: return int(re.search(r"VmRSS:\s+(\d+)", open("/proc/%d/status" % p).read())[1]) // 1024
    except (OSError, TypeError): return -1
def base(lane):
    lane.profile("/tmp/good"); os.remove(lane.data + "/gpu-trial"); c = lane.conf + "/config.ini"; s = open(c).read().replace("gpu=true", "gpu=false"); open(c, "w").write(s)
def settings(lane):                 # Settings... is above Quit in the menu
    lane.front(); lane.click(882, 37); nap(0.5); lane.key("Up", "Up", "Return"); return wait(lambda: "Sparrow settings" in lane.windows(), 5)
def pages(lane, name=None):         # every page of the settings window
    if not settings(lane): return "settings did not open"
    lane.x_do("search", "--name", "^Sparrow settings$", "windowmove", "0", "0"); nap(0.3)
    for i in range(11):
        lane.click(100, 86 + 31 * i); nap(0.35)
        if not lane.alive(): return "ENDED at settings page %d" % i
        if name: lane.shot("%s-%d" % (name, i))
    lane.key("Escape"); nap(0.2); return "all settings pages"

@scenario
def looks(lane):
    os.makedirs("/tmp/empty", exist_ok=True); os.makedirs("/tmp/loc", exist_ok=True); open("/tmp/fonts.conf", "w").write("<fontconfig><dir>/tmp/empty</dir><cachedir>/tmp/fc</cachedir></fontconfig>")
    subprocess.run(["localedef", "-i", "tr_TR", "-f", "UTF-8", "/tmp/loc/tr_TR.UTF-8"], capture_output=True)
    for what, env in (("no fonts", {"FONTCONFIG_FILE": "/tmp/fonts.conf"}), ("no icons", {"XDG_DATA_DIRS": "/tmp/empty"}), ("LANG=C", {"LANG": "C"}), ("LANG odd", {"LANG": "xx_YY.KOI8", "LC_ALL": "zz"}),
                      ("Turkish", {"LANG": "tr_TR.UTF-8", "LC_ALL": "tr_TR.UTF-8", "LOCPATH": "/tmp/loc"}), ("no LANG, no PATH", {"LANG": None, "PATH": None}), ("TZ odd", {"TZ": "Nowhere/Never"}), ("GTK theme missing", {"GTK_THEME": "NoSuchTheme:dark"})):
        base(lane); n = "l" + re.sub(r"\W", "", what); lane.start(url(n), env=env); ok = lane.shows(n); lane.front(); lane.key("ctrl+d"); nap(0.4); lane.key("Escape"); p = pages(lane); lane.shot("look-" + n)
        lane.go(url("SITEI")); say("%s: page %s, %s, next %s, ads asked for %s, ended %s; said %s" % (what, ok, p, lane.shows("SITEI"), "/blockme/%s.gif" % n in lib.seen, lane.quit(), lane.said()[:300].replace("\n", " / ")))

@scenario
def clocks(lane):
    now = time.time()
    for what, at in (("1970", 86400 * 10), ("2106", 2 ** 32 + 86400 * 9), ("2037", 2 ** 31 - 86400), ("2039", 2 ** 31 + 86400 * 365), ("back from 2106", None)):
        if at: base(lane)
        lane.start(url("c" + what[:4]), env={"LD_PRELOAD": SHIM, "SHIM_TIME": str(int(at - now)) if at else "0", "SPARROW_SKIP_SETUP": None}); ok = lane.shows("c" + what[:4]); lane.front(); lane.key("ctrl+d"); nap(0.4); lane.key("Escape"); p = pages(lane); a = cpu(lane); time.sleep(3); b = cpu(lane); lane.shot("clock-" + what.replace(" ", "-"))
        say("clock %s: page %s, %s, idle ticks %d, ended %s, setup.ini %r; said %s" % (what, ok, p, b - a, lane.quit(), open(lane.data + "/setup.ini").read(), lane.said()[:300].replace("\n", " / ")))
def cpu(lane):
    try: a = open("/proc/%d/stat" % lane.proc.pid).read().rsplit(")", 1)[1].split(); return int(a[11]) + int(a[12])
    except OSError: return -1

@scenario
def many_bookmarks(lane):
    for n in (5000, 100000):
        base(lane); open(lane.data + "/bookmarks", "w").write("".join("http://site%06d.example/a/b/c?d=%d\tA name of a page %d\tFolder %d\t%d\n" % (i, i, i, i % 50, i % 3 == 0) for i in range(n)))
        lane.start(url("m")); ok = lane.shows("m", 30); t0 = time.monotonic() - lane.began; m0 = rss(lane.proc.pid); lane.front()
        def timed(what, done, sec=30): t = time.monotonic(); what(); r = wait(done, sec, 0.02); return "%.1f s%s" % (time.monotonic() - t, "" if r else " (NOT)")
        size = os.path.getsize(lane.data + "/bookmarks"); a = timed(lambda: lane.key("ctrl+d"), lambda: os.path.getsize(lane.data + "/bookmarks") != size)
        b = timed(lambda: lane.key("ctrl+t"), lambda: lane.title().startswith("New tab")); c = timed(lambda: lane.key("ctrl+shift+o"), lambda: "Bookmarks" in lane.windows()); nap(1); lane.shot("many-%d" % n)
        d = timed(lambda: lane.type("site0049"), lambda: False, 1.5); c0 = cpu(lane); time.sleep(2); c1 = cpu(lane); lane.shot("many-%d-search" % n); lane.key("Escape", "Escape"); e = timed(lambda: lane.go(url("m2")), lambda: lane.title().startswith("m2"))
        say("%d bookmarks: start %.1f s %s, adding %s, new tab %s, window %s, page after %s, ticks after typing %d; memory of the window process %d -> %d MB; ended %s" % (n, t0, ok, a, b, c, e, c1 - c0, m0, rss(lane.proc.pid), lane.quit()))

@scenario
def many_tabs(lane):
    for n in (200, 1500):
        base(lane); open(lane.data + "/session", "w").write("%d\n" % (n // 2) + "".join(url("tab%d" % i) + "\n" for i in range(n)))
        lane.start(); ok = lane.shows("tab%d" % (n // 2), 40); t = time.monotonic() - lane.began; m = rss(lane.proc.pid); lane.front(); t1 = time.monotonic()
        for i in range(12): lane.key("ctrl+Tab"); time.sleep(0.05)
        ok2 = lane.shows("tab%d" % (n // 2 + 12), 15); t1 = time.monotonic() - t1; lane.shot("tabs-%d" % n); lane.key("ctrl+w"); nap(1); q = lane.quit()
        say("%d tabs: start %.1f s %s, 12 switches %.1f s %s, memory %d MB, processes %d, ended %s, saved %d" % (n, t, ok, t1, ok2, m, len(lane.pids()), q, open(lane.data + "/session").read().count("/tab")))

@scenario
def few_files(lane):
    for limit in (256, 100, 64, 1024):
        base(lane); lane.start(url("f"), wrap=["prlimit", "--nofile=%d:%d" % (limit, limit)]); ok = lane.shows("f"); lane.front(); got = 0
        for i in range(40 if limit != 1024 else 60):
            if not lane.alive(): break
            lane.key("ctrl+t"); time.sleep(0.12); lane.go(url("f%d" % i)); got += lane.shows("f%d" % i, 3)
            if got < i - 3: break
        fds = len(os.listdir("/proc/%d/fd" % lane.proc.pid)) if lane.alive() else -1; lane.shot("files-%d" % limit); lane.key("ctrl+d"); nap(0.5)
        say("%d open files: first page %s, %d more tabs opened, alive %s, in use %d, windows %s, saved %d; ended %s; said %s" % (limit, ok, got, lane.alive(), fds, lane.windows(), open(lane.data + "/session").read().count("/f"), lane.quit(), lane.said()[-300:].replace("\n", " / ")))

@scenario
def few_processes(lane):            # counted for the whole user, so on top of what runs already
    used = sum(int(l.split()[1]) for l in os.popen("ps -eLo user,nlwp --no-headers | sort -u | tail -1")) if False else 0
    for limit in (400, 120, 60):
        base(lane); lane.start(url("g"), wrap=["prlimit", "--nproc=%d:%d" % (limit, limit)]); ok = lane.shows("g", 8); lane.shot("procs-%d" % limit)
        say("%d processes and threads: page %s, alive %s code %s, ended %s; said %s" % (limit, ok, lane.alive(), lane.proc.poll(), lane.quit(), lane.said()[:400].replace("\n", " / ")))

BOOLS = "autoscroll bangs block-ads block-dangerous board-video-decoder cache-refresh clean-urls clear-cache-on-quit dark dark-invert downloads-close-when-done favicons gpc gpu gpu-copy hide-annoyances https-only javascript light-all light-video-output light-youtube lite low-bandwidth mobile parallel-compile prefetch-hover preload-login restore-session shield-count spare-process suggest-light threads warm-start".split()
OTHERS = "max-live-tabs cache-refresh-days list-update-days list-update-hour list-update-minute video-quality search search-engine page-cache homepage images user-agent dns-provider dns-url list-update bangs-custom".split()
MEM = "block-third-party-scripts click-frames no-background-workers no-jit system-allocator".split()
VALUES = {"negative": "-1", "huge": "99999999999999999999999", "2^31": "2147483648", "min": "-2147483648", "zero": "0", "word": "banana", "nothing": "", "float": "1e300", "nan": "nan", "list": "a;b;;c;=;%s%n%d;", "long": "x" * 300000,
          "escapes": "\\s\\n\\t\\r\\\\ \\q", "unicode": "\u202eİıß日本\U0001F426", "script": "javascript:alert(1)", "newline": "a\\r\\nX-Injected: yes", "url": "https://%s%n%x/%zz?%s&%s", "file": "file:///etc/passwd", "percent": "%n%n%n%s%s%s", "true": "true"}
@scenario
def settings_a(lane): settings_range(lane, 0)
@scenario
def settings_b(lane): settings_range(lane, 1)
@scenario
def settings_c(lane): settings_range(lane, 2)
def settings_range(lane, part):     # every setting at once to the same nonsense, then every page of Settings
    for what, v in list(VALUES.items())[part::3]:
        base(lane); open(lane.conf + "/config.ini", "w").write("[browser]\n" + "".join("%s=%s\n" % (k, v) for k in OTHERS + (BOOLS if what != "true" else [b for b in BOOLS if b not in ("gpu", "threads", "https-only")])) + "[memory]\n" + "".join("%s=%s\n" % (k, v) for k in MEM) + "[light-versions]\nexample.com=%s\n127.0.0.1=%s\n" % (v, v))
        s = open(lane.conf + "/sites.ini", "a"); s.write("[127.0.0.1]\n" + "".join("%s=%s\n" % (k, v) for k in "adblock annoyances javascript mobile images light dark lite frames ads".split())); s.close(); n = "v" + re.sub(r"\W", "", what)
        lane.start(url(n), env={"SPARROW_SKIP_SETUP": None}); ok = lane.shows(n, 15); p = "-"
        if ok: p = pages(lane, "set-" + n if what in ("long", "list") else None); lane.shot("range-" + n); lane.front(); lane.key("ctrl+t"); nap(0.6); lane.shot("range-tab-" + n); lane.go(url("w" + n)); ok2 = lane.shows("w" + n, 6); lane.key("alt+Home"); 
        else: lane.shot("range-" + n); ok2 = False
        nap(0.5); alive = lane.alive(); say("settings %s: page %s, %s, new tab and page %s, alive %s (%s), ended %s; said %s" % (what, ok, p, ok2, alive, lane.proc.poll(), lane.quit(), "/ ".join(l for l in lane.said().split("\n") if l.strip())[:400]))


if __name__ == "__main__":
    lib.serve(); first = lib.Lane("G"); lib.good_profile(first); first.x.kill()
    pick = re.compile(sys.argv[1] if len(sys.argv) > 1 else ".")
    lib.lanes_run([f for n, f in ALL.items() if pick.search(n)], lambda lane, f: f(lane), int(os.environ.get("LANES", "3")))
