#!/usr/bin/python3 -I
"""Runs inside a cage: endure-drive.py SCENARIO ROUNDS [STEP].
Starts Sparrow on pages from a server in this process, repeats one action ROUNDS times and measures
every STEP rounds, for each kind of process: private memory (Pss_Anon, KB) and Pss, open files by
kind, threads, how many processes, and the time of one round. Ends with the slope of the second half
per round. The last line of a table is JSON for later use. Scenarios: the functions s_NAME below."""
import collections, http.server, json, os, re, signal, statistics, struct, subprocess, sys, threading, time, zlib

P, BIN = os.environ['P'], os.environ['BIN']
PORT = 8080
BASE = f'127.0.0.1:{PORT}'
HOME = os.path.expanduser('~')
CONF = os.path.join(os.environ.get('XDG_CONFIG_HOME', HOME + '/.config'), 'sparrow')
DATA = os.path.join(os.environ.get('XDG_DATA_HOME', HOME + '/.local/share'), 'sparrow')
ASAN = 'asan' in BIN
LOG = f"{P}/log-{sys.argv[1] if len(sys.argv) > 1 else 'x'}"

# ---------- pages ----------
seen = collections.Counter()        # tokens reported by pages when loaded
cond = threading.Condition()

def png(w, h, seed=3):
    rows = b''.join(b'\0' + b''.join(bytes(((x * seed + y * 7) & 255, (x + y * seed) & 255, 90)) for x in range(w)) for y in range(h))
    c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(rows)) + c(b'IEND', b'')
PIC = png(120, 80)
ICON = png(32, 32, 5)
TEXT = '<p>' + 'Some words of an ordinary page, with <b>bold</b> ones and <a href="/x">links</a>. ' * 6 + '</p>'
TELL = '<script>function tell(n){fetch("/_l?"+n,{cache:"no-store"})}addEventListener("pageshow",e=>tell(document.title))</script>'

def page(path):
    m = re.match(r'/([a-z]+)(\d*)', path)
    kind, n = (m.group(1), int(m.group(2) or 0)) if m else ('p', 0)
    title = path[1:]
    head = f'<!doctype html><meta charset=utf-8><title>{title}</title>{TELL}<body style="margin:0;font:15px sans-serif">'
    big = 'style="display:block;height:300px;background:#cde;font-size:40px"'
    if kind == 'p':         # an ordinary page: text, a few pictures, a link over the top
        return head + f'<a href="/p{n+1}" {big}>next {n}</a>' + ''.join(f'<img src="/i{(n+k) % 40}.png" width=120 height=80>' for k in range(4)) + TEXT * 12
    if kind == 'b':         # opens the next in a new tab
        return head + f'<a href="/t{n+1}" target=_blank {big}>blank {n}</a>' + TEXT * 4
    if kind == 't': return head + 'a small page' + TEXT * 4
    if kind == 'o':         # a window by script, then the window closes
        return head + f'<div {big} onclick="n=(window.n||0)+1;window.w=window.open(\'/c\'+n)">open</div>' + TEXT
    if kind == 'c': return head + 'popup' + TEXT
    if kind == 'h':         # the address changes without loading; a click changes it
        return head + f'<div {big} onclick="n=(window.n||0)+1;location.hash=\'a\'+n;tell(\'h\'+n)">hash</div>' + TEXT * 4
    if kind == 'auto':      # changes its address by script 10 times a second
        return head + '<script>let n=0;setInterval(()=>{n++;history.pushState({},"","/auto?"+n);if(n%100==0)tell("auto"+n)},100)</script>' + TEXT
    if kind == 'once': return head + '<script>setTimeout(()=>history.replaceState({},"","/once?changed"),1500)</script>' + TEXT
    if kind == 'title': return head + '<script>let n=0;setInterval(()=>{n++;document.title="title "+n},100)</script>' + TEXT
    if kind == 'paint': return head + '<p id=d></p><script>let n=0;setInterval(()=>{n++;d.textContent="text "+n},100)</script>' + TEXT
    if kind == 'repl':
        return head + '<script>let n=0;setInterval(()=>{n++;history.replaceState({},"","/repl?"+n);document.title="repl "+n;if(n%100==0)tell("repl"+n)},100)</script>' + TEXT
    if kind == 'busy': return head + '<script>setInterval(()=>{let e=performance.now()+40;while(performance.now()<e);},50)</script>busy'
    if kind == 'timers': return head + '<script>for(let i=0;i<500;i++)setInterval(()=>{window.k=(window.k||0)+1},4+i%50)</script>timers'
    if kind == 'anim': return head + '<div id=d style="width:50px;height:50px;background:red;animation:a 1s infinite alternate linear"></div><style>@keyframes a{to{transform:translateX(500px)}}</style><script>(function f(){d.textContent=(window.k=(window.k||0)+1);requestAnimationFrame(f)})()</script>'
    if kind == 'poll': return head + '<script>let n=0;setInterval(async()=>{n++;const r=await fetch("/data?"+n);window.last=await r.text();document.title="poll "+n;if(n%100==0)tell("poll"+n)},50)</script>polls'
    if kind == 'reload': return head + '<script>setTimeout(()=>location.reload(),1000)</script>' + TEXT * 6
    if kind == 'd': return head + f'<a href="/file{n}.txt" {big} download>save</a>' + TEXT
    if kind == 'ds': return head + f'<a href="/slow.bin" {big} download>save slowly</a>' + TEXT
    if kind == 'app':       # like a web program: many elements replaced, all the time
        return head + '<div id=d></div><script>setInterval(()=>{d.innerHTML=Array.from({length:200},(_,i)=>`<p>${i} ${Math.random()}</p>`).join("")},200)</script>'
    return None

