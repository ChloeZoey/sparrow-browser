#!/bin/bash
# Sparrow's windows, menus and layouts used in odd orders: tests/torture/monkey-windows.sh [PART]
. "$(dirname "$0")/monkey-tabs.sh" none
MORE='
main() { xdotool search --onlyvisible --name "Sparrow( .private.)?$" | tail -1; }
resize() { xdotool windowsize --sync $(main) $1 $2; sleep .8; idle >/dev/null; }
'
part() { [ "$PART" ] && [ "$PART" != "$1" ] || aim windows-$1 "$PRE$MORE$2"; }
PART=$1
part layout '
fresh http://127.0.0.1:8000/long
key ctrl+d; sleep .8; shot l1; resize 420 600; shot l2; check "editor under the star, then the phone layout"
key Escape; sleep .3; key ctrl+d; sleep .8; shot l3; key Escape; sleep .5; resize 1000 660; key ctrl+d; sleep .8; shot l4; check "editor again after going back"; esc
click 983 38; sleep .5; resize 420 600; shot l5; key Down Return; check "menu open, then the phone layout"; esc
resize 1000 660; key ctrl+t; sleep .5; key ctrl+t; sleep .5; key ctrl+t; resize 420 600; shot l6
click 175 595; sleep .6; shot l7; check "list of tabs"
xdotool mousemove 450 126 click --repeat 2 --delay 30 1; sleep .5; shot l8; check "two quick clicks on close in the list"
xdotool mousemove 450 126 click --repeat 5 --delay 10 1; sleep .5; shot l9; check "five quick clicks on close in the list"
resize 1000 660; resize 420 600; key ctrl+t; click 175 595; resize 1000 660; shot l10; check "list of tabs, then the wide layout"
xdotool mousemove 175 595 mousedown 1 sleep 1 mouseup 1; esc; resize 420 600; xdotool mousemove 175 595 mousedown 1 sleep 1 mouseup 1; sleep .5; shot l11; key Down Return; check "long press on tabs"
settings 3; shot l12; resize 1000 660; check "phone settings, then the wide layout"; esc; esc
for w in 599 601 639 641 600 640 598 700 300 1000; do xdotool windowsize $(main) $w 600; done; sleep 1; shot l13; check "many sizes quickly"
'
part settings '
fresh http://127.0.0.1:8000/long
for i in 1 2 3; do settings; key Escape; gone "Sparrow settings"; done; check "settings opened and closed"
settings; key shift+Escape; sleep 1; shot s1; xdotool search --name "Sparrow settings" windowactivate; sleep .5; key Escape; check "settings under the status window"; esc
settings; type dark; key Return; key Escape; key Escape; key Escape; check "search result, closed at once" 2
settings; type e; key BackSpace a b Return Down Down Return Escape Escape Escape; check "search and keys" 2
esc; click 172 38; win "Settings for this site"; click 172 38; sleep .5; click 172 38; sleep .5; shot s2; key ctrl+w; check "site window, clicked again"
esc; click 172 38; sleep 1; settings; shot s3; check "site window, then settings"; esc; esc
key ctrl+j; sleep 1; key ctrl+j; key ctrl+shift+o; sleep 1; key shift+Escape; sleep 1; settings; shot s4; key ctrl+q; sleep 1; check "all windows, quit"
fresh http://127.0.0.1:8000/long; key ctrl+shift+o; at Bookmarks 119 89; key Delete; sleep 1; key Return; sleep .6; key Delete; sleep .8; key Tab Return; sleep .5; key Delete; shot s5; check "bookmarks deleted"
at Bookmarks 40 370; at Bookmarks 213 370; at Bookmarks 293 370; at Bookmarks 383 370; check "bookmark buttons with nothing in the list"
esc; key ctrl+d; sleep .6; key ctrl+d; sleep .1; key ctrl+d; sleep .6; key ctrl+shift+o; sleep 1; shot s6; check "star editor and bookmark window"; esc
settings 11; shot s7; check "troubleshooting page"
'
part closing '
fresh http://127.0.0.1:8000/long
key ctrl+t; sleep .5; key ctrl+t; sleep .5; key ctrl+t; resize 420 600; click 175 595; sleep .6; shot c1
xdotool mousemove 450 126 click --repeat 2 --delay 30 1; sleep .6; shot c2; check "two quick clicks on close in the list"
xdotool mousemove 450 126 click --repeat 5 --delay 10 1; sleep .6; shot c3; check "five quick clicks on close in the list"
'
part data '
fresh http://127.0.0.1:8000/long
cleardata() { settings 5; at "Sparrow settings" 68 26; type "clear browsing"; sleep .8; key Return; sleep 1; key Return; sleep 1; shot $1; }
page slow; click 172 38; win "Settings for this site"; at "Settings for this site" 20 128; sleep .8; shot d1; cleardata d2; key Tab Return; sleep 1.5; shot d3; check "data cleared with the site window open" 2; esc; esc
key ctrl+shift+p; sleep .8; page auth; cleardata d4; key Tab Return; check "data cleared while a private tab signs in" 2; esc; esc
page "slow"; key ctrl+j; sleep .6; cleardata d5; key Return; key Tab Return; check "data cleared with downloads open" 2; esc; esc
xdotool key ctrl+l; sleep .2; type "https://127.0.0.1:8001/long"; key Return; sleep 1.5; shot d6; key ctrl+w; check "certificate warning closed" 1
tab long; for i in 1 2 3 4 5 6 7 8 9; do tab "click?alert($i)" .8; done; click 500 400; sleep .5; key ctrl+1; sleep 1; for i in 2 3 4 5; do key ctrl+$i; sleep .7; done; shot d7; check "tabs put to sleep with a question open" 2
'
