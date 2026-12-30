# Processes that die, hang or are missing; two Sparrows at once; the screen going away.
# broken-procs.py [scenario-filter]
import importlib, os, re, sys, time, signal, random, shutil, subprocess, glob
sys.path.insert(0, os.environ["T"]); lib = importlib.import_module("broken-lib")
say, url, wait = lib.say, lib.url, lib.wait
ALL = {}
def scenario(f): ALL[f.__name__] = f; return f
def nap(s): time.sleep(s * lib.SLOW)
def zap(pids, sig=signal.SIGKILL):
    for p in pids:
        try: os.kill(p, sig)
        except OSError: pass
def plain(lane):                    # without the graphics card, which a virtual screen cannot show
    lane.profile("/tmp/good"); os.remove(lane.data + "/gpu-trial"); c = lane.conf + "/config.ini"; s = open(c).read().replace("gpu=true", "gpu=false"); open(c, "w").write(s)
def fresh(lane, *a, **k): plain(lane); os.remove(lane.data + "/session"); lane.start(*a, **k)
WEB, NET = "WebKitWebProces", "WebKitNetworkPr"
def cpu(pid):
    try: a = open("/proc/%d/stat" % pid).read().rsplit(")", 1)[1].split(); return int(a[11]) + int(a[12])
    except OSError: return -1


@scenario
def page_killed(lane):              # in every state, then: can one go on?
    for state in ("idle", "loading", "alert", "busy", "download", "private"):
        fresh(lane, url("start")); lane.shows("start"); lane.front(); n = "p-" + state
        if state == "private": lane.key("ctrl+shift+p"); nap(1)
        lane.go(url({"loading": "hang", "alert": "alert", "busy": "busy", "download": "/drip/9000/f.dat"}.get(state, "idle"))); nap(1.5)
        if state == "download": lane.key("Return"); nap(1)
        before = lane.pids(WEB); zap(before); nap(1); lane.shot(n)
        after = lane.pids(WEB); t = lane.title(); lane.front(); lane.go(url("after-" + state)); ok = lane.shows("after-" + state, 6)
        say("page process killed, %s: %d killed, %d right after; title %r; next page %s; alive %s; windows %s; ended in %s" % (state, len(before), len(after), t, ok, lane.alive(), lane.windows(), lane.quit()))

@scenario
def page_killed_often(lane):        # the engine or Sparrow may start it again and again by itself
    fresh(lane, url("start")); lane.shows("start"); lane.front()
    for i in range(15):
        zap(lane.pids(WEB)); time.sleep(0.15)
        if i % 3 == 0: lane.key("ctrl+r")
    nap(2); a = cpu(lane.proc.pid); time.sleep(3); b = cpu(lane.proc.pid); lane.shot("killed-often"); lane.go(url("after")); say("page process killed 15 times: next page %s, idle ticks in 3 s %d, page processes %d, ended in %s" % (lane.shows("after", 8), b - a, len(lane.pids(WEB)), lane.quit()))

@scenario
def link_after_crash(lane):         # the "Load it again" link, and Ctrl+R
    fresh(lane, url("start?q=%22%3Cb%3E'&x=1")); wait(lambda: lane.title().startswith("start"), 10); lane.front(); zap(lane.pids(WEB)); nap(1); lane.shot("crash-page")
    lib.seen.clear(); lane.click(65, 183); ok = wait(lambda: any(x.startswith("/start") for x in lib.seen), 5); nap(0.5); lane.shot("crash-again"); say("Load it again: asked for %s" % [x for x in lib.seen if "start" in x][:2])
    zap(lane.pids(WEB)); nap(1); lib.seen.clear(); lane.key("ctrl+r"); wait(lambda: any(x.startswith("/start") for x in lib.seen), 5); say("Ctrl+R after a crash: asked for %s, title %r; %s" % ([x for x in lib.seen if "start" in x][:2], lane.title(), lane.quit()))

@scenario
def network_killed(lane):
    for state in ("idle", "loading", "download", "asking", "private", "often"):
        fresh(lane, url("start")); lane.shows("start"); lane.front()
        if state == "private": lane.key("ctrl+shift+p"); nap(1)
        lane.go(url({"loading": "hang", "download": "/drip/9000/f.dat", "asking": "/drip/9000/f.dat"}.get(state, "idle"))); nap(1.5)
        if state == "download": lane.key("Return"); nap(1)
        for _ in range(12 if state == "often" else 1):
            zap(lane.pids(NET)); time.sleep(0.2)
            if state == "often": lane.key("ctrl+r")
        nap(3); lane.shot("n-" + state); w = lane.windows()
        if state == "asking": lane.key("Return"); nap(1); lane.shot("n-asking2")
        if state == "download": lane.key("Escape"); nap(0.3)
        lane.front(); lane.go(url("after-" + state)); ok = lane.shows("after-" + state, 8)
        say("network process killed, %s: windows %s; next page %s; alive %s; files %s; ended in %s; %s" % (state, w, ok, lane.alive(), os.listdir(lane.home + "/Downloads"), lane.quit(), lane.said()[-200:].strip()))

