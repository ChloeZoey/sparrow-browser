. $1/lib.sh
# Clicking held-back pictures, on a page that tries to get in the way (server.py CLICKS).
# The title is "ev=<mouse events the page saw> last=<which page handler ran>".
profile img2; rm -rf $P/data $P/config/sparrow/*
printf '[browser]\nimages=large\n' > $P/config/sparrow/config.ini
mark() { N=$(wc -l < $S/server.log); }
got() { tail -n +$((N+1)) $S/server.log | grep -o '/i/[^ ?]*' | sed 's|/i/||' | sort | tr '\n' ' '; }
fresh() { stop 2>/dev/null; rm -f $P/data/sparrow/session; mark; start $H/clicks; pause ${1:-8}; mark; }
# at <column 0-3> <row 0-2> [dx dy]: the screen position of the middle of a box
at() { echo "$(( $1*270 + 125 + ${3:-0} )) $(( 71 + $2*170 + 75 + ${4:-0} ))"; }
click() { mark; xdotool mousemove $(at "$@") click 1; pause 2.5; }
say() { echo "$1: fetched [$(got)] $(title | sed 's/ - Sparrow//')"; }

fresh; echo "held at start, fetched: $(tail -n +1 $S/server.log | grep -c 'IMG /i/a.png')"; python3 -I $S/shot.py $S/i2-held.png
click 0 0;               say "picture in a link with a mousedown trap"
fresh; click 1 0;        say "under a see-through layer"
fresh; click 2 0;        say "told to ignore the mouse"
fresh; click 0 1;        say "under a visible menu (page's click expected)"
fresh; click 1 1 0 -62;  say "on text over a picture (page's click expected)"
fresh; click 1 1 0 30;   say "beside that text"
fresh; click 2 1;        say "picture that is not there"; python3 -I $S/shot.py $S/i2-missing.png
click 2 1;               say "  tried again"
fresh; mark; xdotool mousemove $(at 0 0) mousedown 1; pause 0.2; xdotool mousemove_relative 7 5; pause 0.2; xdotool mouseup 1; pause 2.5; say "hand moved while pressing"
fresh; mark; xdotool mousemove $(at 0 0) click --repeat 2 --delay 150 1; pause 3; say "double click"
click 0 0;               say "  a later click follows the link"
fresh; mark; xdotool mousemove 870 130 click 1; pause 2; say "slide picture"
pause 2; mark; xdotool mousemove 870 207 click 1; pause 2; say "  next slide stays held"

echo "--- right click"
menu() { fresh; xdotool mousemove $(at $1 $2) click 3; pause 1.5; [ -n "$3" ] && python3 -I $S/shot.py $S/$3; mark; xdotool key Down Return; pause 3; }
menu 0 2 i2-menu.png;    say "click without loading, link (page blocks its own menu)"
menu 1 2;                say "click without loading, script handler"
menu 2 2;                say "click without loading, handler opening a window"
fresh; click 1 2; xdotool mousemove $(at 1 2) click 3; pause 1.5; python3 -I $S/shot.py $S/i2-menu-loaded.png; xdotool key Escape; echo "(picture of the menu on a loaded image: i2-menu-loaded.png)"
stop
