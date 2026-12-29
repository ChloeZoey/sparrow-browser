. $1/lib.sh; profile win
# Opens Settings (every page, a search), site settings, bookmarks, performance and downloads, clicking by
# position. Run on its own: ON=debian12 tests/run-regression.sh windows; then look at w-*.png.
rm -rf $P/data $P/config/sparrow/*; start $H/img; pause 18
ticks() { Q=$(pgrep -f "^(bwrap .*)?$S/proj/sparrow(-bin)?( |$)" | tail -1); [ -n "$Q" ] && awk '{print $14+$15}' /proc/$Q/stat; }
# alive, and processor time used by the browser in 3 idle seconds (a loop shows as ~300 ticks)
ok() { pause 2; a=$(ticks); pause 3; b=$(ticks); python3 -I $S/shot.py "$S/w-$1.png"; if [ -n "$b" ]; then echo "$1: alive, idle ticks $((b-a))"; else echo "$1: GONE"; fi; }
xdotool mousemove 981 16 click 1; pause 1; xdotool mousemove 761 327 click 1; pause 3
SW=$(xdotool search --name '^Sparrow settings$' | head -1); eval $(xdotool getwindowgeometry --shell $SW)
at() { xdotool mousemove $((X + $1)) $((Y + $2)) click 1; }       # inside the settings window
n=0; for p in general appearance content blocking privacy speed network video data computer trouble; do
  at 90 $((63 + 31*n)) ; ok $p; n=$((n+1)); done
at 90 125; pause 1; at 475 136; pause 1; xdotool key Down Return; ok mode-changed
at 90 94; pause 1; at 223 124; ok darkmode; at 223 124; pause 1
at 90 24; xdotool windowfocus $SW; xdotool type --delay 40 threads; pause 1.5; ok search; xdotool key Return; ok search-result
at 715 480; ok closed
xdotool mousemove 981 16 click 1; pause 2; python3 -I $S/shot.py $S/w-menu.png; xdotool key Escape; pause 1
echo "images now: $(grep -h '^images' $P/config/sparrow/config.ini)"
xdotool mousemove 941 16 click 1; pause 1; xdotool mousemove 764 176 click 1; pause 3; ok site
xdotool mousemove 350 242 click 1; pause 4; ok site-toggled; xdotool mousemove 654 590 click 1; pause 1
key ctrl+shift+o; ok bookmarks; xdotool key Escape; pause 1
key shift+Escape; ok performance; xdotool key Escape; pause 1
key ctrl+j; ok downloads; xdotool key Escape; pause 1
echo "sites.ini: $(tr '\n' ' ' < $P/config/sparrow/sites.ini)"
echo "critical lines: $(grep -c CRITICAL $S/app.log)"
stop
