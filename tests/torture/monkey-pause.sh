#!/bin/bash
# Everything a user, the system or the page can do while a page is paused for lack of memory (pause.h).
# The shortage is played (SPARROW_TEST_PRESSURE). Each case has a cage of its own, five at a time.
. "$(dirname "$0")/cage.sh"
common='export SPARROW_TEST_PRESSURE=/tmp/pressure; echo "900 0" > /tmp/pressure
cat > /tmp/s.py <<X
import http.server,socketserver
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s,*a): pass
    def do_GET(s):
        b=b"<title>ticks</title><body style=margin:0><textarea style=width:700px;height:300px></textarea><a target=_blank href=/child style=display:block;height:200px;background:#ccc>x</a><script>let n=0;setInterval(()=>document.title=\"ticks \"+ ++n,400);onbeforeunload=e=>{e.preventDefault();return 1}</script>"
        s.send_response(200);s.send_header("Content-Type","text/html");s.send_header("Content-Length",str(len(b)));s.end_headers();s.wfile.write(b)
socketserver.ThreadingTCPServer.allow_reuse_address=True
socketserver.ThreadingTCPServer(("127.0.0.1",8000),H).serve_forever()
X
python3 -I /tmp/s.py & sleep 1; A=http://127.0.0.1:8000
stopped() { local n=0 p; for p in $(pgrep WebKitWebProces); do [ "$(awk "/^State/{print \$2}" /proc/$p/status 2>/dev/null)" = T ] && n=$((n+1)); done; echo $n; }
squeeze() { echo "5 50" > /tmp/pressure; for i in $(seq 120); do [ $(stopped) -gt 0 ] && break; sleep .5; done; echo "900 0" > /tmp/pressure; [ $(stopped) -gt 0 ] || echo "WAS NOT PAUSED"; sleep .5; }
runs() { local a="$(title)"; sleep 2; [ "$a" = "$(title)" ] && echo "still ($a)" || echo "goes on"; }
answers() { key ctrl+t; sleep 1.5; case "$(title)" in *New\ tab*|Start*) echo yes;; *) echo "NO ($(title))";; esac; }
end() { sleep 1; echo "  stopped: $(stopped) | page processes: $(pgrep -c WebKitWebProces) | $(verdict > /tmp/v; head -${1:-9} /tmp/v)"; }
finish() { [ -n "$(browser)" ] && quit; sleep 1; echo "  after the end: page processes left $(pgrep -c WebKitWebProces)"; }
launch $A/a; sleep 3; '
one() { local n=$1 what=$2; shift 2; { echo "== $what"; cage 1100 750 "pause-$n${TAG:+-$TAG}" "$common $*"; } > "$TT/runs/pause-$n${TAG:+-$TAG}.txt" 2>&1; }
want=${*:-close last window typed reload back killed other child twice switch settings term unload}
for c in $want; do
case $c in
close)  one $c "closing the paused tab" 'key ctrl+t; sleep 1; go $A/b; sleep 3; squeeze; key ctrl+w; sleep 2; echo "  in front: $(title), $(runs)"; end; finish';;
last)   one $c "closing the only, paused tab" 'squeeze; key ctrl+w; sleep 3; end; finish';;
window) one $c "Ctrl+Q while paused" 'squeeze; key ctrl+q; sleep 3; end; finish';;
typed)  one $c "Ctrl+Q with typed text in the paused page: the question must come" 'click 300 200; type hello; sleep 1; squeeze; key ctrl+q; sleep 4; shot asked; echo "  windows: $(xdotool search --onlyvisible --name . 2>/dev/null | wc -l), browser $(alive && echo stays || echo GONE)"; end; finish';;
reload) one $c "reloading the paused page" 'squeeze; key F5; sleep 4; echo "  $(runs)"; shot reload; end; finish';;
back)   one $c "Back from the paused page" 'go $A/b; sleep 3; squeeze; key alt+Left; sleep 4; echo "  $(runs), answers: $(answers)"; end; finish';;
killed) one $c "the system ends the paused process" 'squeeze; for p in $(pgrep WebKitWebProces); do [ "$(awk "/^State/{print \$2}" /proc/$p/status)" = T ] && kill -KILL $p; done; sleep 2; shot killed; echo "  answers: $(answers)"; end; finish';;
other)  one $c "somebody else lets the process go on" 'squeeze; pkill -CONT WebKitWebProces; sleep 2; echo "  $(runs)"; click 60 122; sleep 2; end; finish';;
child)  one $c "a page and the tab it opened share a process" 'click 200 450; sleep 3; squeeze; key ctrl+Page_Up; sleep 1; echo "  first tab: $(runs)"; key ctrl+Page_Down; key ctrl+w; sleep 2; echo "  after closing the second: $(runs)"; end; finish';;
twice)  one $c "let it go on, load again, paused again, stop" 'squeeze; click 244 158; sleep 1; echo "  $(runs)"; key F5; sleep 3; squeeze; click 119 158; sleep 3; shot stopped; echo "  answers: $(answers)"; end; finish';;
switch) one $c "twenty tab changes and new pages while one is paused" 'squeeze; key ctrl+t; sleep 1; go $A/c; sleep 3; for i in $(seq 20); do key ctrl+Tab; sleep .2; done; sleep 1; echo "  $(title) $(runs)"; end; finish';;
settings) one $c "switched off in Settings: not paused" 'printf "\n[memory]\npause-heavy-pages=false\n" >> ~/.config/sparrow/config.ini; quit; launch $A/a; sleep 2; echo "5 50" > /tmp/pressure; sleep 40; echo "  $(runs)"; end; finish';;
term)   one $c "logging out while paused" 'squeeze; s=$(date +%s%N); quit; echo "  ended after $(( ($(date +%s%N)-s)/1000000 )) ms"; end; finish';;
unload) one $c "the paused tab is unloaded for lack of memory" 'squeeze; key ctrl+t; sleep 1; for i in 1 2 3 4 5; do go $A/$i; sleep 2; key ctrl+t; sleep 1; done; sleep 6; key ctrl+1; sleep 3; echo "  first tab: $(title) $(runs)"; end; finish';;
esac & sleep .5
done; wait; for c in $want; do cat "$TT/runs/pause-$c${TAG:+-$TAG}.txt"; done
