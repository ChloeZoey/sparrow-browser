. $1/lib.sh; profile sec15
# A damaged cookie file does not stop browsing, exported site data arrives in another profile
# (also when the import was cut short before it was carried out), a list whose download breaks
# off is refused, and being ended by the system is a normal exit.
D=$P/data/sparrow; U="python3 -I $S/proj/tools/userdata.py"
wait_for() { for i in $(seq 40); do case "$(title)" in "$1"*) break;; esac; pause 0.5; done; pause ${2:-1}; }
start $H/setcookie; wait_for "cookie set" 3; stop
start $H/readcookie; wait_for "cookie="; echo "cookie kept: $(title)"; stop
truncate -s 5000 $D/cookies.sqlite
start $H/readcookie; wait_for "cookie="; echo "with a damaged cookie file: $(title)"
python3 -I $S/shot.py $S/s15-cookies.png; stop
start "$H/stored?pear"; wait_for "stored=" 3; stop
$U export $P/config/sparrow $D $S/s15.zip zip sitedata > /dev/null && echo "exported"
profile sec15b; D=$P/data/sparrow; mkdir -p $D
$U stage $S/s15.zip $P/config/sparrow $D sitedata > /dev/null && echo yes > $D/restore-requested
start $H/stored; wait_for "stored="; echo "in another profile, at an ordinary start: $(title) | request left: $(ls $D | grep -c restore-requested)"; stop
printf '[browser]\ngpu=true\nclear-cache-on-quit=true\n' > $P/config/sparrow/config.ini
for sig in HUP TERM INT; do rm -f $D/session; start $H/one; wait_for "page /one"; m=$(ls $D | grep -c gpu-trial)
  B=$(pgrep -P $PID -f proj/sparrow-bin | tail -1)      # behind a wrapper with ON=debian12 or alpine
  python3 -c "import os,signal; os.kill(${B:-$PID}, signal.SIG$sig)"; for i in $(seq 40); do kill -0 $PID 2>/dev/null || break; pause 0.2; done
  echo "$sig: ended $(kill -0 $PID 2>/dev/null && echo no || echo yes) | crash marker $m, then $(ls $D | grep -c gpu-trial) | page cache left $(ls -d $XDG_CACHE_HOME/sparrow/WebKitCache 2>/dev/null | wc -l) | tab kept $(grep -c /one $D/session)"; stop; done
python3 -I - $S/proj/tools/make-filters.py <<'P'
import importlib.util, socket, sys, threading
spec = importlib.util.spec_from_file_location("lists", sys.argv[1]); lists = importlib.util.module_from_spec(spec)
sys.argv = ["x"]; spec.loader.exec_module(lists)
def serve(answer):
    s = socket.socket(); s.bind(("127.0.0.1", 0)); s.listen(1)
    def go():
        c, _ = s.accept(); c.recv(9999); c.sendall(b"HTTP/1.1 200 OK\r\n" + answer); c.close()
    threading.Thread(target=go).start(); return "http://127.0.0.1:%d/" % s.getsockname()[1]
for what, answer in (("whole", b"Transfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n"),
                     ("cut short", b"Content-Length: 50\r\n\r\nhello"),
                     ("cut short, in chunks", b"Transfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n")):
    try: print("list download,", what + ":", lists.fetch(serve(answer)))
    except Exception as e: print("list download,", what + ":", "refused")
P