asked = []
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def out(self, body, ctype='text/html', extra=(), code=200):
        if isinstance(body, str): body = body.encode()
        self.send_response(code); self.send_header('Content-Type', ctype); self.send_header('Content-Length', str(len(body)))
        for k, v in extra: self.send_header(k, v)
        self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        try: self.answer()
        except (BrokenPipeError, ConnectionResetError): pass
    def answer(self):
        path = self.path
        if not path.startswith(('/_l?', '/i', '/favicon')): asked.append(path)
        if path.startswith('/redirect'):
            time.sleep(1.5); return self.out('', extra=[('Location', '/t1?after-the-redirect')], code=302)
        if path.startswith('/_l?'):
            with cond: seen[path[4:]] += 1; seen['*'] += 1; cond.notify_all()
            return self.out('', 'text/plain')
        if path.startswith('/i'): return self.out(PIC, 'image/png', [('Cache-Control', 'max-age=3600')])
        if path == '/favicon.ico': return self.out(ICON, 'image/png', [('Cache-Control', 'max-age=3600')])
        if path.startswith('/data'): return self.out('{"x":"%s"}' % ('y' * 2000), 'application/json', [('Cache-Control', 'no-store')])
        if path.startswith('/file'): return self.out(b'x' * 20000, 'application/octet-stream', [('Content-Disposition', f'attachment; filename="{path[1:]}"')])
        if path.startswith('/slow'):
            self.send_response(200); self.send_header('Content-Type', 'application/octet-stream'); self.send_header('Content-Length', str(50 << 20)); self.end_headers()
            while True: self.wfile.write(b'z' * 5000); time.sleep(0.05)
        b = page(path)
        self.out(b or 'nothing', code=200 if b else 404)

class Srv(http.server.ThreadingHTTPServer):
    daemon_threads = True; request_queue_size = 128
    def handle_error(self, request, address): pass      # a cancelled load ends its connection

def wait(tok, before, limit=15):
    with cond:
        return cond.wait_for(lambda: seen[tok] > before, limit)

# ---------- hands ----------
def x(*a): return subprocess.run(['xdotool', *map(str, a)], capture_output=True, text=True).stdout
def key(*k): x('key', '--clearmodifiers', *k)
OX, OY = 50, 42                                 # where the window's inside begins
def click(px, py, b=1): x('mousemove', OX + px, OY + py, 'click', b)
def win(name): return x('search', '--onlyvisible', '--name', name).split()
def until(f, limit=8):
    end = time.time() + limit
    while time.time() < end:
        r = f()
        if r: return r
        time.sleep(0.03)
    fails['until'] += 1
    return None
fails = collections.Counter()
def loads(tok, act, limit=15):
    n = seen[tok]; act()
    if not wait(tok, n, limit): fails['load ' + re.sub(r'\d+', 'N', tok)] += 1; return False
    return True
def go(path, limit=15):
    def act():
        key('ctrl+l'); x('type', '--delay', '2', '--', f'{BASE}/{path}'); key('Return')
    return loads(path, act, limit)
def title(): return x('search', '--onlyvisible', '--name', 'Sparrow$', 'getwindowname').strip().split('\n')[-1]

# ---------- measuring ----------
KINDS = ('browser', 'network', 'page')
def procs():
    r = {k: [] for k in KINDS}; r['other'] = []
    for d in os.listdir('/proc'):
        if not d.isdigit(): continue
        try: c = open(f'/proc/{d}/comm').read().strip()
        except OSError: continue
        if c.startswith('sparrow'): r['browser'].append(int(d))
        elif c.startswith('WebKitNetwork'): r['network'].append(int(d))
        elif c.startswith('WebKitWebProc'): r['page'].append(int(d))
        elif c.startswith('WebKit') or c.startswith('python3') and int(d) != os.getpid() or c in ('bwrap', 'xdg-dbus-proxy', 'dbus-daemon'): r['other'].append(int(d))
    return r
def fdkinds(pid):
    c = collections.Counter()
    for f in os.listdir(f'/proc/{pid}/fd'):
        try: t = os.readlink(f'/proc/{pid}/fd/{f}')
        except OSError: continue
        c['anon:' + t[11:] if t.startswith('anon_inode') else t.split(':')[0] if ':[' in t else 'memfd' if 'memfd' in t else 'deleted' if t.endswith('(deleted)') else 'dev' if t.startswith('/dev') else 'file'] += 1
    return c
