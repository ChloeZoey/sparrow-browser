. $1/lib.sh; profile pause21
# A page that needs more memory than there is gets paused (pause.h). The shortage is played: free MB and waiting in a file.
D=$P/data/sparrow; rm -rf $D; printf '[browser]\nrestore-session=false\n' > $P/config/sparrow/config.ini
export SPARROW_TEST_PRESSURE=$P/pressure; fine() { echo "900 0" > $P/pressure; }; short() { echo "5 50" > $P/pressure; }
wait_for() { for i in $(seq 200); do case "$(title)" in "$1"*) break;; esac; pause 0.3; done; pause ${2:-1}; }
# the page processes of this Sparrow (in the sandbox, some steps below it)
pages() { local p u i; for p in $(pgrep WebKitWebProces); do u=$p; for i in 1 2 3 4 5 6; do u=$(awk '/^PPid/{print $2}' /proc/$u/status 2>/dev/null); [ "$u" = $PID ] && echo $p && break; [ "${u:-0}" -gt 1 ] || break; done; done; }
stopped() { local n=0 p; for p in $(pages); do [ "$(awk '/^State/{print $2}' /proc/$p/status 2>/dev/null)" = T ] && n=$((n+1)); done; echo $n; }
paused_wait() { for i in $(seq 110); do [ "$(stopped)" -gt 0 ] && break; pause 0.5; done; pause 1; }
runs() { local a=$(title); pause 2; [ "$a" = "$(title)" ] && echo "stands still" || echo "goes on"; }
visit() { key ctrl+l; pause 0.5; xdotool type "$H/$1"; key Return; wait_for ticks 1; }
fine; start "$H/ticks"; wait_for ticks 2; echo "enough memory: page $(runs)"
short; pause 11; fine; pause 12; echo "a short squeeze: paused $(stopped), page $(runs)"
short; paused_wait; fine; echo "a long one: paused $(stopped), page $(runs)"; python3 -I $S/shot.py $S/s21-paused.png
key ctrl+t; pause 2; echo "a new tab meanwhile: $(title)"; key ctrl+w; pause 1
xdotool mousemove 175 122 click 1; pause 2; python3 -I $S/shot.py $S/s21-on.png; echo "let it go on: paused $(stopped), page $(runs)"
short; pause 37; echo "the same page is not asked about again: paused $(stopped)"; fine; pause 6
visit 'ticks?2'; short; paused_wait; fine; echo "the next page is: paused $(stopped)"
xdotool mousemove 60 122 click 1; pause 3; python3 -I $S/shot.py $S/s21-stop.png; echo "stop it: paused $(stopped), processes left $(procs)"
visit 'ticks?3'; short; paused_wait; fine; echo "paused $(stopped)"; visit 'ticks?4'; echo "going to another page from a paused one: paused $(stopped), page $(runs)"
short; paused_wait; fine; echo "paused $(stopped)"; W=$(pages); stop; pause 1
n=0; for p in $W; do grep -q WebKitWeb /proc/$p/comm 2>/dev/null && n=$((n+1)); done; echo "ended while paused: Sparrow $(kill -0 $PID 2>/dev/null && echo alive || echo gone), page processes left behind $n"
start "$H/ticks?5"; wait_for ticks 1; short; paused_wait; fine; W=$(pages); echo "paused $(stopped)"; kill -9 $PID; wait $PID 2>/dev/null; pause 2
n=0; for p in $W; do grep -q WebKitWeb /proc/$p/comm 2>/dev/null && n=$((n+1)); done; echo "killed while paused: page processes left behind $n"
grep -c 'paused a page' $S/app.log
