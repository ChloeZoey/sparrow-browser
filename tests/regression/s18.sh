. $1/lib.sh; profile status18
# "How Sparrow is running": the chosen tab is put to sleep, the one in front is not, "Go to tab"
# switches, and the wheel over the list of tabs moves the window once the list is at its end.
rm -rf $P/config/sparrow/* $P/data; mkdir -p $P/config/gtk-3.0; printf '[Settings]\ngtk-font-name=Sans 10\n' > $P/config/gtk-3.0/settings.ini
wait_for() { for i in $(seq 60); do case "$(title)" in "$1"*) break;; esac; pause 0.5; done; pause ${2:-1}; }
start $H/long; wait_for long 2; key ctrl+t; pause 1; key ctrl+l; xdotool type "$H/form"; xdotool key Return; wait_for form 2
key shift+Escape; pause 4; W=$(xdotool search --name '^How Sparrow is running$' | tail -1)
eval $(xdotool getwindowgeometry --shell $W); at() { xdotool mousemove $((X + $1)) $((Y + $2)) click ${3:-1}; pause ${4:-1}; }
look() { python3 -I $S/shot.py $S/s18-$1.png; }
FIRST=275 SECOND=317 GO=367     # the two rows of the list, and the buttons under them
echo "page processes with two tabs loaded: $(procs)"; look open
for row in $FIRST $SECOND; do at 300 $row; at 208 $GO 1 2.5; done     # one of the two rows is the tab in front
echo "both tabs told to sleep: $(procs), in front still: $(title)"; look slept
for row in $FIRST $SECOND; do at 300 $row; at 60 $GO 1 1.5; echo "$(title)"; done | sort | tr '\n' '|'; echo " after Go to tab on each"
at 300 $SECOND 5 0.3; for i in $(seq 25); do xdotool click 5; done; pause 1; look end
stop
