#!/bin/bash
# Long use: does Sparrow grow, slow down or wear out?
#   tests/torture/endure.sh NAME 'scenario rounds step' ['scenario rounds step' ...]
# One cage; the scenarios (functions s_NAME in endure-drive.py) run one after the other, each with a
# fresh profile and a fresh Sparrow, and print a table and the slope of the second half per round.
# Without arguments: the usual set, two cages at a time (about an hour).
# Results: ~/.cache/sparrow-torture/runs/endure-NAME/SCENARIO.out, .json, log-SCENARIO, end-SCENARIO.png.
# To see what a round leaves allocated and who asked for it: CAGE_ENV="ENDURE_TRACE=$HOME/.cache/sparrow-torture/runs/endure-NAME"
# endure.sh NAME 'tab 60 20', then endure-trace-sum.py .../trace-tab 40 (rounds after the first step).
# BIN=, LEAKS=1, CAGE_ENV= as in cage.sh; EXTRA="key=value,key=value" adds lines to config.ini.
. "$(dirname "$0")/cage.sh"
C=$TT/endure-control; [ "$C" -nt "$T/endure-control.c" ] && [ "$TT/endure-trace.so" -nt "$T/endure-trace.c" ] ||
    (. "$DEV/env.sh"; gcc -w -O1 -shared -fPIC "$T/endure-trace.c" -o "$TT/endure-trace.so" -ldl -lpthread; gcc -w -O1 "$T/endure-control.c" -o "$C" $(pkg-config --cflags --libs webkit2gtk-4.1))
chain() {
    local name=$1 c='rm -f $P/chain-ended' s; shift
    for s in "$@"; do
        c+='; rm -rf ~/.config/sparrow ~/.local/share/sparrow ~/.cache/sparrow ~/Downloads; mkdir -p ~/.config/sparrow ~/.local/share/sparrow ~/.cache ~/Downloads; . $T/inside.sh'
        c+="; EXTRA='$EXTRA' FLAGS='${FLAGS:-msp,mspudfr}' python3 -I \$T/endure-drive.py $s > \$P/${s%% *}.out 2>&1"
    done
    cage 1100 750 "endure-$name" "$c; touch \$P/chain-ended"
}
if [ $# -gt 0 ]; then chain "$@"; cat "$TT/runs/endure-$1"/*.out; exit; fi
chain a 'typing 6 1' 'changes 20 1' 'tab 300 30' 'private 150 15' 'tabhome 150 15' 'blank 100 10' 'popup 90 9' 'middle 100 10' 'reopen 100 10' 'sleep 200 20' 'manytabs 300 10' 'idle 60 1' 'behind 10 1' 'save 150 15' 'cancel 40 8' 'refuse 60 10' 'socks 4000 1' &
chain b 'nothing 200 20' 'links 500 50' 'address 500 50' 'backfwd 500 50' 'reload 500 50' 'hash 300 30' 'fail 200 20' 'light 150 15' 'zoom 200 20' 'settings 100 10' 'settingspages 50 5' 'perf 120 12' 'bookmarks 100 10' 'downloads 100 10' 'site 100 10' 'menu 100 10' 'find 150 15' 'about 80 8' 'star 300 30' 'sitetoggle 200 20' 'clear 30 5' 'auto 30 3' 'repl 30 3' 'poll 60 6' 'selfreload 200 20' 'app 120 12' &
wait; cat "$TT"/runs/endure-[ab]/*.out
