#!/bin/bash
# Phone layout (a window under 600 px): Tab from the address puts the keyboard on the "+" button of the hidden
# tab bar: after it no key works (Tab, arrows, Page Down) until a click, Ctrl+L or the like.
. "$(dirname "$0")/monkey-aim.sh"
SIZE="${1:-560} 700" aim focus '
lost() { idle >/dev/null; sleep .3; local c=$(grep -c "WIDGET_REALIZED" $P/log); echo "$1: $((c - C)) keys sent to a widget that is not there"; C=$c; }; C=0
fresh http://127.0.0.1:8000/long; click 300 500; key Page_Down; sleep .5; shot f1; lost "Page Down on the page"
key ctrl+l; lost Ctrl+L; shot f2
for k in Tab Tab Tab Page_Down Down Return; do key $k; lost $k; done; shot f3; sleep .5; key a; lost a
click 300 500; key Page_Down; sleep .5; lost "after a click: Page Down"; shot f4
'
