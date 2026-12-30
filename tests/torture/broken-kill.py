# Killed in the middle of writing (as when the power goes): what is left must be the old or the new.
# broken-kill.py [scenario-filter] [rounds]; needs broken-shim.so, see broken.sh
import importlib, os, re, sys, time, signal, random, shutil, subprocess, glob, configparser
sys.path.insert(0, os.environ["T"]); lib = importlib.import_module("broken-lib")
say, url, wait = lib.say, lib.url, lib.wait
ALL = {}
def scenario(f): ALL[f.__name__] = f; return f
def nap(s): time.sleep(s * lib.SLOW)
SHIM = os.environ.get("SHIM", lib.TT + "/broken-shim.so"); ROUNDS = int(sys.argv[2]) if len(sys.argv) > 2 else 60
read = lambda p: open(p, "rb").read()
U = ["python3", "-I", lib.PROJ + "/tools/userdata.py"]; PARTS = "bookmarks,settings,sites,lists,tabs,cookies,sitedata"
LINE = re.compile(rb"[^\t\n]+\t[^\t\n]*\t[^\t\n]*\t[01]\n")


def whole(lane):                    # what is wrong with the files, if anything
    bad = []
    b = read(lane.data + "/bookmarks")
    if b"".join(m.group(0) for m in LINE.finditer(b)) != b or b.count(b"example/\t") != 200: bad.append("bookmarks: %d bytes, %d of 200" % (len(b), b.count(b"example/\t")))
    s = read(lane.data + "/session")
    if not re.fullmatch(rb"\d+\n(\S+\n)*", s): bad.append("session: %r" % s[-80:])
    c = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        c.read(lane.conf + "/config.ini"); n = len(c["browser"]) 
        if n < 11 or c["browser"].get("mark") != "kept": bad.append("config.ini: %d keys" % n)
    except (configparser.Error, KeyError) as e: bad.append("config.ini: %r" % e)
    if read(lane.conf + "/sites.ini").count(b"[site") != 100: bad.append("sites.ini")
    return bad

def arm(lane):                      # the next start writes config.ini
    p = lane.conf + "/config.ini"; s = open(p).read().replace("gpu=false", "gpu=true"); open(p, "w").write(s); open(lane.data + "/gpu-trial", "w").write("999999\n")

@scenario
def while_used_a(lane): while_used(lane, 1)
@scenario
def while_used_b(lane): while_used(lane, 2)
@scenario
def while_used_c(lane): while_used(lane, 3)
def while_used(lane, seed):
    r = random.Random(seed); lane.profile("/tmp/good"); faults = []; opened = 0
    for i in range(ROUNDS):
        arm(lane); lane.start(url("k%d" % i))
        if r.random() < 0.25: time.sleep(r.uniform(0.05, 0.6))                      # while it starts
        else:
            if not lane.shows("k%d" % i, 10): faults.append("round %d: no page: %s" % (i, lane.windows()))
            else: opened += 1
            lane.front(); stop = time.monotonic() + r.uniform(0.05, 0.9)
            p = subprocess.Popen(["xdotool", "key", "--delay", "40", *r.choices(["ctrl+d", "ctrl+t", "ctrl+w", "ctrl+Tab", "ctrl+d"], k=22)], env=dict(os.environ, DISPLAY=lane.display))
            time.sleep(max(0, stop - time.monotonic())); 
        if lane.alive(): lane.proc.kill()           # (closing the last tab ended it, otherwise)
        lane.clear()
        try: p.wait()                               # (killed in the middle, it would leave a key held down, which repeats)
        except NameError: pass
        bad = whole(lane)
        if bad: faults.append("round %d: %s" % (i, bad))
        if i % 10 == 9: say("%s round %d, tabs in the session %d, faults so far %s" % (lane.name, i, read(lane.data + "/session").count(b"\n") - 1, faults or "none"))
    lane.start(); ok = wait(lambda: lane.title(), 10); lane.quit()
    say("killed %d times in use (seed %d): pages opened %d; faults %s; last start %r; litter %s" % (ROUNDS, seed, opened, faults[:6] or "none", ok, [x for x in lib.tree(lane.home) if re.search(r"/[a-z.-]+\.[A-Z0-9]{6}$", x)][:8]))

