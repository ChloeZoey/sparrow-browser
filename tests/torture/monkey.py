#!/usr/bin/env python3
"""Random driver for tests/torture/monkey.sh (runs inside a cage).

monkey.py serve PORT          only the local test pages (also https with a bad certificate on PORT+1)
monkey.py run SEED SECONDS    random input, repeatable by its seed; every action is written with its
                              number to $P/actions as the xdotool command it was
monkey.py replay FILE [A B]   the commands of such a file again, all or numbers A to B
"""
import http.server, os, random, shlex, signal, socketserver, ssl, subprocess, sys, threading, time, urllib.parse

P = os.environ.get('P', '/tmp')
PORT = 8000

# ---------- pages ----------

LINKS = ''.join('<a href="/%s">%s</a> ' % (p, p) for p in (
    'long', 'form', 'ask', 'unload', 'popup', 'files', 'down', 'frames', 'auth', 'slow', 'busy', 'post', 'title'))
STYLE = '<style>body{font:20px sans-serif}a,button,input,select{display:inline-block;margin:6px;padding:8px}</style>'
PAGES = {
    'long': '<title>Long page</title>' + ''.join('<p>Paragraph %d with <a href="/long?%d">a link</a> and text to '
            'find: sparrow.</p>' % (i, i) for i in range(150)),
    'form': '<title>Form</title><form method=post action=/post><input name=a autofocus placeholder=text>'
            '<input type=password name=b><textarea name=c></textarea><select><option>1<option>2</select>'
            '<input type=file><input type=color><input type=date><button>Send</button></form>',
    'post': '<title>Posted</title><p>Reload me.</p><a href="javascript:location.reload()">reload</a>',
    'ask': '<title>Questions</title><button onclick="alert(1)">alert</button><button onclick="confirm(2)">confirm</button>'
           '<button onclick="prompt(3)">prompt</button><button onclick="navigator.geolocation.getCurrentPosition(()=>{})">where</button>'
           '<button onclick="print()">print</button><button onclick="Notification.requestPermission()">notify</button>'
           '<button onclick="for(let i=0;i<5;i++)alert(i)">many</button><button onclick="document.body.requestFullscreen()">full</button>'
           '<button onclick="setTimeout(()=>alert(4),1500)">later</button>',
    'unload': '<title>Unload</title><textarea autofocus oninput="onbeforeunload=e=>{e.preventDefault();return 1}">'
              '</textarea><a href="/long">leave</a>',
    'popup': '<title>Popups</title><button onclick="open(\'/child\',\'\',\'width=300,height=300\')">open</button>'
             '<button onclick="w=open(\'/child\');setTimeout(()=>w.close(),700)">open and close</button>'
             '<button onclick="open(\'about:blank\')">blank</button><button onclick="close()">close me</button>'
             '<a href="/long" target=_blank>new tab</a><button onclick="for(let i=0;i<6;i++)open(\'/child\')">six</button>',
    'child': '<title>Child</title><button onclick="close()">close</button><button onclick="opener&&opener.alert(5)">ask there</button>'
             '<button onclick="opener&&opener.close()">close opener</button><input placeholder=type>'
             '<button onclick="setTimeout(()=>close(),1500);print()">print and close</button>'
             '<button onclick="setTimeout(()=>close(),1000);alert(6)">alert and close</button><a href="/down.bin">file</a>',
    'files': '<title>File</title><input type=file><input type=file multiple><input type=file webkitdirectory>',
    'down': '<title>Downloads</title><a href="/small.bin">small</a><a href="/slow.bin">slow</a><a href="/cut.bin">cut</a>'
            '<a href="/run.sh">program</a><a href="/slow.bin" target=_blank>new tab</a><a download="x.txt" href="data:text/plain,hello">data</a>'
            '<button onclick="for(let i=0;i<4;i++){let a=document.createElement(\'a\');a.href=\'/small.bin?\'+i;a.click()}">four</button>',
    'frames': '<title>Frames</title><iframe src="/ask" width=400 height=200></iframe><iframe src="/form" width=400 height=200></iframe>'
              '<iframe src="http://localhost:%d/long" width=400 height=200></iframe>' % PORT,
    'busy': '<title>Busy</title><button onclick="let t=Date.now();while(Date.now()-t<6000);">six seconds</button>'
            '<button onclick="while(1);">for ever</button>',
    # /run?SCRIPT runs it soon after loading, /click?SCRIPT at each click on the page
    'run': '<title>Run</title><script>setTimeout(()=>eval(decodeURIComponent(location.search.slice(1))),300)</script>',
    'click': '<title>Click</title><style>html{height:100%}</style><script>onclick=()=>eval(decodeURIComponent(location.search.slice(1)))</script>',
    'title': '<title>t</title><script>let i=0;setInterval(()=>{document.title="\\u202e<b>&amp;"+i+++"\\ud83d\\ude00";history.replaceState(0,"","/title?"+i)},40)</script>',
}

