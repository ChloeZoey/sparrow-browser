#!/bin/bash
# Start-up time, memory and processor time, measured the same way every time, on a virtual
# screen. For comparing a change against the program before it.
#   tests/perf.sh [program]           RUNS=5 by default; NET=1 adds real sites; PAGES="url ..."
#   Work folders are kept in ~/.cache/sparrow-test-runs/perf.*; delete them when done.
#   SPARROW_TEST_SETTINGS / any other variable set here reaches the program
# Prints, per page, the median of RUNS starts: ms until the window exists, ms until the page's
# title shows, processor time (ticks of 10 ms, all browser processes) from start until 8 s
# after the title, memory (PSS, MB) of each kind of process and in all, and idle ticks over 5 s.
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$T"); BIN=${1:-$PROJ/sparrow}
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
RUNS=${RUNS:-5}
K="$HOME/.cache/sparrow-test-runs"; mkdir -p "$K"
W=$(mktemp -d "$K/perf.XXXXXX"); P=$W/prof
mkdir -p $P/config/sparrow $P/data $P/cache "$W/site"
printf '[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n%s\n' "$EXTRA_CONFIG" \
    > $P/config/sparrow/config.ini
# a page with the kind of weight a news page has: many elements, rules, pictures and a script
python3 -I - "$W/site" <<'EOF'
import sys, os, base64, zlib, struct
d = sys.argv[1]
def png(w, h, seed):
    rows = b''.join(b'\0' + b''.join(bytes(((x * seed + y * 7) & 255, (x + y * seed) & 255, 90)) for x in range(w)) for y in range(h))
    c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(rows)) + c(b'IEND', b'')
for i in range(12): open(f'{d}/p{i}.png', 'wb').write(png(320, 200, i + 3))
css = ''.join(f'.c{i} .x{i % 37} > span:hover, .c{i}:not(.y) a{{color:#{i*997 % 4096:03x};margin:{i%9}px;padding:{i%5}px}}\n' for i in range(1500))
open(f'{d}/site.css', 'w').write(css)
open(f'{d}/app.js', 'w').write('let n=0;' + ''.join(f'function f{i}(a){{return a*{i}+n++}}\n' for i in range(3000)) +
    'document.querySelectorAll("p").forEach((p,i)=>p.dataset.k=f1(i));')
items = ''.join(f'<article class="c{i} x{i%37}"><h2><a href="/a{i}">Headline number {i} about something</a></h2>'
                f'<p>Paragraph {i} with <span>some</span> <b>words</b> and a <a href="/l{i}">link</a>. ' + 'Text text text. ' * 12 +
                (f'<img src="p{i%12}.png" width=320 height=200 alt="picture {i}">' if i % 10 == 0 else '') + '</p></article>'
                for i in range(600))
open(f'{d}/news.html', 'w').write(f'<!doctype html><html><head><title>news page</title><link rel=stylesheet href=site.css>'
    f'<meta name=viewport content="width=device-width"></head><body><nav>' + ' '.join(f'<a href=/s{i}>Section {i}</a>' for i in range(40)) +
    f'</nav><main>{items}</main><script src=app.js></script></body></html>')
# script-heavy: builds a big object graph and walks it; the title appears when it is done
open(f'{d}/heavy.html', 'w').write("""<!doctype html><body><script>
const t0 = performance.now(); let nodes = [];
for (let i = 0; i < 400000; i++) nodes.push({id: i, name: 'node' + i, kids: [], data: new Array(8).fill(i)});
for (let i = 1; i < nodes.length; i++) nodes[(i * 7919) % i].kids.push(nodes[i]);
let sum = 0;
for (let r = 0; r < 6; r++) { const stack = [nodes[0]]; while (stack.length) { const n = stack.pop(); sum += n.data[r] + n.name.length; for (const k of n.kids) stack.push(k); } }
const m = new Map(); for (let i = 0; i < 300000; i++) m.set('k' + (i * 31 % 100003), {v: i, s: String(i).repeat(3)});
nodes = null;
document.title = 'heavy page ' + Math.round(performance.now() - t0) + ' ms';
</script>""")
open(f'{d}/blank.html', 'w').write('<!doctype html><title>blank page</title><p>hello')
EOF
n=150; while [ -e /tmp/.X11-unix/X$n ]; do n=$((n+1)); done
Xvfb :$n -screen 0 1100x750x24 > "$W/xvfb.log" 2>&1 & XV=$!; export DISPLAY=:$n
port=8796; python3 -I -m http.server $port -b 127.0.0.1 -d "$W/site" > "$W/server.log" 2>&1 & SRV=$!
trap 'kill $XV $SRV 2>/dev/null; pkill -f "^$BIN( |$)" 2>/dev/null; sleep 1; rm -rf "$P"' EXIT
sleep 1
export XDG_CONFIG_HOME=$P/config XDG_DATA_HOME=$P/data XDG_CACHE_HOME=$P/cache SPARROW_SKIP_SETUP=1 \
       SPARROW_NEW_INSTANCE=1 SPARROW_NO_TEST_OFFER=1