@scenario
def stopped(lane):                  # a process that hangs instead (swapping, a dead disk)
    for who, name in (("page", WEB), ("network", NET), ("both", "WebKit")):
        fresh(lane, url("start")); lane.shows("start"); lane.front(); nap(0.5); zap(lane.pids(name), signal.SIGSTOP)
        t = time.monotonic(); lane.key("ctrl+t"); new = bool(wait(lambda: lane.title().startswith("New tab"), 5)); t = time.monotonic() - t
        lane.go(url("other")); ok = lane.shows("other", 5); nap(1); lane.shot("s-" + who); q = None; began = time.monotonic(); lane.proc.terminate()
        try: lane.proc.wait(15 * lib.SLOW); q = time.monotonic() - began
        except subprocess.TimeoutExpired: pass
        nap(2); left = [(p, open("/proc/%d/comm" % p).read().strip()) for p in lane.pids()]
        zap(lane.pids(), signal.SIGCONT); nap(1); say("%s process stopped: new tab %s after %.1f s; a page there %s; ended in %s; left running 2 s later %s, after going on %d" % (who, new, t, ok, q, left, len(lane.pids())))

@scenario
def sleeping_tab(lane):             # killed while a tab is being woken
    plain(lane); lane.start(); wait(lambda: lane.title().startswith("tab1"), 10); lane.front(); r = random.Random(3)
    for i in range(25):
        lane.key("ctrl+%d" % r.randint(1, 5)); time.sleep(r.uniform(0, 0.25)); zap(lane.pids(r.choice((WEB, NET))))
    nap(1); lane.key("ctrl+3"); nap(1); lane.key("ctrl+r"); ok = lane.shows("tab2", 8); lane.shot("sleeping"); say("25 kills while tabs woke: alive %s, tab loads %s, ended in %s, session %d tabs" % (lane.alive(), ok, lane.quit(), open(lane.data + "/session").read().count("/tab")))

@scenario
def screen_gone(lane):
    other = lib.Lane("X"); other.profile("/tmp/good"); other.start(url("start")); other.shows("start"); nap(1); other.x.kill(); t = time.monotonic()
    try: other.proc.wait(10)
    except subprocess.TimeoutExpired: pass
    nap(2); say("screen gone: ended %s after %.1f s; left running %d; session kept %s; said %s" % (other.proc.poll(), time.monotonic() - t, len(other.pids()), "start" in open(other.data + "/session").read(), other.said()[-200:].strip())); other.clear()

FAKES = {"hangs": "sleep 9999", "garbage": "head -c 300000 /dev/urandom", "garbage-ok": "head -c 300000 /dev/urandom; exit 0", "fails": "echo 'no way' >&2; exit 3", "killed": "kill -9 $$", "loud": "yes | head -c 30000000"}
def fake(lane, program, how):       # a PATH in which one program misbehaves
    d = lane.home + "/fakebin"; os.makedirs(d, exist_ok=True)
    if how == "missing":
        for p in glob.glob(lib.TT + "/bin/*"):
            if not os.path.basename(p).startswith(program): os.symlink(p, d + "/" + os.path.basename(p))
        return d
    open(d + "/" + program, "w").write("#!/bin/bash\n" + FAKES[how] + "\n"); os.chmod(d + "/" + program, 0o755); return d + ":" + os.environ["PATH"]

@scenario
def python_bad_at_setup(lane):      # the first launch
    for how in ("missing", "hangs", "garbage", "fails", "killed"):
        lane.profile(); p = fake(lane, "python3", how); f = "/tmp/good/.local/share/sparrow/filters"
        lane.start(url("start"), env={"PATH": p, "SPARROW_SKIP_SETUP": None, "SPARROW_FILTERS": f, "SPARROW_SETUP_TIMEOUT": "4"}); ok = lane.shows("start", 5); nap(3); lane.shot("setup-" + how); lane.front()
        for _ in range(3): lane.key("Tab"); 
        say("first launch, python3 %s: page by itself %s, windows %s; ended in %s" % (how, ok, lane.windows(), lane.quit()))

