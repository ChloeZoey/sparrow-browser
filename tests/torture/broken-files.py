# Every file Sparrow keeps, damaged in every way: does it start, load a page, keep what was good, end?
# broken-files.py [part/of] [file-filter] [kind-filter]; prints one line for each case that is not plain "fine"
import importlib, os, re, sys, time, glob, random, shutil
sys.path.insert(0, os.environ["T"]); lib = importlib.import_module("broken-lib")
say, url = lib.say, lib.url
part, of = map(int, (sys.argv[1] if len(sys.argv) > 1 else "0/1").split("/"))
only_f, only_k = (re.compile(sys.argv[i] if len(sys.argv) > i else ".") for i in (2, 3))
C, D, H = ".config/sparrow/", ".local/share/sparrow/", ".cache/sparrow/"
FILES = [C + "config.ini", C + "sites.ini", C + "custom-lists.ini", C + "in-use", D + "bookmarks", D + "session",
    D + "setup.ini", D + "dependencies.ini", D + "gpu-trial", D + "cookies.sqlite", D + "filters/ads-0.json", D + "filters/clean.rules",
    D + "custom/custom-abc123-0.json", D + "custom/custom-abc123.hosts", D + "custom/custom-abc123.count",
    D + "security/phishing.hosts", D + "security/phishing.date", D + "itp/observations.db", D + "storage/salt",
    D + "localstorage/*", H + "favicons/WebpageIcons.db", H + "hsts-storage.sqlite",
    H + "filters/ContentRuleList-ads-0*", H + "filters/ContentRuleList-lite", H + "WebKitCache/Version 17/salt",
    H + "WebKitCache/Version 17/Records/*/Resource/*", D + "filters", D + "custom", D + "security", H + "filters", H + "favicons", H + "WebKitCache"]
KINDS = ["empty", "cut", "random", "utf8", "nul", "zeros", "junk50", "line10", "dir", "nowhere", "loop", "pipe", "unreadable", "readonly"]
junk = random.Random(1).randbytes(1 << 20)


def damage(p, kind, rnd):
    if os.path.isdir(p):
        if kind == "unreadable": os.chmod(p, 0); return True
        if kind == "readonly": os.chmod(p, 0o500); return True
        if kind not in ("empty", "nowhere", "loop", "pipe", "random"): return False
        shutil.rmtree(p); data = b""
    else:
        data = open(p, "rb").read()
    n = len(data)
    if kind in ("dir", "nowhere", "loop", "pipe"): 
        if os.path.exists(p): os.remove(p)
    if kind == "dir": os.mkdir(p); open(p + "/x", "w").write("x")
    elif kind == "nowhere": os.symlink("/tmp/not/there", p)
    elif kind == "loop": os.symlink(os.path.basename(p), p)
    elif kind == "pipe": os.mkfifo(p)
    elif kind == "unreadable": os.chmod(p, 0)
    elif kind == "readonly": os.chmod(p, 0o400)
    else:
        with open(p, "wb") as f:
            if kind == "cut": f.write(data[:n // 2])
            elif kind == "random": f.write(rnd.randbytes(max(n, 3000)))
            elif kind == "utf8": f.write(data[:n // 3] + b"\xff\xfe\xc3(" + data[n // 3:])
            elif kind == "nul": f.write(data[:n // 3] + bytes(min(n // 10 + 1, 4096)) + data[n // 3:])
            elif kind == "zeros": f.write(bytes(n))
            elif kind == "junk50":
                for _ in range(50): f.write(junk)
            elif kind == "line10": f.write(b"a" * 10_000_000 + b"\n" + data)
    return True


def left(folder, name, mark):   # how much of the good content is somewhere: in the file, and in copies kept
    out = []
    for p in sorted(glob.glob(glob.escape(folder + "/" + name) + "*")):
        if os.path.islink(p) or not os.path.isfile(p): out.append("%s=(%s)" % (os.path.basename(p), "link" if os.path.islink(p) else "other")); continue
        try: os.chmod(p, 0o600); out.append("%s=%d" % (os.path.basename(p), len(re.findall(mark, open(p, "rb").read()))))
        except OSError as e: out.append(str(e))
    return " ".join(out)


def case(lane, job):
    f, kind = job
    lane.profile("/tmp/good")
    found = [x for x in glob.glob(lane.home + "/" + f) if not x.endswith(("-wal", "-shm"))]
    if not found: say("NO FILE", f); return
    if not damage(found[0], kind, random.Random(f + kind)): return
    name = "ok-%s-%s" % (os.path.basename(f).strip("*") or "x", kind); bad = []
    lane.start(url(name))
    ok = lane.shows(name, 12); took = time.monotonic() - lane.began
    if not ok: bad.append("PAGE NOT SHOWN (%s; windows %s)" % ("running" if lane.alive() else "ended %s" % lane.proc.poll(), lane.windows()))
    elif took > 3 * lib.SLOW: bad.append("slow: %.1f s" % took)
    if not ok and lane.alive(): lane.shot("bad-" + name)
    time.sleep(0.4 * lib.SLOW)
    gif = "/blockme/%s.gif" % name
    if ok and gif in lib.seen: bad.append("ads not blocked")
    if ok:
        lane.front(); lane.key("ctrl+d"); time.sleep(0.5 * lib.SLOW)
        if f.startswith(D + "book") or f.startswith(D + "sess"): lane.shot(name)
        lane.go(url("next-" + name))
        if not lane.shows("next-" + name, 8): bad.append("second page not shown: " + lane.title()); lane.shot("bad2-" + name)
        if not lane.alive(): bad.append("ENDED while used: %s" % lane.proc.poll())
    out = [l for l in lane.said().split("\n")[:12] if l and "graphics card use switched off" not in l]
    if ok:
        q = lane.quit()
        if q is None: bad.append("did not end")
        elif q > 3 * lib.SLOW: bad.append("ending took %.1f s" % q)
    lane.clear()
    good = [("bookmarks", lane.data, rb"http://site\d+", 200), ("session", lane.data, rb"/tab\d", 5),
            ("config.ini", lane.conf, rb"(?m)^[a-z-]+=", 11), ("sites.ini", lane.conf, rb"\[site\d+", 100),
            ("custom-lists.ini", lane.conf, rb"abc123", 1), ("setup.ini", lane.data, rb"true", 3)]
    keep = [(n, left(d, n, m), want) for n, d, m, want in good]
    keep = " ; ".join("%s (of %d)" % (k, want) for n, k, want in keep if k != "%s=%d" % (n, want))
    say("%-46s %-10s %s%s%s" % (f.replace(".local/share/sparrow", "DATA").replace(".config/sparrow", "CONF").replace(".cache/sparrow", "CACHE"), kind,
        "; ".join(bad) or "fine", " | left: " + keep if keep else "", " | said: " + " / ".join(x[:150] for x in out[:4]) if out else ""))


lib.serve()
first = lib.Lane("G"); lib.good_profile(first); first.x.kill()
# the seed's compiled lists are not wanted here
jobs = [(f, k) for f in FILES for k in KINDS if only_f.search(f) and only_k.search(k)]
random.Random(7).shuffle(jobs)
t = time.monotonic(); lib.lanes_run(jobs[part::of], case, int(os.environ.get("LANES", "3")))
say("%d cases in %d s" % (len(jobs[part::of]), time.monotonic() - t))