def one(pid):
    v = dict(re.findall(r'(\w+):\s+(\d+) kB', open(f'/proc/{pid}/smaps_rollup').read()))
    st = open(f'/proc/{pid}/stat').read().rsplit(')', 1)[1].split()
    vol = inv = 0
    for t in os.listdir(f'/proc/{pid}/task'):
        try: s = open(f'/proc/{pid}/task/{t}/status').read()
        except OSError: continue
        vol += int(re.search(r'\nvoluntary_ctxt_switches:\s+(\d+)', s).group(1))
        inv += int(re.search(r'nonvoluntary_ctxt_switches:\s+(\d+)', s).group(1))
    io = dict(l.split(': ') for l in open(f'/proc/{pid}/io').read().strip().split('\n'))
    return {'anon': int(v['Pss_Anon']), 'pss': int(v['Pss']), 'fd': fdkinds(pid), 'thr': int(st[17]), 'ticks': int(st[11]) + int(st[12]),
            'wake': vol, 'wrote': int(io['write_bytes']), 'wchar': int(io['wchar'])}
def look():
    r = {}
    for k, pids in procs().items():
        t = {'n': len(pids), 'anon': 0, 'pss': 0, 'fd': collections.Counter(), 'thr': 0, 'ticks': 0, 'wake': 0, 'wrote': 0, 'wchar': 0}
        for pid in pids:
            try: o = one(pid)
            except (OSError, AttributeError): t['n'] -= 1; continue
            for f in o: t[f] += o[f]
        r[k] = t
    return r
def settled(quiet=1.6):
    """The lowest of three looks: a page process on its way out or a pending free is not growth."""
    time.sleep(quiet); best = look()
    for _ in range(2):
        time.sleep(0.4); n = look()
        for k in n:
            if n[k]['n'] < best[k]['n'] or n[k]['n'] == best[k]['n'] and n[k]['anon'] < best[k]['anon']: best[k] = n[k]
    return best

rows, t_round = [], []
def sample(i, quiet=1.6):
    s = settled(quiet)
    ms = statistics.median(t_round) * 1000 if t_round else 0; t_round.clear()
    b, n, p = (s[k] for k in KINDS)
    rows.append((i, s, ms))
    print(f"{i:5d} | {b['anon']:7d} {b['pss']:7d} fd {sum(b['fd'].values()):4d} thr {b['thr']:3d} | {n['anon']:6d} {n['pss']:6d} fd {sum(n['fd'].values()):4d} thr {n['thr']:3d}"
          f" | {p['n']:2d}: {p['anon']:7d} {p['pss']:7d} fd {sum(p['fd'].values()):4d} | {ms:6.0f} ms" + (f" | other {s['other']['n']}" if s['other']['n'] else ''), flush=True)
def slope(xs, ys):
    mx, my = statistics.mean(xs), statistics.mean(ys); d = sum((a - mx) ** 2 for a in xs)
    return sum((a - mx) * (b - my) for a, b in zip(xs, ys)) / d if d else 0
