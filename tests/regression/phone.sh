. $1/lib.sh; profile phone
# The phone layout, on a phone-sized screen. Run on its own:
#   SCREEN=360x720 tests/run-regression.sh phone
#   SCREEN=720x1440 GDK_SCALE=2 tests/run-regression.sh phone      (a phone at scale 2)
# then look at p-*.png. Every window must fit the screen ("too wide" and "too tall" lines say
# which do not).
rm -rf $P/data $P/config/sparrow/*; start $H/img; pause 18
eval $(xdpyinfo | awk '/dimensions:/ { split($2, d, "x"); print "SW=" d[1] " SH=" d[2] }')
SC=${GDK_SCALE:-1}
# Escape in a window by its title (there is no window manager to move the focus)
esc() { w=$(xdotool search --name "^$1\$" | head -1); [ -n "$w" ] && xdotool windowfocus --sync $w && xdotool key Escape; pause 1; }
shot() { pause 1.5; python3 -I $S/shot.py "$S/p-$1.png"; }
# every window shown, against the screen
fits() { for w in $(xdotool search --onlyvisible --name '.' 2>/dev/null); do
    eval $(xdotool getwindowgeometry --shell $w); n=$(xdotool getwindowname $w)
    [ "$WIDTH" -gt 1 ] && [ "$WIDTH" -gt "$SW" ] && echo "$1: too wide: '$n' $WIDTH > $SW"
    [ "$HEIGHT" -gt 1 ] && [ "$HEIGHT" -gt "$SH" ] && echo "$1: too tall: '$n' $HEIGHT > $SH"; done; true; }
MW=$(xdotool search --name ' - Sparrow$' | head -1); eval $(xdotool getwindowgeometry --shell $MW)
echo "screen ${SW}x$SH, main window ${WIDTH}x$HEIGHT"
WX=$X WY=$Y WW=$WIDTH WH=$HEIGHT
# the bottom bar: six buttons of equal width, Back Forward Tabs Simple-view Shield Menu
bar() { xdotool mousemove $((WX + WW * (2 * $1 + 1) / 12)) $((WY + WH - 18 * SC)) click 1; }
hold() { xdotool mousemove $((WX + WW * (2 * $1 + 1) / 12)) $((WY + WH - 18 * SC)) mousedown 1; pause 1.2; xdotool mouseup 1; }
shot main; fits main
# a second page, so there is history
key ctrl+l; xdotool type --delay 20 "$H/"; xdotool key Return; pause 4
echo "title: $(title)"
hold 0; shot history; echo "history menu: $(xdotool search --onlyvisible --class sparrow | wc -l) windows"; xdotool key Escape; pause 1
bar 0; pause 3; echo "after Back: $(title)"
key ctrl+t; pause 2; key ctrl+t; pause 2
bar 2; shot tabs; fits tabs
# the first row: back to the first tab
xdotool mousemove $((WX + WW / 3)) $((WY + 105 * SC)) click 1; pause 2; echo "chosen from the list: $(title)"
bar 2; pause 1; key ctrl+w; pause 1; shot tabs-closed
xdotool mousemove $((WX + 40 * SC)) $((WY + 56 * SC)) click 1; pause 1      # Done
bar 5; shot menu; fits menu; xdotool key Escape; pause 1
bar 4; shot shield; xdotool key Escape; pause 1
# Settings: the last-but-one menu item
bar 5; pause 1; xdotool key Up Up Return; pause 3
SWIN=$(xdotool search --name '^Sparrow settings$' | head -1)
if [ -n "$SWIN" ]; then
    shot settings-list; fits settings
    eval $(xdotool getwindowgeometry --shell $SWIN)
    xdotool mousemove $((X + WIDTH / 2)) $((Y + 110 * SC)) click 1; shot settings-page
    xdotool windowfocus --sync $SWIN; xdotool key Escape; shot settings-back
    xdotool mousemove $((X + WIDTH / 2)) $((Y + 30 * SC)) click 1; xdotool windowfocus --sync $SWIN; xdotool type --delay 40 cookies; shot settings-search
    xdotool key Return; shot settings-found
    xdotool windowfocus --sync $SWIN; xdotool key Escape; shot settings-esc1; xdotool key Escape; shot settings-esc2
    echo "settings window open after Escapes: $(xdotool search --name '^Sparrow settings$' | wc -l)"
else
    echo "settings: did not open"
fi
key ctrl+shift+o; shot bookmarks; fits bookmarks; esc Bookmarks
key shift+Escape; shot performance; fits performance; esc "How Sparrow is running"
key ctrl+j; shot downloads; fits downloads; esc Downloads
# wider than 640: the desktop layout comes back; narrow again: the phone one
# (the wide layout cannot be as narrow as a phone: the first resize only gets below 600)
xdotool windowsize $MW 800 $WH; shot wide; xdotool windowsize $MW $WW $WH; pause 1; xdotool windowsize $MW $WW $WH; shot narrow-again
eval $(xdotool getwindowgeometry --shell $MW); echo "narrow again: ${WIDTH}x$HEIGHT"
echo "alive: $(kill -0 $PID 2>/dev/null && echo yes || echo no)"
echo "critical lines: $(grep -c CRITICAL $S/app.log)"
stop