class Page(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def send(self, body, kind='text/html; charset=utf-8', code=200, more=(), length=None):
        body = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(length or len(body)))
        for k, v in more: self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)
    def do_POST(self):
        self.rfile.read(int(self.headers.get('Content-Length') or 0))
        self.do_GET()
    def do_GET(self):
        name = urllib.parse.urlsplit(self.path).path.strip('/')
        try:
            if name == 'auth':
                if not self.headers.get('Authorization'):
                    return self.send('no', code=401, more=[('WWW-Authenticate', 'Basic realm="monkey"')])
                return self.send(STYLE + LINKS + '<title>In</title>in')
            if name in ('small.bin', 'run.sh'):
                return self.send(b'x' * 5000, 'application/octet-stream', more=[('Content-Disposition', 'attachment')])
            if name in ('slow.bin', 'cut.bin'):
                self.send(b'x' * 5000, 'application/octet-stream', more=[('Content-Disposition', 'attachment')], length=400000)
                for i in range(6 if name == 'cut.bin' else 79):
                    self.wfile.write(b'x' * 5000); self.wfile.flush(); time.sleep(.25)
                self.close_connection = True
                return
            if name == 'slow':
                self.send(STYLE + '<title>Slow</title>' + LINKS, length=60000)
                for i in range(15): self.wfile.write(b'<p>more</p>\n'); self.wfile.flush(); time.sleep(.5)
                self.close_connection = True
                return
            if name == 'never': time.sleep(60); return
            if name in PAGES or not name:
                return self.send('<!doctype html>' + STYLE + PAGES.get(name, '<title>Start of the test</title>') + '<p>' + LINKS)
            self.send('<title>404</title>none', code=404)
        except OSError:
            self.close_connection = True

class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    def handle_error(self, *a): pass

def serve(port):
    global PORT
    PORT = port
    s = Server(('127.0.0.1', port), Page)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    try:
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', '/tmp/k.pem', '-out', '/tmp/c.pem',
                        '-days', '2', '-subj', '/CN=nobody'], stderr=subprocess.DEVNULL, check=True)
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.load_cert_chain('/tmp/c.pem', '/tmp/k.pem')
        t = Server(('127.0.0.1', port + 1), Page)
        t.socket = c.wrap_socket(t.socket, server_side=True)
        threading.Thread(target=t.serve_forever, daemon=True).start()
    except Exception as e:
        print('no https:', e, file=sys.stderr)

# ---------- the monkey ----------

KEYS = ('ctrl+t ctrl+t ctrl+shift+t ctrl+w ctrl+w ctrl+r F5 ctrl+f ctrl+d ctrl+shift+o ctrl+j ctrl+shift+p ctrl+p ctrl+plus '
        'ctrl+minus ctrl+0 ctrl+1 ctrl+2 ctrl+3 ctrl+9 ctrl+Tab ctrl+shift+Tab ctrl+Page_Up ctrl+Page_Down alt+Left alt+Right '
        'F3 shift+F3 F6 ctrl+l F11 F11 shift+Escape Escape ctrl+a ctrl+c ctrl+v ctrl+x F10 shift+F10 Menu').split()
PLAIN = ('Escape Escape Return Return Tab Tab shift+Tab Up Down Down Left Right space Delete BackSpace Home End Page_Down '
         'alt+Down alt+F4').split()
JUNK = ['sparrow', 'example.org', '%s%n%s', '<b>&amp;"\'', '\u00fc\u00df\u4e2d\u6587\u0627\u0644', '\U0001f426\U0001f426', '\u202eabc', '-1', '99999999999',
        '!w', '!w linux', 'javascript:alert(1)', 'sparrow:about', 'sparrow:bookmarks', 'about:blank', '/etc', '~/', 'a' * 300, ' ', '\\', '!x http://%s']
SITES = ['', 'long', 'form', 'ask', 'ask', 'unload', 'popup', 'popup', 'child', 'files', 'down', 'down', 'frames', 'auth', 'slow', 'busy', 'post', 'title', 'never']

