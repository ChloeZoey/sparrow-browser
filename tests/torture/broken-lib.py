# For the broken-*.py tests, inside a cage: several Sparrows side by side, each with a screen, a home
# folder and a window manager of its own (a "lane"), and a small web server on 127.0.0.1.
import atexit, http.server, os, random, shutil, signal, socketserver, subprocess, sys, threading, time
P, T, TT, PROJ, BIN = (os.environ[k] for k in ("P", "T", "TT", "PROJ", "BIN"))
ASAN = "asan" in BIN
SLOW = 4 if ASAN else 1
PORT, displays = 0, 20
seen = []                       # what the web server was asked for
hold = threading.Event()        # set: /drip answers go on to the end

PAGE = """<!doctype html><title>%s</title><link rel=icon href=/icon.png><body style="font:20px sans-serif">
<p>%s</p><p><a href=/two>two</a></p><img src=/blockme/%s.gif width=9 height=9>
<script>document.cookie='k=v; max-age=999999; path=/';localStorage.x=1</script>%s"""
ICON = bytes.fromhex("89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c489"
                     "0000000d49444154789c63f8cfc0f01f0005000201ff5fd5bd0000000049454e44ae426082")


class Web(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a): pass

    def do_GET(self):
        path = self.path
        seen.append(path)
        try:
            if path.startswith("/drip"):                    # a download that takes its time: /drip/KB/name
                total = int(path.split("/")[2]) * 1024
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(total)); self.end_headers()
                sent = 0
                while sent < total:
                    n = min(65536, total - sent)
                    self.wfile.write(b"D" * n); sent += n
                    if not hold.is_set(): time.sleep(0.05)
                return
            if path.startswith("/hang"):
                time.sleep(3600)
            kind, body = "text/html; charset=utf-8", b""
            if path.endswith((".png", ".gif")): kind, body = "image/png", ICON
            else:
                name, more = path[1:], ""
                if path.startswith("/alert"): more = "<script>setTimeout(()=>alert('A question'),500)</script>"
                if path.startswith("/busy"): more = "<script>setTimeout(()=>{for(;;);},700)</script>"
                body = (PAGE % (name, name, name.replace("/", "-"), more)).encode()
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body))); self.end_headers()
            self.wfile.write(body)
        except (OSError, ValueError):
            pass


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True; request_queue_size = 100
    def handle_error(self, *a): pass


def serve():
    global PORT
    s = Server(("127.0.0.1", 0), Web)
    PORT = s.server_address[1]
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return PORT


def url(path): return "http://127.0.0.1:%d/%s" % (PORT, path.lstrip("/"))


def wait(what, seconds, every=0.1):
    end = time.monotonic() + seconds * SLOW
    while time.monotonic() < end:
        r = what()
        if r: return r
        time.sleep(every)
    return what()


def tree(folder):               # every file below, with its content if it is a small ordinary file
    out = {}
    for root, dirs, names in os.walk(folder):
        for n in names + [d for d in dirs if os.path.islink(os.path.join(root, d))]:
            p = os.path.join(root, n); out[os.path.relpath(p, folder)] = p
    return out