# the block lists are compiled at the first start; that is not what is measured
"$BIN" http://127.0.0.1:$port/blank.html > "$W/app.log" 2>&1 & PID=$!
for i in $(seq 120); do [ -n "$(ls $P/cache/sparrow/filters 2>/dev/null)" ] && \
    xdotool search --name 'blank page - Sparrow' >/dev/null 2>&1 && break; sleep 1; done
sleep 8; kill $PID; wait $PID 2>/dev/null; sleep 1

pages="http://127.0.0.1:$port/blank.html http://127.0.0.1:$port/news.html http://127.0.0.1:$port/heavy.html"
[ -n "$NET" ] && pages="$pages https://en.wikipedia.org/wiki/Linux https://www.bbc.com/news https://lite.cnn.com/"
[ -n "$PAGES" ] && pages=$PAGES          # addresses of your own choice
for url in $pages; do
  for r in $(seq $RUNS); do
    rm -rf $P/cache/sparrow/WebKitCache
    sync; t0=$(date +%s%N)
    "$BIN" "$url" >> "$W/app.log" 2>&1 & PID=$!
    tw=; tt=
    for i in $(seq 3000); do
        name=$(xdotool search --name ' - Sparrow$' getwindowname 2>/dev/null | head -1)
        [ -z "$tw" ] && [ -n "$(xdotool search --name 'Sparrow' 2>/dev/null)" ] && tw=$(( ($(date +%s%N) - t0) / 1000000 ))
        case "$name" in ""|"Sparrow"|*"Loading"*|"New tab - Sparrow"|http*) ;; *) tt=$(( ($(date +%s%N) - t0) / 1000000 )); break;; esac
        python3 -c 'import time;time.sleep(0.01)'
    done
    sleep 8
    python3 -I "$T/perf-sample.py" $PID > "$W/sample1" ; sleep 5
    python3 -I "$T/perf-sample.py" $PID > "$W/sample2"
    python3 -I - "$url" "$tw" "$tt" "$W/sample1" "$W/sample2" "$name" >> "$W/rows" <<'EOF'
import sys, json
url, tw, tt, a, b, name = sys.argv[1:]
a, b = json.load(open(a)), json.load(open(b))
print(json.dumps({'url': url, 'window': int(tw or -1), 'title': int(tt or -1), 'ticks': a['ticks'],
                  'idle': b['ticks'] - a['ticks'], 'pss': a['pss'], 'kinds': a['kinds'], 'name': name}))
EOF
    kill $PID; wait $PID 2>/dev/null; sleep 1
  done
done
python3 -I - "$W/rows" <<'EOF'
import sys, json, statistics as st
rows = [json.loads(l) for l in open(sys.argv[1])]
med = lambda xs: st.median(xs) if xs else 0
for url in dict.fromkeys(r['url'] for r in rows):
    rs = [r for r in rows if r['url'] == url and r['title'] > 0 and r['pss'] > 0]
    failed = sum(1 for r in rows if r['url'] == url) - len(rs)
    if not rs: print(url, ': every run failed'); continue
    kinds = sorted({k for r in rs for k in r['kinds']})
    print(f"{url.split('/',3)[-1] or url}  (n={len(rs)}" + (f", {failed} failed: left out)" if failed else ")"))
    print(f"   window {med([r['window'] for r in rs]):.0f} ms | title {med([r['title'] for r in rs]):.0f} ms"
          f" (min {min(r['title'] for r in rs)}, max {max(r['title'] for r in rs)})"
          f" | processor {med([r['ticks'] for r in rs]):.0f} ticks | idle {med([r['idle'] for r in rs]):.0f} ticks")
    print(f"   PSS {med([r['pss'] for r in rs]):.1f} MB (min {min(r['pss'] for r in rs):.1f}, max {max(r['pss'] for r in rs):.1f}): " +
          ', '.join(f"{k} {med([r['kinds'].get(k, 0) for r in rs]):.1f}" for k in kinds))
EOF
echo "work folder: $W"