@scenario
def import_steps(lane):             # an import, killed before each step of putting the files in place
    lane.profile("/tmp/good"); subprocess.run([*U, "export", lane.conf, lane.data, "/tmp/x.zip", "zip", PARTS], check=True, stdout=subprocess.DEVNULL)
    n = 1
    while n < 80:
        lane.profile("/tmp/good"); open(lane.data + "/bookmarks", "w").write("http://now.example/\tNow\t\t0\n"); open(lane.conf + "/config.ini", "w").write("[browser]\nnow=1\nlist-update=off\n")
        subprocess.run([*U, "stage", "/tmp/x.zip", lane.conf, lane.data, PARTS], check=True, stdout=subprocess.DEVNULL); open(lane.data + "/restore-requested", "w").write("yes\n")
        lane.start(url("i"), env={"LD_PRELOAD": SHIM, "SHIM_DIE": str(n), "SHIM_WHO": "sparrow", "SHIM_IN": "restore", "SHIM_LOG": "/tmp/i-%s.log" % lane.name}); 
        wait(lambda: not lane.alive() or lane.title().startswith("i"), 10); died = not lane.alive(); lane.clear()
        lane.start(url("j")); ok = lane.shows("j", 10); lane.quit(); faults = []
        if read(lane.data + "/bookmarks").count(b"example/\t") != 200: faults.append("bookmarks not from the import")
        if b"mark=kept" not in read(lane.conf + "/config.ini"): faults.append("settings not from the import")
        if read(lane.conf + "/sites.ini").count(b"[site") != 100: faults.append("sites")
        old = [p for p in glob.glob(lane.data + "/before-restore*/bookmarks") if b"now.example" in read(p)] + [p for p in glob.glob(lane.conf + "/before-restore*/config.ini") if b"now=1" in read(p)]
        if len(old) != 2: faults.append("the replaced ones kept: %s" % old)
        for p in ("restore-pending", "before-restore.older", "restore-requested"):
            if os.path.exists(lane.data + "/" + p) or os.path.exists(lane.conf + "/" + p): faults.append(p + " left")
        if faults or not ok or n == 1: say("import killed at step %d (%s): page %s; %s" % (n, open("/tmp/i-%s.log" % lane.name).read().split("\n")[-2][:140], ok, faults or "fine"))
        if not died: break
        n += 1
    say("import: %d steps tried" % (n - 1))

FAKE = """import sys, os, importlib.util
s = importlib.util.spec_from_file_location("lists", %r); m = importlib.util.module_from_spec(s); s.loader.exec_module(m)
def lines(names): return ["||ad%%d.example^" %% i for i in range(1500)] + ["##.ad%%d" %% i for i in range(1500)] + ["-blockme-", "/blockme/*"]
m.download = lines; m.security = lambda d: 0; m.clean_rules = lambda out: open(os.path.join(out, "clean.rules"), "w").write("x")
sys.argv[0] = "make-filters.py"; m.main()
"""
def new_lists(lane, env):
    open("/tmp/converter-%s.py" % lane.name, "w").write(FAKE % (lib.PROJ + "/tools/make-filters.py"))
    p = lane.conf + "/config.ini"; s = open(p).read().replace("list-update=off", "list-update=idle"); open(p, "w").write(s)
    return dict({"SPARROW_CONVERTER": "/tmp/converter-%s.py" % lane.name, "SPARROW_IDLE_SECONDS": "1", "SPARROW_CHECK_SECONDS": "1", "SPARROW_UPDATE_AGE": "1", "SPARROW_RETRY_SECONDS": "1", "LD_PRELOAD": SHIM, "SHIM_LOG": "/tmp/u-%s.log" % lane.name}, **env)

@scenario
def lists_steps(lane):              # new block lists taken into use, killed before each step
    n = 1
    while n < 40:
        lane.profile("/tmp/good"); e = new_lists(lane, {"SHIM_DIE": str(n), "SHIM_WHO": "sparrow", "SHIM_IN": "sparrow/filters"})
        open("/tmp/u-%s.log" % lane.name, "w").close(); lane.start(url("u"), env=e); wait(lambda: not lane.alive() or "lists-updated" in open("/tmp/u-%s.log" % lane.name).read(), 25)
        if lane.alive(): say("lists: no more steps after %d; log %s" % (n - 1, open("/tmp/u-%s.log" % lane.name).read()[-200:])); break
        lane.clear(); lib.seen.clear(); f = lane.data + "/filters"; there = sorted(os.listdir(f)) if os.path.isdir(f) else "no folder"
        lane.start(url("v"), env={"SPARROW_SKIP_SETUP": None}); ok = lane.shows("v", 20); nap(0.5); lane.shot("lists-%d" % n)
        say("lists killed at step %d (%s): page %s after %.1f s, ads asked for %s; the folder had %s" % (n, open("/tmp/u-%s.log" % lane.name).read().strip().split("\n")[-1][-90:], ok, time.monotonic() - lane.began, "/blockme/v.gif" in lib.seen, there)); lane.quit(); n += 1

