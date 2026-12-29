. $1/lib.sh; profile sec16
# Popups get Sparrow's settings and keep typed text when memory is short; a page being printed
# is not taken away (tab closed, tab unloaded, quitting).
printf '[browser]\nmax-live-tabs=1\n' > $P/config/sparrow/config.ini; echo "XDG_DOCUMENTS_DIR=\"$P/dl\"" >> $P/config/user-dirs.dirs
wait_for() { for i in $(seq 40); do case "$(title)" in "$1"*) break;; esac; pause 0.5; done; pause ${2:-1}; }
start $H/pop1; wait_for "pop opener"; xdotool mousemove 200 250 click 1; wait_for "popup"; echo "$(title)"
xdotool mousemove 300 300 click 1; pause 0.5; xdotool type hello; pause 1; echo "$(title)"
key ctrl+1; pause 1; key ctrl+w; pause 2; for i in 1 2 3; do key ctrl+t; pause 1; done; pause 6
key ctrl+1; pause 3; echo "after its opener closed and memory ran short: $(title)"; stop
f=$P/dl/output.pdf
sheets() { python3 -I - $f <<'PY'
import re, sys, time
for i in range(120):                # until the end of the file is there
    try: d = open(sys.argv[1], "rb").read()
    except OSError: d = b""
    if b"%%EOF" in d[-9:]: break
    time.sleep(0.5)
n = [int(x) for x in re.findall(rb"/Count (\d+)", d)]
print(max(n) if n else len(re.findall(rb"/Type\s*/Page\b", d)), "sheets,", "whole file" if b"%%EOF" in d[-9:] else "cut short" if d else "no file")
PY
}
# the page is open in tab 1 of 2; prints it to a file, and returns while that is going on
print_it() { rm -f $f $P/data/sparrow/session; cd $P/dl; start $H/long; cd $S; wait_for "long" 2; key ctrl+t; pause 1; key ctrl+1; pause 2
  key ctrl+p; pause 3; xdotool mousemove 264 168 click 1; pause 1.5; xdotool mousemove 762 568 click 1; pause 0.2; }
print_it; key ctrl+2; echo "printing, another tab in front: $(sheets)"; stop
print_it; key ctrl+w; echo "printing, its tab closed: $(sheets)"; stop
print_it; key ctrl+q; pause 1.5; python3 -I $S/shot.py $S/s16-quit.png; key Escape; echo "printing, quit, 'stay open': $(sheets) | running: $(kill -0 $PID 2>/dev/null && echo yes || echo no)"
pause 2; key ctrl+q; pause 2; echo "quit after it is done, no question: running: $(kill -0 $PID 2>/dev/null && echo yes || echo no)"; stop