class Lane:
    def __init__(s, name, size="900x620"):
        s.name, s.home, s.proc, s.env, s.n = name, None, None, {"SPARROW_FILTERS": None}, 0
        global displays
        displays += 1; s.display = ":%d" % displays
        s.x = subprocess.Popen(["Xvfb", s.display, "-screen", "0", size + "x24", "-nolisten", "tcp"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if not wait(lambda: os.path.exists("/tmp/.X11-unix/X%d" % displays), 10): raise RuntimeError("no screen for " + name)
        ob = TT + "/openbox/usr"
        if os.path.exists(ob + "/bin/openbox"):
            e = dict(os.environ, DISPLAY=s.display, XDG_DATA_DIRS=ob + "/share:/usr/share",
                     LD_LIBRARY_PATH=ob + "/lib/x86_64-linux-gnu:" + os.environ.get("LD_LIBRARY_PATH", ""))
            s.wm = subprocess.Popen([ob + "/bin/openbox", "--config-file", TT + "/openbox/etc/xdg/openbox/rc.xml"],
                                    env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.7)

    def profile(s, template=None):
        """A new home folder, with the template's content."""
        s.n += 1
        if s.home: shutil.rmtree(s.home, ignore_errors=True)
        s.home = "/tmp/%s-%d" % (s.name, s.n)
        if template: subprocess.run(["cp", "-a", template, s.home], check=True)
        else:
            for d in (".config/sparrow", ".local/share/sparrow", ".cache/sparrow", "Downloads"):
                os.makedirs(s.home + "/" + d)
        s.conf, s.data, s.cache = (s.home + "/" + d + "/sparrow" for d in (".config", ".local/share", ".cache"))
        return s.home

    def environment(s, env=None):
        e = dict(os.environ, HOME=s.home, DISPLAY=s.display, LANE=s.name)
        e.update(s.env); e.update(env or {})
        return {k: v for k, v in e.items() if v is not None}

    def start(s, *args, env=None, wrap=(), log=None):
        s.log = log or "%s/%s.log" % (P, s.name)
        with open(s.log, "ab") as f:
            f.write(b"--- start %s\n" % " ".join(args).encode())
            f.flush(); s.mark = f.tell()
            s.proc = subprocess.Popen([*wrap, BIN, *args], env=s.environment(env), stdout=f, stderr=f, cwd="/")
        s.began = time.monotonic()
        return s.proc

    def said(s):                 # what Sparrow printed since the last start
        with open(s.log, "rb") as f:
            f.seek(s.mark); return f.read().decode("utf-8", "replace")

    def x_do(s, *a):
        try:
            return subprocess.run(["xdotool", *a], env=dict(os.environ, DISPLAY=s.display), capture_output=True,
                                  text=True, timeout=20).stdout
        except subprocess.TimeoutExpired: return ""

    def windows(s): return [w for w in s.x_do("search", "--onlyvisible", "--name", ".", "getwindowname", "%@").split("\n") if w]
    def title(s):
        t = [w for w in s.windows() if w.endswith(("Sparrow", "Sparrow (private)"))]
        return t[-1] if t else ""
    def key(s, *k): s.x_do("key", "--clearmodifiers", *k)
    def type(s, text): s.x_do("type", "--delay", "8", "--", text)
    def click(s, x, y, b=1): s.x_do("mousemove", str(x), str(y), "click", str(b))
    def front(s, name="Sparrow( .private.)?$"): s.x_do("search", "--onlyvisible", "--name", name, "windowactivate", "--sync", "%1")
    def go(s, address):
        s.key("ctrl+l"); time.sleep(0.2 * SLOW); s.type(address); s.key("Return")
    def shows(s, name, seconds=15): return bool(wait(lambda: s.title().startswith(name) or not s.alive(), seconds)) and s.title().startswith(name)
    def alive(s): return s.proc is not None and s.proc.poll() is None
    def shot(s, name):
        subprocess.run(["python3", "-I", PROJ + "/tests/regression/shot.py", "%s/%s.png" % (P, name)],
                       env=dict(os.environ, DISPLAY=s.display), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def pids(s, name=None):      # processes of this lane's Sparrow
        out = []
        for d in os.listdir("/proc"):
            if not d.isdigit(): continue
            try:
                if b"LANE=%s\0" % s.name.encode() not in open("/proc/%s/environ" % d, "rb").read() + b"\0": continue
                comm = open("/proc/%s/comm" % d).read().strip()
            except OSError: continue
            if name is None or name in comm: out.append(int(d))
        return out

    def quit(s, seconds=10):
        """As the system would end it. Seconds it took, or None if it had to be killed."""
        t = time.monotonic()
        if s.alive(): s.proc.terminate()
        try: s.proc.wait(seconds * SLOW); took = time.monotonic() - t
        except subprocess.TimeoutExpired: took = None
        s.clear(); return took

    def clear(s):                # everything of this lane, at once
        for _ in range(5):
            left = s.pids()
            if not left: break
            for p in left:
                try: os.kill(p, signal.SIGKILL)
                except OSError: pass
            time.sleep(0.05)
        if s.proc:
            try: s.proc.wait(5)
            except subprocess.TimeoutExpired: pass


def lanes_run(jobs, work, count):
    """work(lane, job) for every job, on several lanes at once."""
    jobs = list(jobs); lock = threading.Lock()
    made = [Lane("L%d" % i) for i in range(count)]     # one after the other: Xvfb picks its number itself
    def go(i):
        lane = made[i]
        while True:
            with lock:
                if not jobs: break
                job = jobs.pop(0)
            try: work(lane, job)
            except Exception as e:
                import traceback; say("TEST ERROR", job, traceback.format_exc()[-600:])
            lane.clear()
        lane.x.kill()
    ts = [threading.Thread(target=go, args=(i,)) for i in range(count)]
    for t in ts: t.start()
    for t in ts: t.join()


printing = threading.Lock()
def say(*a):
    with printing:
        print(*a, flush=True)
        with open(P + "/result.txt", "a") as f: print(*a, file=f)


RULES = '[{"trigger":{"url-filter":"blockme"},"action":{"type":"block"}}]'

def plant(lane):
    """A cookie that no page of these tests sets, and the identity of every file: what is left of the OLD
    profile can only be told this way, for a fresh start makes files of the same names."""
    import sqlite3
    d = sqlite3.connect(lane.data + "/cookies.sqlite"); c = [x[1] for x in d.execute("pragma table_info(moz_cookies)")]
    old = {"name": "OLD", "value": "login", "host": "bank.example", "path": "/", "expiry": int(time.time()) + 9999999}
    d.execute("insert into moz_cookies (%s) values (%s)" % (",".join(k for k in old if k in c), ",".join("?" for k in old if k in c)), [v for k, v in old.items() if k in c]); d.commit(); d.close()
    return {(p, os.lstat(p).st_ino) for r in (lane.conf, lane.data, lane.cache) for w, _, fs in os.walk(r) for p in (os.path.join(w, f) for f in fs)}

def old_left(lane, was):
    """(old files still there, the planted cookie still there)"""
    import sqlite3
    left = [p for p, i in was if os.path.lexists(p) and os.lstat(p).st_ino == i]
    try: d = sqlite3.connect("file:%s/cookies.sqlite?mode=ro" % lane.data.replace("%", "%25"), uri=True); n = 0
    except sqlite3.Error: return left, False
    try: n = d.execute("select count(*) from moz_cookies where name='OLD'").fetchone()[0]
    except sqlite3.Error: pass
    d.close(); return left, n > 0

def good_profile(lane, where="/tmp/good"):
    """A profile that was used: made by Sparrow itself, then filled with things to lose."""
    lane.profile()
    f = lane.data + "/filters"; os.makedirs(f)
    open(f + "/ads-0.json", "w").write(RULES)
    open(f + "/annoy-0.json", "w").write(RULES.replace("blockme", "annoyme"))
    shutil.copy(PROJ + "/filters/clean.rules", f)
    open(lane.data + "/setup.ini", "w").write("[setup]\nran=true\nlists=true\nvideo-skipped=true\nlists-updated=%d\n" % time.time())
    open(lane.conf + "/config.ini", "w").write("[browser]\nlist-update=off\nrestore-session=true\n")
    lane.start(url("one")); assert lane.shows("one", 30), lane.said()
    time.sleep(2 * SLOW); lane.quit()
    d = lane.data
    open(d + "/bookmarks", "w").write("".join("http://site%03d.example/\tName %03d\tFolder %d\t%d\n" % (i, i, i % 5, i % 2) for i in range(200)))
    open(d + "/session", "w").write("1\n" + "".join(url("tab%d" % i) + "\n" for i in range(5)))
    open(lane.conf + "/config.ini", "w").write("[browser]\ngpu=true\nlist-update=off\nrestore-session=true\n"
        "search=https://search.example/?q=%s\nhomepage=sparrow:home\nmax-live-tabs=2\nimages=show\npage-cache=small\n"
        "https-only=false\ndark=false\nmark=kept\n")
    open(d + "/gpu-trial", "w").write("999999\n")       # makes the next start save the settings
    open(lane.conf + "/sites.ini", "w").write("".join("[site%03d.example]\nads=false\nimages=true\n\n" % i for i in range(100)))
    open(lane.conf + "/custom-lists.ini", "w").write("[abc123]\nname=Mine\nsource=/tmp/none.txt\nenabled=true\n")
    os.makedirs(d + "/custom", exist_ok=True); os.makedirs(d + "/security", exist_ok=True)
    open(d + "/custom/custom-abc123-0.json", "w").write(RULES.replace("blockme", "mine"))
    open(d + "/custom/custom-abc123.hosts", "w").write("bad.example\n" * 3)
    open(d + "/custom/custom-abc123.count", "w").write("1\n")
    for n in ("phishing", "malware"): open(d + "/security/%s.hosts" % n, "w").write("".join("%s%d.example\n" % (n, i) for i in range(500)))
    open(d + "/security/phishing.date", "w").write("2026-12-29\n")
    open(d + "/dependencies.ini", "w").write("[choices]\nmpv=never\n")
    shutil.rmtree(where, ignore_errors=True)
    subprocess.run(["cp", "-a", lane.home, where], check=True)
    return where
