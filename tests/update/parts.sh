# the parts of window.sh, one function each, run by inside.sh in a cage of its own
UPDATE="64 82"; NEW="183 82"; LATER="279 82"; SKIP="350 82"             # the buttons, in a window of 1000x680
bar() { shot $PART-bar; python3 -I - "$PIC/$PART-bar.png" <<'P'
import sys, struct, zlib
b = open(sys.argv[1], "rb").read(); w = struct.unpack(">I", b[16:20])[0]; n = struct.unpack(">I", b[33:37])[0]; d = zlib.decompress(b[41:41 + n])
r, g, b = d[60 * (w * 3 + 1) + 1 + 900 * 3:][:3]
print("bar" if r > b + 12 else "no bar")
P
}
set_state() { sed -i "/^$1=/d; s/^\[setup\]/[setup]\n$1=$2/" "$HOME/.local/share/sparrow/setup.ini"; }
running() { pgrep -x sparrow-bin | tail -1; }
# a restart keeps the process number, so ask which program file it runs: the replaced one is "(deleted)"
program() { local p; for p in $(pgrep -x sparrow-bin); do readlink /proc/$p/exe; done | sort -u | tr '\n' ' '; }
wait_text() { for i in $(seq ${3:-40}); do $1 2>/dev/null | grep -q "$2" && return; sleep 1; done; echo "waited in vain for $2"; }

# starts and waits until GitHub has been asked and the bar is there
found() { local n=$(asked); start "" 2; for i in $(seq 60); do [ $(asked) -gt $n ] && break; sleep 1; done; sleep 3; }

