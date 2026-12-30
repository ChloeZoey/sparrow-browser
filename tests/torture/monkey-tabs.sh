#!/bin/bash
# Tabs and popups that go away while something of theirs is open: a question, a menu, the site window, a
# download, a print. Each step is followed by a look at the checks (tests/torture/monkey-tabs.sh [NAME]).
. "$(dirname "$0")/monkey-aim.sh"
PRE='
SEEN=0
check() {   # what came up since the last look, and whether the window still answers
    sleep ${2:-.6}; local a=$(idle 9000) now=$(cat $P/asan* $P/ubsan* $P/log 2>/dev/null | grep -c "ERROR: Addr\|runtime error\|CRITICAL\|page process stopped")
    alive || { wait $SPARROW; a="ended with code $?"; }
    echo "$1: $a, $((now - SEEN)) new reports"; SEEN=$now; alive || { fresh http://127.0.0.1:8000/long; }; }
page() { key ctrl+l; sleep .2; type "http://127.0.0.1:8000/$1"; key Return; sleep ${2:-1.2}; idle >/dev/null; }
tab() { key ctrl+t; sleep .5; page "$@"; }
# a popup opened by a click (they need one): what it does is a script in its address
popup() { page "click?open(\"/run?$1\")"; click 500 400; sleep ${2:-1.2}; idle >/dev/null; }
esc() { for i in 1 2 3; do key Escape; sleep .2; done; }
'
run() { [ "$ONLY" ] && [ "$ONLY" != "$1" ] || aim tabs-$1 "$PRE$2"; }
ONLY=$1
run a '
fresh http://127.0.0.1:8000/long
tab "run?alert(1)"; shot alert; key ctrl+w; check "closed with an alert open" 4
tab "run?prompt(1)"; click 260 70 2; check "middle click with a prompt open" 4
tab "run?setInterval(()=>alert(1),10)"; sleep 1; key ctrl+w; check "closed with alerts without end" 4
tab auth; shot auth; key ctrl+w; check "closed while signing in" 1
tab never; key ctrl+w; check "closed while waiting for the server"
tab slow; key ctrl+w; check "closed while loading"
key ctrl+t; sleep .5; popup "setTimeout(()=>close(),3000)"; click 430 70 3; sleep .5; shot tabmenu; sleep 3; key Down Down Return; check "tab menu of a popup that closed: reload"
esc; popup "setTimeout(()=>close(),3000)"; click 430 70 3; sleep 3.5; key Up Up Up Up Return; check "tab menu of a popup that closed: close"
esc; popup "setTimeout(()=>close(),2500)"; click 500 400 3; sleep .5; shot pagemenu; sleep 2.5; key Down Return; check "page menu of a popup that closed"
esc; popup "setTimeout(()=>close(),3500)"; click 172 38; sleep .7; shot site; sleep 3.5; win "Settings for this site"; at "Settings for this site" 200 200; key Tab space Tab space; key Escape; check "site window of a popup that closed"
esc; popup "setTimeout(()=>close(),2500);location=\"/small.bin\""; shot question; sleep 2; key Return; check "download question of a popup that closed" 2
esc; popup "setTimeout(()=>close(),2500);print()"; shot print; sleep 2; key Escape; check "print dialog of a popup that closed" 2
'
run b '
fresh http://127.0.0.1:8000/long
popup "setTimeout(()=>close(),3000)"; key shift+Escape; win "How Sparrow"; sleep 3; at "How Sparrow" 300 330; at "How Sparrow" 300 400; key Tab Return; check "status window, popup closed"
at "How Sparrow" 300 300; key Tab Tab Return Return; check "status window, buttons"; key Escape
popup "setTimeout(()=>close(),3000)"; key ctrl+f; type spar; sleep 3; key Return F3; check "find bar, popup closed"; esc
popup "setTimeout(()=>close(),3000)"; key ctrl+d; sleep 3; type name; key Return; check "star editor, popup closed"; esc
page popup; page files; click 60 126; sleep 1; shot chooser; key Escape; check "file chooser"
popup "document.write(\"<input id=f type=file>\");onclick=()=>f.click();setTimeout(()=>close(),4000)"; click 300 300; sleep 5; shot chooser2; key Return; check "file chooser of a popup that closed"; esc; esc
page "click?open(\"/form\")"; click 500 400; sleep 1; key ctrl+w; check "popup closed by hand"
page "click?w=open(\"/form\");setInterval(()=>{w.location=\"/run?alert(9)\"},400)"; click 500 400; sleep 1; key ctrl+w; check "popup closed while its opener sends it elsewhere" 2
for i in $(seq 8); do key ctrl+t; done; for i in $(seq 9); do key ctrl+w; done; check "many opened and closed"
for i in $(seq 12); do key ctrl+shift+t; done; check "many reopened" 2
for i in $(seq 12); do key ctrl+w; done; check "all closed" 2
'
run c '
fresh http://127.0.0.1:8000/long
key ctrl+shift+p; sleep 1; page down; click 125 126; sleep 1; shot q; key ctrl+w; sleep .3; key Return; check "private tab, question answered" 1
key Escape; win ".* - Sparrow.*private"; key Escape; sleep .5; key ctrl+w; check "last private tab closed during its download" 5; key ctrl+j; sleep 1; shot after; key Escape
key ctrl+shift+p; sleep 1; page auth; key ctrl+w; key ctrl+shift+p; sleep .3; key ctrl+w; check "private tabs opened and closed at once" 2
key ctrl+shift+p; sleep 1; page "run?alert(1)"; key ctrl+w; check "last private tab closed with an alert" 5
settings 11; shot trouble; at "Sparrow settings" 300 300; check "settings"; esc
page unload; click 60 110; type hello; key ctrl+q; sleep 1; shot leave; key ctrl+w; key Escape; check "asked before quitting" 2
key ctrl+w; sleep 1; key Escape; check "asked before closing" 2
page post; page "run?document.body.innerHTML=\"<form%20method=post%20action=/post><button%20id=b>x\";b.click()"; sleep 1; key F5; sleep 1; shot resend; key Tab Return; check "sent again" 2
'
run d '
fresh http://127.0.0.1:8000/long
key ctrl+shift+p; sleep 1; page down; click 125 126; at "$" 400 165; win Downloads; shot p1; key Escape; sleep .5; key ctrl+w; sleep 1; shot p2; key ctrl+j; sleep 1; shot p3; check "last private tab closed during its download" 5; key Escape
key ctrl+shift+p; sleep 1; page down; click 125 126; win "$"; key ctrl+w; sleep .5; shot p4; at "$" 400 165; sleep 1; shot p5; check "private tab closed, then its question answered" 3; key ctrl+j; sleep .5; key Escape
for ask in "" "click 125 126; sleep 1; shot p8"; do
    fresh http://127.0.0.1:8000/down
    click 125 126; at "$" 400 165; sleep 1.5; key Escape; eval "$ask"; key ctrl+q; sleep 1; shot p6; at "$" 420 60; sleep 1; shot p7
    idle; [ "$ask" ] && ending "download going on in the background" || { for i in $(seq 60); do alive || break; sleep .5; done; alive && echo "background: never ended" || { wait $SPARROW; echo "background: ended with $?"; }; ls ~/Downloads; }
done
'