def summary(name):
    if len(rows) < 4: return
    half = rows[len(rows) // 2:]; first = rows[1:len(rows) // 2 + 1]
    out = {}
    for lab, part in (('first half', first), ('second half', half)):
        xs = [r[0] for r in part]; line = []
        for k in KINDS:
            line.append(f"{k} {slope(xs, [r[1][k]['anon'] for r in part]):+.2f} KB, {slope(xs, [sum(r[1][k]['fd'].values()) for r in part]):+.3f} fd, {slope(xs, [r[1][k]['thr'] for r in part]):+.3f} thr")
        print(f"  per round, {lab}: " + ' | '.join(line))
        out[lab] = line
    a, b = rows[0][1]['browser']['fd'], rows[-1][1]['browser']['fd']
    print('  browser files:', dict(b), '| change:', {k: b[k] - a[k] for k in set(a) | set(b) if b[k] != a[k]})
    a, b = rows[0][1]['network']['fd'], rows[-1][1]['network']['fd']
    print('  network files change:', {k: b[k] - a[k] for k in set(a) | set(b) if b[k] != a[k]})
    print(f'  time of a round: {rows[1][2]:.0f} ms at first, {rows[-1][2]:.0f} ms at the end; missed: {dict(fails)}')
    json.dump([(r[0], {k: {**v, 'fd': dict(v['fd'])} for k, v in r[1].items()}, r[2]) for r in rows], open(f'{P}/{name}.json', 'w'))
def loop(rounds, step, act, warm=0):
    for i in range(warm): act(i)
    t_round.clear(); sample(0)
    for i in range(1, rounds + 1):
        t = time.time(); act(warm + i - 1); t_round.append(time.time() - t)
        if app.poll() is not None: print('SPARROW IS GONE, code', app.returncode, 'at round', i); break
        if i % step == 0: sample(i)
        if os.environ.get('ENDURE_TRACE') and i in (step, rounds): heap('from' if i == step else 'to')

def heap(name):
    """With LD_PRELOAD endure-trace.so: "from" starts noting what is allocated, "to" writes what is left of it."""
    time.sleep(2); open(f'{P}/{name}', 'w'); until(lambda: not os.path.exists(f'{P}/{name}'), 40); fails.pop('until', 0)
    if name == 'to' and os.path.exists(f'{P}/trace.{app.pid}'): os.rename(f'{P}/trace.{app.pid}', f'{P}/trace-{sys.argv[1]}')
def start(*urls):
    global app
    env = dict(os.environ, LD_PRELOAD=os.environ['TT'] + '/endure-trace.so') if os.environ.get('ENDURE_TRACE') else None
    app = subprocess.Popen([BIN, *urls], env=env, stdout=open(LOG, 'a'), stderr=subprocess.STDOUT)
    until(lambda: win('Sparrow$'), 40); time.sleep(1)
    x('search', '--onlyvisible', '--name', 'Sparrow$', 'windowactivate', '--sync'); time.sleep(1.5)
def config(text):
    os.makedirs(CONF, exist_ok=True)
    open(CONF + '/config.ini', 'a').write(text + '\n')

# ---------- scenarios: each gets rounds and step ----------
def s_nothing(n, st):
    start(BASE + '/p0'); loop(n, st, lambda i: (key('shift'), time.sleep(0.3)))
def s_tab(n, st):
    start(BASE + '/t0')
    def act(i): key('ctrl+t'); go(f't{i % 30}'); key('ctrl+w'); time.sleep(0.05)
    loop(n, st, act, 5)
def s_tabhome(n, st):
    start(BASE + '/t0')
    def act(i): key('ctrl+t'); until(lambda: title().startswith('Start')); time.sleep(0.15); key('ctrl+w'); time.sleep(0.1)
    loop(n, st, act, 5)
def s_private(n, st):
    start(BASE + '/t0')
    def act(i): key('ctrl+shift+p'); time.sleep(0.1); go(f't{i % 30}'); key('ctrl+w'); time.sleep(0.05)
    loop(n, st, act, 5)
def s_middle(n, st):        # middle click opens in the background; shown, then closed
    start(BASE + '/p5')
    def act(i): click(300, 200, 2); time.sleep(0.15); loads('p6', lambda: key('ctrl+Tab')); key('ctrl+w'); time.sleep(0.1)
    loop(n, st, act, 5)
def s_blank(n, st):
    start(BASE + '/b1')
    def act(i): loads('t2', lambda: click(300, 200)); key('ctrl+w'); time.sleep(0.1)
    loop(n, st, act, 5)
def s_popup(n, st):
    start(BASE + '/o1')
    k = [0]
    def act(i):
        k[0] += 1; ok = loads(f'c{k[0]}', lambda: click(300, 200)); ok and key('ctrl+w'); time.sleep(0.15 if k[0] % 3 else 2.1)   # Sparrow allows three in a row
    loop(n, st, act, 4)
def s_links(n, st):
    start(BASE + '/p0')
    loop(n, st, lambda i: loads(f'p{i+1}', lambda: click(300, 200)), 0)
def s_links2(n, st):        # the same 20 pages again and again
    start(BASE + '/p0')
    def act(i):
        k = i % 20
        loads(f'p{k+1}', lambda: click(300, 200)) if k else go('p1')
    loop(n, st, act, 0)
def s_address(n, st):
    start(BASE + '/t0'); loop(n, st, lambda i: go(f't{i}'), 5)
def s_backfwd(n, st):
    start(BASE + '/p0')
    for i in range(1, 6): loads(f'p{i}', lambda: click(300, 200))
    def act(i):
        a = i % 10
        loads(f'p{4 - a}', lambda: key('alt+Left')) if a < 5 else loads(f'p{a - 4}', lambda: key('alt+Right'))
    loop(n - n % 10, st, act, 10)
def s_reload(n, st):
    start(BASE + '/p0'); loop(n, st, lambda i: loads('p0', lambda: key('F5')), 5)
def s_hash(n, st):
    start(BASE + '/h1'); k = [0]
    def act(i): k[0] += 1; loads(f'h{k[0]}', lambda: click(300, 200))
    loop(n, st, act, 5)
def s_fail(n, st):          # a page that cannot load: nobody listens there
    start(BASE + '/t0')
    def act(i):
        key('ctrl+l'); x('type', '--delay', '2', '--', f'127.0.0.1:{9000 + i % 50}/z'); key('Return'); time.sleep(0.35)
    loop(n, st, act, 5)
def s_light(n, st):         # simple view on and off
    start(BASE + '/p0')
    def act(i): click(863, 17); time.sleep(0.45)
    loop(n, st, act, 4)
def s_zoom(n, st):
    start(BASE + '/p0')
    def act(i): key('ctrl+plus'); time.sleep(.05); key('ctrl+plus'); time.sleep(.05); key('ctrl+0'); time.sleep(.05)
    loop(n, st, act, 5)
def s_sleep(n, st):         # 6 tabs of which 2 may be awake: every switch wakes one and puts one to sleep
    config('max-live-tabs=2')
    start(BASE + '/t0')
    for i in range(1, 6): key('ctrl+t'); go(f't{i}')
    st0 = [5]
    def act(i): st0[0] = (st0[0] + 1) % 6; loads(f't{st0[0]}', lambda: key('ctrl+Tab')); time.sleep(0.1)
    loop(n, st, act, 12)
def s_reopen(n, st):
    start(BASE + '/t0'); key('ctrl+t'); go('t1')
    def act(i): key('ctrl+w'); time.sleep(0.15); loads('t1', lambda: key('ctrl+shift+t'))
    loop(n, st, act, 5)
def s_settings(n, st):      # the window, all of its pages (they are made at once) and a search
    start(BASE + '/t0')
    def act(i):
        menu(); key('Up', 'Up', 'Return')
        w = until(lambda: win('^Sparrow settings$'))
        if w: time.sleep(0.15); x('type', '--delay', '5', 'dark'); time.sleep(0.15); key('Escape'); time.sleep(.05); key('Escape'); until(lambda: not win('^Sparrow settings$')) or key('Escape')
    loop(n, st, act, 5)
def s_settingspages(n, st):
    start(BASE + '/t0')
    def act(i):
        menu(); key('Up', 'Up', 'Return')
        w = until(lambda: win('^Sparrow settings$'))
        if not w: return
        g = dict(l.split('=') for l in x('getwindowgeometry', '--shell', w[0]).split('\n') if '=' in l)
        for k in range(11): x('mousemove', int(g['X']) + 90, int(g['Y']) + 63 + 31 * k, 'click', 1); time.sleep(0.04)
        key('Escape'); until(lambda: not win('^Sparrow settings$'))
    loop(n, st, act, 5)
def menu(): click(981, 16); time.sleep(0.25)
def window(name, opener, n, st, close='Escape'):
    start(BASE + '/t0')
    def act(i):
        opener()
        if until(lambda: win(name)): time.sleep(0.1); key(close); until(lambda: not win(name))
    loop(n, st, act, 5)
def s_bookmarks(n, st): window('ookmark', lambda: key('ctrl+shift+o'), n, st)
def s_perf(n, st): window('running', lambda: key('shift+Escape'), n, st)
def s_downloads(n, st): window('^Downloads$', lambda: key('ctrl+j'), n, st)
def s_site(n, st):
    def op(): click(941, 16); time.sleep(0.25); key('Up', 'Up', 'Return')
    window('ite settings|ettings for', op, n, st)
def s_menu(n, st):
    start(BASE + '/t0')
    def act(i): menu(); key('Escape'); time.sleep(.05); click(941, 16); time.sleep(.2); key('Escape'); time.sleep(.05); click(300, 300, 3); time.sleep(.25); key('Escape'); time.sleep(.05); click(100, 50, 3); time.sleep(.2); key('Escape'); time.sleep(.05)
    loop(n, st, act, 5)
def s_find(n, st):
    start(BASE + '/p0')
    def act(i): key('ctrl+f'); time.sleep(.05); x('type', '--delay', '5', 'words'); key('Return'); time.sleep(.1); key('Escape'); time.sleep(.05)
    loop(n, st, act, 5)
def s_about(n, st):
    start(BASE + '/t0')
    def act(i): key('ctrl+l'); x('type', '--delay', '2', 'sparrow:about'); key('Return'); until(lambda: title().startswith('About')); go('t0')
    loop(n, st, act, 5)
def s_auto(n, st, kind='auto'):     # n: hundreds of address changes
    start(BASE + '/' + kind)
    k = [0]
    def act(i): k[0] += 100; wait(f'{kind}{k[0]}', 0, 60) or fails.update(['auto'])
    loop(n, st, act, 1)
def s_repl(n, st): s_auto(n, st, 'repl')
def s_poll(n, st): s_auto(n, st, 'poll')
def s_selfreload(n, st):            # n: reloads, one a second, seen by the server
    start(BASE + '/reload1')
    loop(n, st, lambda i: wait('reload1', seen['reload1'], 20) or fails.update(['reload']), 3)
def s_app(n, st):
    start(BASE + '/app'); loop(n, st, lambda i: time.sleep(1), 3)

def s_star(n, st):                  # bookmark added, then removed in the little window under the star
    start(BASE + '/t0')
    def act(i): key('ctrl+d'); time.sleep(.12); key('shift+Tab', 'shift+Tab', 'space'); time.sleep(.12)
    loop(n, st, act, 4); print('  bookmarks file:', repr(open(DATA + '/bookmarks').read()[-200:]))
def s_sitetoggle(n, st):            # "Block ads and trackers here" on and off in the shield's menu
    start(BASE + '/t0')
    def act(i): loads('t0', lambda: (click(941, 16), time.sleep(.2), key('Down', 'Return')))
    loop(n, st, act, 4); print('  sites.ini:', repr(open(CONF + '/sites.ini').read()[-200:]))
def s_dark(n, st):                  # dark mode for the site, in the site window (search the Settings one)
    config('dark=true'); start(BASE + '/p0'); loop(n, st, lambda i: loads('p0', lambda: key('F5')), 5)
def s_save(n, st):                  # small files saved; the list of them stays
    start(BASE + '/d1')
    def act(i):
        before = len(os.listdir(HOME + '/Downloads')); click(300, 200); time.sleep(.35); key('Return')
        if until(lambda: len(os.listdir(HOME + '/Downloads')) > before, 5): time.sleep(.15)
        key('Escape'); time.sleep(.05); x('search', '--onlyvisible', '--name', ' - Sparrow$', 'windowactivate')
    loop(n, st, act, 3); print('  files saved:', len(os.listdir(HOME + '/Downloads')))
def s_refuse(n, st):                # asked, and answered with Cancel; the page is loaded again each time
    start(BASE + '/d1')
    def act(i): click(300, 200); time.sleep(.35); key('Escape'); time.sleep(.1); loads('d1', lambda: key('F5'))
    loop(n, st, act, 3)
def s_cancel(n, st):                # a slow download cancelled half way in the downloads window
    start(BASE + '/ds1')
    def act(i):
        click(300, 200); time.sleep(.35); key('Return'); w = until(lambda: win('^Downloads$'), 5)
        if w:
            time.sleep(.3); g = dict(l.split('=') for l in x('getwindowgeometry', '--shell', w[0]).split('\n') if '=' in l)
            if i == 0: shot('cancel1')
            x('mousemove', int(g['X']) + int(os.environ.get('CX', 60)), int(g['Y']) + int(os.environ.get('CY', 290)), 'click', 1); time.sleep(.2)
            if i == 0: shot('cancel2')
            key('Escape'); time.sleep(.05); x('search', '--onlyvisible', '--name', ' - Sparrow$', 'windowactivate')
    loop(n, st, act, 1); print('  files left:', os.listdir(HOME + '/Downloads')[:5])
def shot(n): subprocess.run(['python3', '-I', os.environ['PROJ'] + '/tests/regression/shot.py', f'{P}/{n}.png'])

def rest(label, secs):
    """What every process does while nobody does anything: processor ticks (10 ms), wake-ups, bytes to disk."""
    a = look(); t = time.time(); time.sleep(secs); b = look(); t = time.time() - t
    print(f'  {label} ({t:.0f} s): ' + ' | '.join(f"{k} {b[k]['ticks'] - a[k]['ticks']} ticks, {(b[k]['wake'] - a[k]['wake']) / t:.1f} wakes/s, {b[k]['wrote'] - a[k]['wrote']} B to disk, {b[k]['wchar'] - a[k]['wchar']} B written" for k in KINDS), flush=True)
def s_idle(n, st):                  # n: seconds of each part
    config('max-live-tabs=5'); start(BASE + '/p0')
    for i in range(1, 5): key('ctrl+t'); go(f'p{i * 10}')
    time.sleep(15); sample(0); rest('5 tabs, in front', n)
    w = win(' - Sparrow$')[0]; x('windowminimize', w); time.sleep(3); rest('minimised', n)
    x('windowmap', w); x('windowactivate', w); time.sleep(3); rest('back again', n // 2)
    key('ctrl+w', 'ctrl+w', 'ctrl+w'); time.sleep(8); rest('2 tabs', n // 2); sample(1)
def s_behind(n, st):                # busy pages in a background tab, and in a minimised window
    config('max-live-tabs=5')
    start(BASE + '/t0')
    for kind in ('t9', 'busy', 'timers', 'anim', 'poll', 'reload2', 'app'):
        key('ctrl+t'); go(kind); time.sleep(2); rest(kind + ' in front', n); key('ctrl+shift+ISO_Left_Tab'); time.sleep(1); x('key', 'ctrl+Page_Up') if title() == kind + ' - Sparrow' else 0
        time.sleep(3); print('   shown now:', title()); rest(kind + ' behind', n)
        x('key', 'ctrl+Page_Down'); time.sleep(1); w = win('Sparrow$')[0]; x('windowminimize', w); time.sleep(3); rest(kind + ' minimised', n); x('windowmap', w); x('windowactivate', w); time.sleep(1)
        print('   closing:', title()); key('ctrl+w'); time.sleep(1.5)
def s_writes(n, st):                # n: page loads. The profile is on the disk here, not in memory
    import shutil; tt = os.environ['TT']
    cache = os.path.join(os.environ['XDG_CACHE_HOME'], 'sparrow')
    shutil.copytree(tt + '/seed/cache', cache); shutil.copytree(tt + '/seed/data', DATA); config('[browser]\nlist-update=off\nrestore-session=false'); os.sync()
    start(BASE + '/t0'); time.sleep(20); rest('idle', 100)
    a = look()
    for i in range(n): go(f'p{i * 3}'); time.sleep(4)
    time.sleep(6); b = look()
    print(f'  {n} pages by address: ' + ' | '.join(f"{k} {(b[k]['wrote'] - a[k]['wrote']) / n / 1024:.0f} KB to disk each, {(b[k]['wchar'] - a[k]['wchar']) / n / 1024:.0f} KB written" for k in KINDS), flush=True)
    a = look()
    for i in range(n): key('ctrl+Tab' if i % 2 else 'ctrl+t'); time.sleep(4)
    b = look()
    print(f'  {n} tab changes: ' + ' | '.join(f"{k} {(b[k]['wrote'] - a[k]['wrote']) / n / 1024:.0f} KB to disk each" for k in KINDS), flush=True)
    key('ctrl+l'); go('auto'); time.sleep(3); rest('page that changes its address 10 times a second', 60)
    go('repl'); time.sleep(3); rest('the same with replaceState', 60)
    go('reload3'); time.sleep(3); rest('page that reloads itself every second', 60)
    key('ctrl+q'); app.wait(20); subprocess.run(['du', '-ak', '--max-depth=3', P + '/prof'], stdout=open(P + '/du', 'w')); shutil.rmtree(P + '/prof')
def s_manytabs(n, st):              # n sleeping tabs from a session file
    os.makedirs(DATA, exist_ok=True); open(DATA + '/session', 'w').write('0\n' + ''.join(f'http://{BASE}/t{i}\n' for i in range(n)))
    open(CONF + '/config.ini', 'w').write('[browser]\nlist-update=off\nrestore-session=true\nmax-live-tabs=3\n')
    t = time.time(); start(); print(f'  started in {time.time() - t:.1f} s'); time.sleep(5); sample(0)
    def act(i): loads(f't{(i + 1) % n}', lambda: key('ctrl+Tab'))
    for i in range(st): t = time.time(); act(i); t_round.append(time.time() - t); time.sleep(.2)
    sample(1); rest('idle', 20); print('  session file:', os.path.getsize(DATA + '/session'), 'bytes;', 'title', title())
def s_socks(n, st):                 # the encrypted-DNS helper alone: n connections through it, 8 at a time
    import socket
    p = subprocess.Popen([BIN, '--doh-proxy', 'https://127.0.0.1:1/dns-query'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    p.stdin.write('secret\n'); p.stdin.flush(); port = int(p.stdout.readline().split()[1])
    def once(k, bad=0):
        s = socket.create_connection(('127.0.0.1', port), 20)
        s.sendall(b'\x05\x01\x02'); s.recv(2); s.sendall(b'\x01\x01u\x06secret'); s.recv(2)
        if bad == 1: s.close(); return
        name = b'no-such-name%d.example.org' % k
        s.sendall(b'\x05\x01\x00' + (b'\x03' + bytes([len(name)]) + name if bad == 2 else b'\x01\x7f\x00\x00\x01') + struct.pack('>H', PORT)); r = s.recv(10)
        if bad != 2:
            s.sendall(b'GET /t1 HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n')
            if bad != 3:
                while s.recv(65536): pass
        s.close()
    def show(i): o = one(p.pid); print(f"  {i:5d}: anon {o['anon']} KB, files {sum(o['fd'].values())}, threads {o['thr']}, ticks {o['ticks']}", flush=True)
    show(0)
    for r in range(10):
        ts = [threading.Thread(target=lambda a=a: [once(a * 1000 + k, (k % 4 if k % 3 == 0 else 0)) for k in range(n // 80)]) for a in range(8)]
        [t.start() for t in ts]; [t.join() for t in ts]; time.sleep(1); show((r + 1) * (n // 80) * 8)
    time.sleep(20); show('after 20 quiet s'.__len__()); p.stdin.close(); time.sleep(1); print('  ended with its parent:', p.poll()); os._exit(0)
def s_clear(n, st):                 # Settings, "Clear browsing data", yes
    start(BASE + '/p0')
    def act(i):
        go(f'p{i}'); menu(); key('Up', 'Up', 'Return')
        if not until(lambda: win('^Sparrow settings$')): return
        time.sleep(.2); x('type', '--delay', '5', 'clear browsing data'); time.sleep(.5); key('Return'); time.sleep(.4)
        if i == 0: shot('clear1')
        key('space'); time.sleep(.4)
        if i == 0: shot('clear2')
        key('Tab'); key('Return'); time.sleep(.6)      # Cancel has the focus
        if i == 0: shot('clear3')
        x('search', '--name', '^Sparrow settings$', 'windowactivate'); key('Escape', 'Escape'); until(lambda: not win('^Sparrow settings$'), 3) or key('Escape')
        x('search', '--onlyvisible', '--name', ' - Sparrow$', 'windowactivate'); key('Escape'); time.sleep(.2)
    loop(n, st, act, 1)

def s_mix(n, st):                   # a little of everything, for the build that looks for leaks (LEAKS=1)
    config('max-live-tabs=3'); start(BASE + '/p0'); k = [0]
    def act(i):
        go(f't{i}'); key('ctrl+t'); time.sleep(.3); go(f'p{i}'); loads(f'p{i+1}', lambda: click(300, 200)); loads(f'p{i}', lambda: key('alt+Left')); loads(f'p{i}', lambda: key('F5'))
        key('ctrl+shift+p'); time.sleep(.3); go('t7'); key('ctrl+w'); time.sleep(.2)
        go('fail'); key('ctrl+l'); x('type', '--delay', '2', '--', '127.0.0.1:9001/z'); key('Return'); time.sleep(.6); go('b1'); loads('t2', lambda: click(300, 200)); key('ctrl+w'); time.sleep(.2)
        go('o1'); k[0] += 1; loads('c1', lambda: click(300, 200), 4); time.sleep(.2); title().startswith('c1') and key('ctrl+w'); time.sleep(.2)
        go('t3'); key('ctrl+f'); x('type', '--delay', '5', 'words'); key('Return'); time.sleep(.2); key('Escape')
        for opener, name in ((lambda: key('ctrl+shift+o'), 'ookmark'), (lambda: key('shift+Escape'), 'running'), (lambda: key('ctrl+j'), '^Downloads$'),
                             (lambda: (click(941, 16), time.sleep(.3), key('Up', 'Up', 'Return')), 'ite settings|ettings for'), (lambda: (menu(), key('Up', 'Up', 'Return')), '^Sparrow settings$')):
            opener()
            if until(lambda: win(name), 6):
                time.sleep(.4)
                if 'Sparrow set' in name: x('type', '--delay', '5', 'dark'); time.sleep(.4); key('Escape'); time.sleep(.1)
                key('Escape'); until(lambda: not win(name), 4)
        menu(); key('Escape'); time.sleep(.1); click(300, 400, 3); time.sleep(.5); key('Escape'); time.sleep(.1); click(100, 50, 3); time.sleep(.3); key('Escape')
        key('ctrl+d'); time.sleep(.4); key('shift+Tab', 'shift+Tab', 'space'); time.sleep(.3)
        loads('t3', lambda: (click(941, 16), time.sleep(.3), key('Down', 'Return')))
        click(863, 17); time.sleep(.6); click(863, 17); time.sleep(.6); key('ctrl+plus', 'ctrl+0')
        go('d1'); click(300, 200); time.sleep(.6); key('Return'); time.sleep(.8); key('Escape'); x('search', '--onlyvisible', '--name', ' - Sparrow$', 'windowactivate'); time.sleep(.2)
        go('sparrow'); key('ctrl+w'); time.sleep(.3); loads('sparrow', lambda: key('ctrl+shift+t')); key('ctrl+w'); time.sleep(.3)
    loop(n, st, act, 0); time.sleep(3)

def s_typing(n, st):                # Ctrl+L, a moment, a new address typed: does it go there when the page's address changes meanwhile?
    config('search=http://127.0.0.1:8080/search?q=%s')
    start(BASE + '/t0'); key('ctrl+l'); good = collections.Counter(); all_ = collections.Counter()
    for i in range(n):
        for kind, before, wait_ in (('t2', .8, 1.2), ('once', .8, 1.2), ('redirect', .3, 2.2), ('auto', .8, .35)):
            key('ctrl+l'); x('type', '--delay', '2', '--', f'{BASE}/{kind}'); key('Return'); time.sleep(before)
            key('ctrl+l'); time.sleep(wait_); asked.clear(); x('type', '--delay', '2', '--', f'{BASE}/s{i}')
            time.sleep(.2)
            if i == 0: subprocess.run(['python3', '-I', os.environ['PROJ'] + '/tests/regression/shot.py', f'{P}/typing-{kind}.png'])
            key('Return'); time.sleep(1); all_[kind] += 1; good[kind] += asked[-1:] == [f'/s{i}']
            if asked[-1:] != [f'/s{i}'] and i < 3: print(f'  {kind}: typed /s{i}, asked for {asked[-1:]}, title {title()}')
    for how in ('ctrl+l', 'click'):
        key('ctrl+l'); x('type', '--delay', '2', '--', f'{BASE}/once?private=secret'); key('Return'); time.sleep(.8)
        key('ctrl+l') if how == 'ctrl+l' else click(500, 17)
        time.sleep(1.2); asked.clear(); x('type', '--delay', '2', '--', 'two words'); time.sleep(.2); key('Return'); time.sleep(1.5); print(f'  {how}, a search for "two words" asks for: {asked}')
    for k in all_: print(f'  {k}: {good[k]} of {all_[k]} typed addresses opened')
def s_changes(n, st):               # what ten changes a second cost: text in the page, its title, its address, both
    os.makedirs(DATA, exist_ok=True)
    for marks in (0, 3000):
        open(DATA + '/bookmarks', 'w').write(''.join(f'https://www.example{i}.org/some/page/{i}.html\tA bookmark with the number {i}\tFolder {i % 9}\t0\n' for i in range(marks)))
        start(BASE + '/t0'); print(f'  with {marks} bookmarks')
        for kind in ('paint', 'title', 'auto', 'repl'): key('ctrl+l'); x('type', '--delay', '2', '--', f'{BASE}/{kind}'); key('Return'); time.sleep(3); rest(kind, n)
        key('ctrl+t'); time.sleep(3); rest('repl, behind another tab', n); key('ctrl+q'); app.wait(20)
    start('sparrow:about')
def s_control(n, st):               # the engine without Sparrow, for comparing (endure-control.c)
    env = dict(os.environ, LD_PRELOAD=os.environ['TT'] + '/endure-trace.so') if os.environ.get('ENDURE_TRACE') else None
    for f in os.environ['FLAGS'].split(','): subprocess.run([os.environ['TT'] + '/endure-control', str(n), str(st), f, f'http://{BASE}/t'], stderr=subprocess.DEVNULL, env=env)
    os._exit(0)

def main():
    name, n, st = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 0
    st = st or max(1, n // 10); sys.stdout.reconfigure(line_buffering=True)
    if os.environ.get('EXTRA'): config(os.environ['EXTRA'].replace(',', '\n'))
    threading.Thread(target=Srv(('127.0.0.1', PORT), H).serve_forever, daemon=True).start()
    print(f"== {name}: {n} rounds, {os.path.basename(BIN)}\nround | browser anon pss KB            | network                        | pages: anon pss               | a round")
    t = time.time()
    globals()['s_' + name](n, st)
    summary(name)
    subprocess.run(['python3', '-I', os.environ['PROJ'] + '/tests/regression/shot.py', f'{P}/end-{name}.png'])
    if app.poll() is None:
        key('ctrl+q')
        try: app.wait(25)
        except subprocess.TimeoutExpired: print('  ctrl+Q did not end it'); app.terminate(); app.wait(20)
    log = open(LOG).read()
    print(f"  end code {app.returncode}, critical lines {log.count('CRITICAL')}, page processes stopped {log.count('page process stopped')}, took {time.time() - t:.0f} s")
if __name__ == '__main__': main()
