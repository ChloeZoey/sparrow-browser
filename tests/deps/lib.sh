# Shared by the dependency tests: a pretend system (SPARROW_SYSROOT), a pretend pkexec and
# terminal that only record what they were asked, and a virtual screen. Nothing here can
# install anything or ask for a password.
T=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd); PROJ=$(dirname "$T")
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
RUNS="$HOME/.cache/sparrow-test-runs"; mkdir -p "$RUNS"; rm -rf "$RUNS"/deps.*
W=$(mktemp -d "$RUNS/deps.XXXXXX"); mkdir -p "$W/bin"
n=110; while [ -e /tmp/.X11-unix/X$n ]; do n=$((n+1)); done
Xvfb :$n -screen 0 1100x750x24 > "$W/xvfb.log" 2>&1 & XV=$!
export DISPLAY=:$n
trap 'kill $XV ${PID:-} 2>/dev/null; sleep 1; rm -rf "$W"/prof-*' EXIT
pause() { python3 -c "import time;time.sleep($1)"; }
pause 1
shot() { python3 -I "$T/regression/shot.py" "$W/$1.png"; }

# fake_system debian|fedora|alpine [parts to leave out: certs tls python mpv gst sudo]
# (alpine is postmarketOS: doas, and sudo only if not left out)
fake_system() {
    SYS=$W/sys; rm -rf "$SYS"; mkdir -p "$SYS/etc" "$SYS/usr/bin"
    local fam=$1; shift; local without=" $* " lib=usr/lib/x86_64-linux-gnu
    if [ $fam = fedora ]; then lib=usr/lib64; printf 'ID=fedora\n' > "$SYS/etc/os-release"; touch "$SYS/usr/bin/dnf"
    elif [ $fam = alpine ]; then lib=usr/lib; printf 'ID=postmarketos\nID_LIKE="alpine"\n' > "$SYS/etc/os-release"
        mkdir -p "$SYS/sbin"; touch "$SYS/sbin/apk" "$SYS/usr/bin/doas"      # apk is in /sbin there
    else printf 'ID=antix\nID_LIKE="debian"\n' > "$SYS/etc/os-release"; touch "$SYS/usr/bin/apt-get"; fi
    mkdir -p "$SYS/$lib/gio/modules" "$SYS/$lib/gstreamer-1.0" "$SYS/etc/ssl/certs" "$SYS/usr/share/icons/Adwaita"
    touch "$SYS/usr/share/icons/Adwaita/index.theme"
    case $without in *" certs "*) ;; *) touch "$SYS/etc/ssl/certs/ca-certificates.crt" ;; esac
    case $without in *" tls "*) ;; *) touch "$SYS/$lib/gio/modules/libgiognutls.so" ;; esac
    case $without in *" gst "*) ;; *) touch "$SYS/$lib/gstreamer-1.0/libgstplayback.so" "$SYS/$lib/gstreamer-1.0/libgstautodetect.so" ;; esac
    case $without in *" python "*) ;; *) touch "$SYS/usr/bin/python3" ;; esac
    case $without in *" mpv "*) ;; *) touch "$SYS/usr/bin/mpv" ;; esac
    case $without in *" sudo "*) ;; *) touch "$SYS/usr/bin/sudo" ;; esac
}
# fake_pkexec EXITCODE [files it "installs"]
fake_pkexec() {
    local code=$1; shift
    { echo '#!/bin/sh'; echo "printf '[%s]' \"\$@\" >> $W/pkexec.log; echo >> $W/pkexec.log"; echo 'sleep 3'
      for f in "$@"; do echo "touch '$SYS/$f'"; done; echo "exit $code"; } > "$W/bin/pkexec"
    chmod +x "$W/bin/pkexec"; : > "$W/pkexec.log"
    printf '#!/bin/sh\nprintf "[%%s]" "$@" >> %s/terminal.log\necho >> %s/terminal.log\n' "$W" "$W" > "$W/bin/x-terminal-emulator"
    chmod +x "$W/bin/x-terminal-emulator"; : > "$W/terminal.log"
}
profile() { P=$W/prof-$1; mkdir -p $P/config/sparrow $P/data/sparrow $P/cache
    printf '[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n' > $P/config/sparrow/config.ini; }
start() { env PATH="$W/bin:$PATH" XDG_CONFIG_HOME=$P/config XDG_DATA_HOME=$P/data XDG_CACHE_HOME=$P/cache \
        SPARROW_SYSROOT="$SYS" SPARROW_DEPS_CHECK=1 SPARROW_SKIP_SETUP=1 SPARROW_NEW_INSTANCE=1 \
        "$PROJ/sparrow" about:blank >> $W/app.log 2>&1 & PID=$!; pause 6; }
stop() { kill $PID 2>/dev/null; wait $PID 2>/dev/null; PID=; }
click() { xdotool mousemove $1 $2 click 1; pause ${3:-1}; }