class Monkey:
    def __init__(self, seed, helper):
        self.r = random.Random(seed)
        self.x = subprocess.Popen([helper], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, errors='replace')
        self.n = 0
        self.log = open(P + '/actions', 'a', buffering=1)
        self.start = time.time()
        self.main_size = (1000, 680)
    def say(self, text): self.log.write('# %.1f %s\n' % (time.time() - self.start, text))
    def do(self, *args):
        self.n += 1
        self.log.write('%d\t%.1f\t%s\n' % (self.n, time.time() - self.start, shlex.join(args)))
        subprocess.run(['xdotool', *args], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30)
    def windows(self):
        self.x.stdin.write('list\n'); self.x.stdin.flush()
        out = []
        for line in iter(self.x.stdout.readline, '.\n'):
            if not line: raise SystemExit('helper gone')
            f = line.rstrip('\n').split(' ', 6)
            out.append((int(f[0]), int(f[1]), int(f[2]), int(f[3]), int(f[4]), f[5], f[6] if len(f) > 6 else ''))
        return out
    def ping(self, ms):
        self.x.stdin.write('ping %d\n' % ms); self.x.stdin.flush()
        a = self.x.stdout.readline().strip()
        return 'none' if a == 'HANG' and not self.windows() else a      # it was just closing
    def main_window(self, ws):
        for w in ws:
            if w[5] == 'w' and (w[6].endswith('- Sparrow') or w[6].endswith('(private)')): return w
    def spot(self, w, where=None):
        """A place in a window; for the main window mostly where its controls are."""
        r = self.r
        fx, fy = r.random(), r.random()
        if where == 'bar': fy = 20 / max(w[4], 21)
        elif where == 'tabs': fy = 58 / max(w[4], 59)
        elif where == 'bottom': fy = 1 - 18 / max(w[4], 19)
        elif where == 'buttons': fy = 1 - 22 / max(w[4], 23)
        return int(w[1] + 2 + fx * (w[3] - 5)), int(w[2] + 2 + fy * (w[4] - 5))
    def step(self):
        r = self.r
        kind = r.random()
        pick, where = r.random(), r.choice([None, None, None, 'bar', 'bar', 'tabs', 'tabs', 'bottom'])
        lower = r.choice([None, None, 'buttons'])
        ws = self.windows()
        if not ws: time.sleep(.3); return
        top = ws[-1] if pick < .8 else r.choice(ws)
        main = self.main_window(ws)
        if top is not main: where = lower
        x, y = self.spot(top, where)
        x, y = str(x), str(y)
        if kind < .36: self.do('mousemove', x, y, 'click', '1')
        elif kind < .44: self.do('mousemove', x, y, 'click', '3')
        elif kind < .48: self.do('mousemove', x, y, 'click', '2')
        elif kind < .52: self.do('mousemove', x, y, 'click', '--repeat', r.choice('223'), '--delay', '40', '1')
        elif kind < .54: self.do('mousemove', x, y, 'click', '--repeat', '6', r.choice('45'))
        elif kind < .56:
            self.do('mousemove', x, y, 'mousedown', '1', 'sleep', '0.7', 'mouseup', '1')
        elif kind < .58:
            a, b = self.spot(top, where)
            self.do('mousemove', x, y, 'mousedown', '1', 'mousemove', str(a), str(b), 'sleep', '0.05', 'mousemove', str(a + 3), str(b), 'mouseup', '1')
        elif kind < .74: self.do('key', '--clearmodifiers', r.choice(KEYS))
        elif kind < .83: self.do('key', '--clearmodifiers', *[r.choice(PLAIN) for _ in range(r.choice([1, 1, 2, 4]))])
        elif kind < .87: self.do('type', '--delay', '4', '--', r.choice(JUNK))
        elif kind < .94:
            self.do('key', '--clearmodifiers', 'ctrl+l')
            site = r.choice(SITES)
            host = 'http://127.0.0.1:8000/' if r.random() < .93 else r.choice(['https://127.0.0.1:8001/', 'http://localhost:8000/', 'http://127.0.0.1:9/'])
            self.do('type', '--delay', '2', '--', host + site)
            self.do('key', 'Return')
        elif kind < .965:
            w, h = r.choice([(360, 640), (420, 600), (590, 500), (610, 500), (800, 560), (1000, 680), (1000, 680), (300, 300)])
            if main: self.do('windowsize', str(main[0]), str(w), str(h))
        elif kind < .975 and main: self.do('windowactivate', str(r.choice(ws)[0]))
        elif kind < .98 and main: self.do('key', 'alt+F4')
        elif kind < .983: self.do('key', 'ctrl+q')
        else: self.do('sleep', str(r.choice([.2, .5, 1.5])))
        time.sleep(r.choice([0, 0, 0, .02, .1, .3]))

