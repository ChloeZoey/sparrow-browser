# Helpers inside a cage (see cage.sh)
if [ "$SEED" = 1 ] && [ -d $TT/seed ]; then
    mkdir -p ~/.cache/sparrow; cp -r $TT/seed/cache/. ~/.cache/sparrow/; cp -r $TT/seed/data/. ~/.local/share/sparrow/
    printf '[browser]\nlist-update=off\nrestore-session=false\n' > ~/.config/sparrow/config.ini
fi
browser() { pgrep -x 'sparrow(-bin|-asan)?' | head -1; }
alive() { [ -n "$(browser)" ]; }
title() { xdotool search --onlyvisible --name 'Sparrow$' getwindowname 2>/dev/null | tail -1; }
launch() {
    "$BIN" "$@" >>$P/log 2>&1 & SPARROW=$!
    for i in $(seq 150); do [ -n "$(title)" ] && break; kill -0 $SPARROW 2>/dev/null || break; sleep 0.2; done; sleep 1
    xdotool search --onlyvisible --name 'Sparrow$' windowactivate 2>/dev/null; sleep 0.3
}
key() { xdotool key --clearmodifiers "$@"; }
type() { xdotool type --delay 8 -- "$*"; }
click() { xdotool mousemove $1 $2 click ${3:-1}; }
go() { key ctrl+l; sleep 0.3; type "$1"; key Return; }
mem() { cat $(printf '/proc/%s/smaps_rollup ' $(pgrep 'sparrow|WebKit')) 2>/dev/null | awk '/^Pss:/{s+=$2}END{printf "%d", s/1024}'; }
quit() { kill -TERM $SPARROW 2>/dev/null; for i in $(seq 50); do kill -0 $SPARROW 2>/dev/null || return 0; sleep 0.2; done; echo "did not end within 10 s"; kill -KILL $SPARROW; }
verdict() {
    local s=running; alive || { wait $SPARROW 2>/dev/null; s="ended with code $?"; }
    echo "browser: $s | memory errors: $(cat $P/asan* 2>/dev/null | grep -c 'ERROR: AddressSanitizer') | undefined behaviour: $(cat $P/ubsan* $P/log 2>/dev/null | grep -c 'runtime error') | critical lines: $(grep -c 'CRITICAL' $P/log) | page processes stopped: $(grep -c 'page process stopped' $P/log)"
    cat $P/asan* 2>/dev/null | grep -A12 'ERROR: AddressSanitizer' | grep -E 'ERROR|sparrow' | cut -c1-200 | awk '!seen[$0]++' | head -${LINES_SHOWN:-12}
    cat $P/ubsan* $P/log 2>/dev/null | grep -h 'runtime error\|CRITICAL' | sed 's/^(.*): \([A-Za-z]*-CRITICAL\)/\1/;s/[0-9:.]* *: / /' | sort | uniq -c | sort -rn | cut -c1-220 | head -${LINES_SHOWN:-12}
}