@scenario
def update_bad(lane):               # updating the lists by hand or at start with a bad converter
    for how in ("hangs", "garbage-ok", "fails", "killed"):
        lane.profile("/tmp/good"); p = fake(lane, "python3", how); before = open(lane.data + "/filters/ads-0.json").read()
        s = open(lane.data + "/setup.ini").read().replace("lists=true\n", ""); open(lane.data + "/setup.ini", "w").write(s)
        lane.start(url("u-" + how), env={"PATH": p, "SPARROW_SKIP_SETUP": None}); ok = lane.shows("u-" + how, 8); time.sleep(23); lane.shot("update-" + how)
        try: same = open(lane.data + "/filters/ads-0.json").read() == before
        except OSError as e: same = repr(e)
        say("retry of the lists, python3 %s: page %s, old lists there: %s, folders %s, ended in %s, left running %d" % (how, ok, same, sorted(os.listdir(lane.data)), lane.quit(), len(lane.pids())))

@scenario
def mpv_bad(lane):
    for how in ("hangs", "garbage", "fails", "killed", "loud"):
        plain(lane); p = fake(lane, "mpv", how); c = lane.conf + "/config.ini"; s = open(c).read(); open(c, "w").write(s + "video-quality=360\n")
        lane.start(url("m-" + how), env={"PATH": p}); lane.shows("m-" + how); lane.front(); lane.click(882, 37); nap(0.6); lane.click(690, 169); nap(3); lane.shot("mpv-" + how); say("mpv %s: windows %s, alive %s, mpv running %d; ended %s; said %s" % (how, lane.windows(), lane.alive(), len(lane.pids("mpv")), lane.quit(), lane.said()[-200:]))

BUS = ["dbus-run-session", "--"]
@scenario
def two_at_once(lane):
    script = lane.home or "/tmp"
    for n in (2, 6):
        plain(lane)
        cmd = "for i in $(seq %d); do $BIN %s$i >>%s 2>&1 & done; wait" % (n, url("two-"), lane.home + "/out")
        lib.seen.clear(); p = subprocess.Popen(["dbus-run-session", "--", "bash", "-c", cmd], env=lane.environment({"SPARROW_NEW_INSTANCE": None})); lane.proc = p
        nap(6); lane.shot("two-%d" % n); ran = lane.pids("sparrow"); asked = sorted({x for x in lib.seen if "/two" in x and "gif" not in x}); s = open(lane.data + "/session").read()
        zap(ran, signal.SIGTERM); nap(1.5); say("%d started at once on a bus: processes %d, windows %s, asked for %s, session lines %d" % (n, len(ran), lane.windows(), asked, s.count("\n"))); lane.clear()

@scenario
def second_while_hung(lane):        # the running one hangs; the user clicks the icon again
    plain(lane)
    cmd = "$BIN %s >>%s 2>&1 & p=$!; sleep 4; kill -STOP $p; (time timeout 60 $BIN %s) >%s 2>&1; echo code $? >>%s; kill -CONT $p; wait" % (url("first"), lane.home + "/out", url("second"), lane.home + "/second", lane.home + "/second")
    p = subprocess.Popen(["dbus-run-session", "--", "bash", "-c", cmd], env=lane.environment({"SPARROW_NEW_INSTANCE": None})); lane.proc = p
    time.sleep(35); lane.shot("hung-second"); w = lane.windows(); time.sleep(32); say("second start while the first hangs: windows after 30 s %s; the second said: %s" % (w, open(lane.home + "/second").read().split())); lane.clear()

@scenario
def dns_helper(lane):
    for what in ("killed", "killed-twice", "stopped"):
        plain(lane); os.remove(lane.data + "/session"); c = lane.conf + "/config.ini"; s = open(c).read(); open(c, "w").write(s + "dns-provider=custom\ndns-url=https://127.0.0.1:9/dns\n")
        lane.start(url("start")); lane.shows("start"); lane.front()
        help_ = [p for p in lane.pids("sparrow") if b"--doh-proxy" in open("/proc/%d/cmdline" % p, "rb").read()]
        zap(help_, signal.SIGSTOP if what == "stopped" else signal.SIGKILL); nap(1)
        if what == "killed-twice": zap([p for p in lane.pids("sparrow") if b"--doh-proxy" in open("/proc/%d/cmdline" % p, "rb").read()]); nap(1)
        lane.go("http://www.example.test/"); nap(6); lane.shot("dns-" + what); say("DNS helper %s: title %r, alive %s, ended in %s, left %d" % (what, lane.title(), lane.alive(), lane.quit(), len(lane.pids())))


if __name__ == "__main__":
    lib.serve(); first = lib.Lane("G"); lib.good_profile(first); first.x.kill()
    pick = re.compile(sys.argv[1] if len(sys.argv) > 1 else ".")
    lib.lanes_run([f for n, f in ALL.items() if pick.search(n)], lambda lane, f: f(lane), int(os.environ.get("LANES", "3")))