part_remind() {
    found; echo "after asking ($(asked) times): $(bar)"; at $LATER; echo "Later: $(bar)"; stop
    start "" 14; echo "next start: $(bar), asked $(asked) times"; stop
    set_state version-later 1000; start "" 7; echo "when the three days are over: $(bar), asked $(asked) times"; at $SKIP; echo "Skip: $(bar)"; stop
    start "" 7; echo "next start: $(bar)"; stop
    set_state version-skip 9.8.6; start "" 7; echo "another one was skipped: $(bar)"; at $NEW 3; shot remind-new; stop
}
part_off() {
    sed -i 's/^\[browser\]/[browser]\nupdate-reminder=false/' "$HOME/.config/sparrow/config.ini"; start "" 18; echo "switched off: $(bar), asked $(asked) times"; stop
    mkdir -p "$HOME/.local/share/sparrow"; printf '[setup]\nversion-newest=9.8.7\n' > "$HOME/.local/share/sparrow/setup.ini"; start "" 7; echo "and known already: $(bar)"; stop
}
part_strange() {        # answers that are none, and a wrong clock
    mkdir -p "$HOME/.local/share/sparrow"
    for v in '9.8.7;touch /tmp/evil' '<b>9.9</b>' 0.1.6 0.1.5 0.1 99999999999.1 ''; do printf '[setup]\nversion-newest=%s\n' "$v" > "$HOME/.local/share/sparrow/setup.ini"
        SPARROW_UPDATE_SITE=http://127.0.0.1:9 start "" 5; echo "\"$v\": $(bar)"; stop; done
    t=$(($(date +%s) + 90000000)); printf "[setup]\nversion-checked=$t\nversion-tried=$t\nversion-later=$t\n" > "$HOME/.local/share/sparrow/setup.ini"; start "" 18; echo "times from a wrong clock: $(bar)"; stop
}
part_update() {
    found; pkexec_is 'exit 126'; at $UPDATE 6; echo "password window closed: $(bar), installed: $(installed)"; shot update-dismissed
    pkexec_is 'shift; sleep 3; exec "$@"'; at $UPDATE 1.5; shot update-busy; wait_text installed 9.8.7; sleep 2; shot update-done; echo "installed: $(installed) | asked pkexec for: $(tail -1 "$D/pkexec.log" | sed "s#$D#D#g; s/[0-9a-f]\{64\}/SHA/")"
    echo "left in the user's folder: $(ls "$HOME/.cache/sparrow/update" 2>/dev/null | wc -l)"; echo "before the restart: $(program)"; at 80 82 9; echo "after it: $(program)| $(bar)"
    sleep 25; xdotool key ctrl+l; sleep 0.5; xdotool type sparrow:about; xdotool key Return; sleep 3; shot update-about; kill $(running)
}
part_terminal() {       # no pkexec, as on many small systems
    rm "$D/bin/pkexec"; ln -s /bin/false "$D/bin/pkexec"; printf '#!/bin/sh\nshift; echo "$*" >> %s/terminal.log; exec "$@" > %s/terminal.out 2>&1 < /dev/null\n' "$D" "$D" > "$D/bin/x-terminal-emulator"; chmod +x "$D/bin/x-terminal-emulator"
    found; at $UPDATE 1; wait_text installed 9.8.7 60; sleep 2; shot terminal-done; echo "installed: $(installed) | last words: $(grep . "$D/terminal.out" | tail -2 | tr '\n' ' ')"; stop
}
part_returns() {        # a terminal program that hands the work on and ends at once; then no way to install at all
    rm "$D/bin/pkexec"; ln -s /bin/false "$D/bin/pkexec"; printf '#!/bin/sh\nshift; (sleep 9; "$@" < /dev/null) > %s/terminal.out 2>&1 &\n' "$D" > "$D/bin/x-terminal-emulator"; chmod +x "$D/bin/x-terminal-emulator"
    found; at $UPDATE 6; shot returns-1; at $UPDATE 1; shot returns-2; echo "asked too early: $(bar), installed: $(installed)"; wait_text installed 9.8.7; stop
}
part_nothing() {
    mkdir "$D/few"; for p in python3 sh; do ln -s /usr/bin/$p "$D/few/"; done
    start "" 1; stop; PATH=$D/few /usr/local/bin/sparrow-bin http://127.0.0.1:8771/page >> "$D/app.log" 2>&1 & PID=$!; sleep 20; at $UPDATE 5; shot nothing; echo "$(bar), installed: $(installed)"; stop
}
part_settings() {
    sed -i 's/^\[browser\]/[browser]\nupdate-reminder=false/' "$HOME/.config/sparrow/config.ini"; start "" 3
    at 982 17; xdotool key Up; xdotool key Up; xdotool key Return; sleep 2; shot settings-1; id=$(xdotool search --name "Sparrow settings" | tail -1); eval $(xdotool getwindowgeometry --shell $id)
    xdotool mousemove $((X + WIDTH / 2 + 80)) $((Y + HEIGHT / 2)); for i in $(seq 25); do xdotool click 5; done; sleep 1; shot settings-2; echo "asked so far: $(asked)"
    at $((X + 295)) $((Y + 428)) 3; shot settings-3; echo "after Check now: asked $(asked), $(state version-newest)"
    echo limit > "$D/kind"; at $((X + 295)) $((Y + 446)) 3; shot settings-4; stop
}
part_failures() {
    found; for k in damaged gone outside no-checksum limit; do echo $k > "$D/kind"; at $UPDATE 4; shot failures-$k; echo "$k: $(bar), installed: $(installed), pkexec: $(cat "$D/pkexec.log" 2>/dev/null | wc -l)"; done
    echo good > "$D/kind"; stop
}
part_places() {
    mkdir -p "$HOME/.local/share/sparrow"; printf '[setup]\nversion-newest=9.8.7\n' > "$HOME/.local/share/sparrow/setup.ini"
    BIN=$PROJ/sparrow start "" 7; shot places-build; echo "run from its folder: $(bar)"; stop
    BIN=/usr/bin/yes start "" 7; shot places-package; echo "from a package: $(bar)"; stop
    chmod 666 /usr/local/share/sparrow/update-sparrow.py; start "" 7; shot places-writable; echo "a helper that others can change: $(bar)"; stop
}
part_phone() { found; shot phone-1; at 64 115 1; wait_text installed 9.8.7; sleep 2; shot phone-2; stop; }
