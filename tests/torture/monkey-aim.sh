#!/bin/bash
# Sourced by the aimed tests (monkey-*.sh): aim NAME 'commands' runs them in a cage with the memory checks
# and the local pages of monkey.py on 127.0.0.1:8000. More helpers in there:
#   fresh [ADDRESS]   starts Sparrow with a new profile (two bookmarks)       idle   waits until the main loop answers
#   win NAME          waits until a window with that name is seen             gone NAME   until there is none
#   at NAME X Y [BUTTON]   clicks in that window                  settings [SIDEBAR ROW]   opens Settings
#   ending WHAT       ends Sparrow with SIGTERM and says how that went. Exit code 142: it was stuck in a
#                     question and killed after 8 s, so that nothing of a normal exit was done
. "$(dirname "${BASH_SOURCE[0]}")/cage.sh"
export BIN="${BIN:-$TT/asan/sparrow-asan}"
# AIM_COLLECT=FILE: only write the commands there, so that several tests can share one cage (monkey-all.sh)
aim() {
    [ "$AIM_COLLECT" ] && { printf 'echo "== %s"\n%s\n' "$1" "$2" >> "$AIM_COLLECT"; return; }
    ASAN_MORE="max_free_fill_size=65536:handle_abort=1${AIM_ASAN:+:$AIM_ASAN}" cage ${SIZE:-1000 700} "monkey-$1" '
gcc -O1 $T/monkey-x.c -o /tmp/monkey-x $(pkg-config --cflags --libs x11) || exit 1
python3 -I $T/monkey.py serve 8000 & for i in $(seq 50); do (exec 3<>/dev/tcp/127.0.0.1/8000) 2>/dev/null && break; sleep .1; done
idle() { echo "ping ${1:-9000}" | /tmp/monkey-x; }
wins() { echo list | /tmp/monkey-x | grep -v "^\.$"; }
win() { for i in $(seq 60); do W=$(wins | grep -E "^([-0-9]+ ){5}[wm] $1" | tail -1); [ "$W" ] && { idle >/dev/null; sleep .3; return 0; }; sleep .15; done; echo "no window: $1"; shot missing; return 1; }
gone() { for i in $(seq 40); do wins | grep -qE "^([-0-9]+ ){5}[wm] $1" || return 0; sleep .15; done; echo "still there: $1"; return 1; }
at() { win "$1" || return; set -- $2 $3 ${4:-1} $W; xdotool mousemove $(($5+$1)) $(($6+$2)) click $3; idle >/dev/null; sleep .4; }
top() { echo "in front: $(wins | tail -1)"; }
fresh() {
    [ "$SPARROW" ] && { kill -KILL $SPARROW; wait $SPARROW; } 2>/dev/null; sleep .3
    rm -rf ~/.config/sparrow/* ~/.local/share/sparrow ~/.cache/sparrow/WebKitCache; mkdir -p ~/.local/share/sparrow ~/.config/sparrow; cp -r $TT/seed/data/. ~/.local/share/sparrow/
    printf "[browser]\nlist-update=off\nrestore-session=false\nclear-cache-on-quit=true\n$CONFIG" > ~/.config/sparrow/config.ini
    printf "http://127.0.0.1:8000/long\tLong\tWork\t1\nhttp://127.0.0.1:8000/form\tForm\t\t0\n" > ~/.local/share/sparrow/bookmarks
    launch "${1:-http://127.0.0.1:8000/down}"; idle >/dev/null; }
settings() { click 983 38; sleep .5; key Up; key Up; key Return; win "Sparrow settings"; [ "$1" ] && at "Sparrow settings" 68 $((63 + 31 * ($1 - 1))); idle >/dev/null; }
ending() {
    local s=$(date +%s%N) e f=$(cat $P/asan* 2>/dev/null | grep -c "ERROR: Addr"); kill -TERM $SPARROW 2>/dev/null || echo "$1: was not running"
    wait $SPARROW 2>/dev/null; e=$?; f=$(( $(cat $P/asan* 2>/dev/null | grep -c "ERROR: Addr") - f))
    echo "$1: exit code $e after $((($(date +%s%N)-s)/1000000)) ms, page cache $([ -d ~/.cache/sparrow/WebKitCache ] && echo LEFT || echo emptied)$([ $f != 0 ] && echo ", $f memory errors")"; }
'"$2"'
LINES_SHOWN=20 verdict' 2>&1 | grep --line-buffered -v "XGetWindowProperty\|^bash: line.*Alarm clock\|Aborted"
}
