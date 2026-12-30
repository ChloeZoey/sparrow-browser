#!/bin/bash
# Random input to Sparrow's own windows, with the memory checks on; repeatable by seed (the timing of
# the browser itself is not). tests/torture/monkey.sh [SECONDS] SEED...   JOBS=2 cages at a time
# TRAP=1: the first critical line ends the browser with a trace of where it came from.
# Pictures (end.png, hang.png), the log and every action are in ~/.cache/sparrow-torture/runs/monkey-SEED/.
. "$(dirname "$0")/cage.sh"
SECONDS_EACH=60; [ "$1" ] && [ "$1" -gt 9 ] 2>/dev/null && { SECONDS_EACH=$1; shift; }
export BIN="${BIN:-$TT/asan/sparrow-asan}"
[ "$TRAP" ] && { CAGE_ENV="G_DEBUG=fatal-criticals"; TRAP_ASAN=:handle_sigtrap=1; }
one() {     # freed memory is overwritten, so that a use of it inside GTK shows too
    ASAN_MORE="max_free_fill_size=65536:handle_abort=1:quarantine_size_mb=64$TRAP_ASAN" cage ${SIZE:-1000 700} monkey-$1 '
gcc -O1 $T/monkey-x.c -o /tmp/monkey-x $(pkg-config --cflags --libs x11) || exit 1
mkdir -p ~/.local/share/sparrow; printf "http://127.0.0.1:8000/long\tLong\tWork\t1\nhttp://127.0.0.1:8000/form\tForm\t\t0\n" > ~/.local/share/sparrow/bookmarks
SPARROW=$$; python3 -I $T/monkey.py run '"$1 $SECONDS_EACH"'
LINES_SHOWN=14 verdict | sed "s/^browser: [^|]*| //"' 2>&1 | sed "s/^/[$1] /"
}
for s in "$@"; do
    while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-2}" ]; do wait -n; done
    one "$s" &
done; wait