def pid_of_browser():
    out = subprocess.run(['pgrep', '-x', 'sparrow(-bin|-asan)?'], capture_output=True, text=True).stdout.split()
    return int(out[0]) if out else 0

def launch():
    log = open(P + '/log', 'a')
    return subprocess.Popen([os.environ['BIN'], 'http://127.0.0.1:8000/'], stdout=log, stderr=log)

def run(seed, seconds):
    serve(PORT)
    m = Monkey(seed, '/tmp/monkey-x')
    b = launch()
    first = time.time()
    while not m.windows() and time.time() - first < 60 and b.poll() is None: time.sleep(.2)
    time.sleep(1)
    m.start = time.time()
    exits, slow, bad = [], 0, []
    while time.time() - m.start < seconds:
        if b.poll() is not None:
            m.say('browser ended with %d; started again' % b.returncode)
            exits.append(b.returncode)
            b = launch()
            t = time.time()
            while not m.windows() and time.time() - t < 60 and b.poll() is None: time.sleep(.2)
            continue
        m.step()
        if m.n % 10 == 0:
            a = m.ping(9000)
            if a.startswith('alive'): slow = max(slow, int(a.split()[1]))
            if a == 'HANG':
                m.say('HANG'); bad.append('hang after action %d' % m.n)
                subprocess.run(['bash', '-c', 'python3 -I $PROJ/tests/regression/shot.py $P/hang.png'])
                os.kill(b.pid, signal.SIGABRT)          # with handle_abort the checks print where it was
                b.wait(20)
    # Afterwards it has to be usable: Escape out of everything, then a new tab, then a normal end.
    if b.poll() is None:
        for i in range(12):
            ws = m.windows()
            main = m.main_window(ws)
            if main and ws and ws[-1][0] == main[0] and i > 3: break
            if ws: m.do('windowactivate', str(ws[-1][0]))
            m.do('key', '--clearmodifiers', 'Escape')
            time.sleep(.3)
        ws = m.windows()
        main = m.main_window(ws)
        if main:
            m.do('windowactivate', str(main[0])); time.sleep(.3)
            for i in range(3):
                m.do('key', '--clearmodifiers', 'ctrl+t'); time.sleep(1.2)
                main = m.main_window(m.windows())
                if main and ('Start' in main[6] or 'New tab' in main[6]): break
            else: bad.append('no new tab at the end: %s' % (main[6] if main else '?'))
        elif b.poll() is None: bad.append('no main window at the end: %s' % ws)
        subprocess.run(['bash', '-c', 'python3 -I $PROJ/tests/regression/shot.py $P/end.png'])
    if b.poll() is None:
        t = time.time()
        b.send_signal(signal.SIGTERM)
        try: b.wait(15); exits.append(b.returncode)
        except subprocess.TimeoutExpired: bad.append('did not end'); b.kill()
        if time.time() - t > 5: bad.append('took %.0f s to end' % (time.time() - t))
    else: exits.append(b.returncode)
    odd = [e for e in exits if e]
    print('seed %s: %d actions, slowest answer %d ms, ended %d times%s%s' % (seed, m.n, slow, len(exits),
          ', exit codes ' + str(odd) if odd else '', '; ' + '; '.join(bad) if bad else ''))

def replay(path, a, b):
    serve(PORT)
    last = None
    for line in open(path):
        if line[0] == '#': continue
        n, t, cmd = line.rstrip('\n').split('\t')
        if not a <= int(n) <= b: continue
        t = float(t)
        if last is not None: time.sleep(max(0, min(t - last[0] - (time.time() - last[1]), 5)))
        last = (t, time.time())
        subprocess.run(['xdotool', *shlex.split(cmd)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

if __name__ == '__main__':
    what = sys.argv[1]
    if what == 'serve':
        serve(int(sys.argv[2])); threading.Event().wait()
    elif what == 'run': run(sys.argv[2], float(sys.argv[3]))
    elif what == 'replay':
        replay(sys.argv[2], *(map(int, sys.argv[3:5]) if len(sys.argv) > 4 else (0, 10**9)))