@scenario
def synced(lane):                   # what would a power cut soon afterwards undo?
    lane.profile("/tmp/good"); e = new_lists(lane, {}); open("/tmp/u-%s.log" % lane.name, "w").close(); lane.start(url("s"), env=e); lane.shows("s"); lane.front(); lane.key("ctrl+d"); wait(lambda: "converter" and read("/tmp/u-%s.log" % lane.name).count(b"/filters.new -> ") > 0, 25); nap(6); lane.quit()
    open(lib.P + "/update.log", "w").write(open("/tmp/u-%s.log" % lane.name).read()); subprocess.run(["cp", "-r", lane.data + "/filters", lib.P + "/filters-after"])
    env = dict(os.environ, LD_PRELOAD=SHIM, SHIM_LOG=lib.P + "/export.log"); subprocess.run([*U, "export", lane.conf, lane.data, "/tmp/s.zip", "zip", PARTS], env=env); subprocess.run([*U, "stage", "/tmp/s.zip", lane.conf, lane.data, PARTS], env=env)
    for log in ("update.log", "export.log"):
        name = {}; state = {}
        for l in open(lib.P + "/" + log):
            _, what, rest = l.rstrip("\n").split(" ", 2)
            if what == "WRITE": state[rest] = "not synced"
            elif what == "SYNC": state[rest] = "synced"
            elif what == "RENAME":
                a, b = rest.split(" -> "); 
                for k in [k for k in state if k == a or k.startswith(a + "/")]: state[b + k[len(a):]] = state.pop(k)
            elif what == "DELETE": state.pop(rest, None)
        for p, s in sorted(state.items()):
            if os.path.exists(p): say(log, s, p.replace(lane.home, "~"))

@scenario
def reset_steps(lane):              # "Reset everything", killed at some steps
    for n in (1, 3, 8, 15, 30):
        lane.profile("/tmp/good"); open(lane.data + "/reset-requested", "w").write("yes\n"); was = lib.plant(lane)
        lane.start("--reset-now", env={"LD_PRELOAD": SHIM, "SHIM_DIE": str(n), "SHIM_WHO": "sparrow", "SHIM_IN": "sparrow/"}); wait(lambda: not lane.alive(), 5); died = not lane.alive(); lane.clear(); mid = len(lib.old_left(lane, was)[0])
        lane.start(url("r")); ok = lane.shows("r"); nap(0.5); lane.quit(); left, cookie = lib.old_left(lane, was)
        say("reset killed at step %d (%s): page %s; old files %d, after the kill %d, after the next start %d; old login cookie still there: %s; request still there %s; left: %s" % (n, died, ok, len(was), mid, len(left), cookie, os.path.exists(lane.data + "/reset-requested"), sorted({p.split("sparrow/", 1)[1].split("/")[0] for p in left})))


def watch():                        # WATCH=1: who takes so much memory?
    import threading, collections
    def look():
        most = 400
        while True:
            by = collections.Counter(); n = collections.Counter()
            for d in os.listdir("/proc"):
                try: t = open("/proc/%s/smaps_rollup" % d).read(); c = open("/proc/%s/comm" % d).read().strip()
                except OSError: continue
                m = re.search(r"Pss_Anon:\s+(\d+)", t); by[c] += int(m[1]) // 1024 if m else 0; n[c] += 1
            if sum(by.values()) > 1.2 * most: most = sum(by.values()); say("memory", most, "MB:", [(c, n[c], m) for c, m in by.most_common(5)])
            time.sleep(0.3)
    threading.Thread(target=look, daemon=True).start()

if __name__ == "__main__":
    if os.environ.get("WATCH"): watch()
    lib.serve(); first = lib.Lane("G"); lib.good_profile(first); first.x.kill()
    pick = re.compile(sys.argv[1] if len(sys.argv) > 1 else ".")
    lib.lanes_run([f for n, f in ALL.items() if pick.search(n)], lambda lane, f: f(lane), int(os.environ.get("LANES", "3")))
