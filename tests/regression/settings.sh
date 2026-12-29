. $1/lib.sh; profile settings
# The settings window on a small screen: every page, then searches. Run on its own with
#   SCREEN=800x600 tests/run-regression.sh settings      (ON=debian12 for Debian 12's libraries)
# and look at the st-*.png pictures. A second argument DARK=1 is not needed: DARK=1 in the
# environment turns dark mode on first.
rm -rf $P/data $P/config/sparrow/*
[ -n "$DARK" ] && printf '[browser]\ndark=true\n' > $P/config/sparrow/config.ini
start $H/one; pause 14
xdotool search --name ' - Sparrow$' windowsize 800 600 windowmove 0 0; pause 2
xdotool mousemove 781 16 click 1; pause 1.5
python3 -I $S/shot.py $S/st-menu.png
xdotool key Up Up Return; pause 4        # Settings... is above Quit
W=$(xdotool search --name '^Sparrow settings$' | head -1)
[ -z "$W" ] && { echo "the settings window did not open"; stop; exit; }
xdotool windowmove $W 0 0; pause 1
eval $(xdotool getwindowgeometry --shell $W); echo "settings window: ${WIDTH}x$HEIGHT"
ticks() { Q=$(pgrep -f "^(bwrap .*)?$S/proj/sparrow(-bin)?( |$)" | tail -1); [ -n "$Q" ] && awk '{print $14+$15}' /proc/$Q/stat; }
python3 -I $S/shot.py $S/st-0.png
for i in ${PAGES-0 1 2 3 4 5 6 7 8 9 10}; do
  xdotool mousemove 90 $((63 + 31*i)) click 1; pause 1.2; python3 -I $S/shot.py $S/st-p$i-a.png
  xdotool mousemove 480 300; for k in 1 2 3 4 5 6 7 8; do xdotool click 5; done; pause 0.8; python3 -I $S/shot.py $S/st-p$i-b.png
  for k in 1 2 3 4 5 6 7 8; do xdotool click 5; done; pause 0.8; python3 -I $S/shot.py $S/st-p$i-c.png
done
a=$(ticks); pause 3; b=$(ticks); echo "after visiting every page: idle ticks $((b-a))"
foc() { xdotool windowfocus $W 2>/dev/null; }
find() { foc; xdotool mousemove 90 24 click 1; pause 0.3; foc; xdotool key ctrl+a BackSpace; xdotool type --delay 40 "$1"; pause 1.2; python3 -I $S/shot.py "$S/st-q-$2.png"; }
n=0; for q in picture dark cookie gpu cache password memory "clear history" "ad"; do n=$((n+1)); find "$q" $n; done
find "dark" go; foc; xdotool key Return; pause 1.5; python3 -I $S/shot.py $S/st-go-dark.png
find "cookie" go2; foc; xdotool key Down Return; pause 1.5; python3 -I $S/shot.py $S/st-go-cookie.png
find "threads" go3; foc; xdotool key Return; pause 1.5; python3 -I $S/shot.py $S/st-go-threads.png
find "dns" go4; foc; xdotool key Escape; pause 1; python3 -I $S/shot.py $S/st-escape1.png
echo "after one Escape, window open: $(xdotool search --name '^Sparrow settings$' | wc -l)"
foc; xdotool key Escape; pause 1; echo "after a second Escape, window open: $(xdotool search --name '^Sparrow settings$' | wc -l)"
echo "critical lines: $(grep -c CRITICAL $S/app.log)"
stop
