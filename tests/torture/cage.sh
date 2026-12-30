# Sourced by the torture tests. cage WIDTH HEIGHT NAME 'commands': a virtual screen on which nothing
# can do harm. The home folder is empty and in memory, the system is read-only, there is no network,
# no message bus, no video player, terminal or way to become root, and memory is capped (MEM).
# Only $P can be written to for good; what is left there after a run is the result.
# At most SLOTS cages run at once on this computer; others wait for their turn.
# Inside there are: launch [address...] (starts $BIN and waits for its window), title, alive, browser
# (its process number), key/type/click (to the window in front), shot NAME (a picture in $P), mem
# (memory of all of Sparrow's processes, PSS in MB), quit (as the system would end it), verdict
# (crashes, memory errors, GTK's critical lines). SEED=0 starts without the prepared block lists.
T=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); PROJ=$(cd "$T/../.." && pwd)
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; TT="${SPARROW_TORTURE:-$HOME/.cache/sparrow-torture}"
mkdir -p "$TT/runs"
if [ ! -d "$TT/bin" ]; then
    mkdir -p "$TT/bin"; ln -s /usr/bin/* "$TT/bin/"
    (cd "$TT/bin" && rm -f mpv pkexec sudo su doas run0 systemd-run systemctl xdg-open gio gio-querymodules \
        x-terminal-emulator xterm uxterm *-terminal *-terminal.wrapper sensible-* apt* dpkg* firefox* exo-open)
fi
cage() {
    local w=$1 h=$2 n=$3 p; shift 3; p=$TT/runs/$n; rm -rf "$p"; mkdir -p "$p"
    local fd slot; while :; do
        for slot in $(seq "${SLOTS:-5}"); do exec {fd}>"$TT/slot$slot"; flock -n $fd && break 2; exec {fd}>&-; done; sleep 1
    done
    systemd-run --user --scope -q -p MemoryMax="${MEM:-1500M}" -p MemorySwapMax=0 -p TasksMax="${TASKS:-900}" \
    bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp --tmpfs /run --tmpfs /var/tmp --tmpfs "$HOME" \
        --ro-bind "$DEV" "$DEV" --ro-bind "$TT" "$TT" --ro-bind "$PROJ" "$PROJ" ${CAGE_BIND[@]:+"${CAGE_BIND[@]}"} --bind "$p" "$p" \
        --unshare-net --unshare-pid --unshare-ipc --die-with-parent --new-session \
        env -i HOME="$HOME" PATH="$TT/bin" LANG="${LANG:-C.UTF-8}" P="$p" T="$T" TT="$TT" PROJ="$PROJ" DEV="$DEV" \
            XDG_RUNTIME_DIR=/run/user-private SPARROW_FILTERS="${FILTERS:-$PROJ/filters}" SPARROW_NO_SANDBOX=1 \
            SPARROW_NEW_INSTANCE=1 SPARROW_SKIP_SETUP="${SKIP_SETUP-1}" SPARROW_NO_TEST_OFFER=1 SEED="${SEED-1}" BIN="${BIN:-$PROJ/sparrow}" \
            ASAN_OPTIONS="log_path=$p/asan:halt_on_error=0:detect_leaks=${LEAKS:-0}:detect_stack_use_after_return=1:allocator_may_return_null=1${ASAN_MORE:+:$ASAN_MORE}" \
            UBSAN_OPTIONS="print_stacktrace=1:log_path=$p/ubsan" ${CAGE_ENV:+$CAGE_ENV} \
        bash -c 'mkdir -m700 -p $XDG_RUNTIME_DIR ~/.config/sparrow ~/.local/share/sparrow ~/.cache ~/Downloads; . $DEV/env.sh; export PATH=$(printf %s "$PATH" | sed "s#:/usr/bin##g;s#:/bin##g")
Xvfb -displayfd 9 -screen 0 '"${w}x${h}"'x24 -nolisten tcp 9>/tmp/display >/dev/null 2>&1 & for i in $(seq 60); do [ -s /tmp/display ] && break; sleep 0.2; done; export DISPLAY=:$(tr -d "\n" < /tmp/display)
shot() { python3 -I $PROJ/tests/regression/shot.py $P/$1.png; }
[ -x $TT/openbox/usr/bin/openbox ] && { LD_LIBRARY_PATH=$TT/openbox/usr/lib/x86_64-linux-gnu:$LD_LIBRARY_PATH XDG_DATA_DIRS=$TT/openbox/usr/share:/usr/share $TT/openbox/usr/bin/openbox --config-file $TT/openbox/etc/xdg/openbox/rc.xml >/tmp/wm.log 2>&1 & sleep 1; }
. $T/inside.sh
'"$*" {fd}>&-
    local e=$?; exec {fd}>&-; return $e
}
