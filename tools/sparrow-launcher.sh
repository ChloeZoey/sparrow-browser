#!/bin/sh
# Starts Sparrow. The program cannot even load without its libraries, so they are looked
# for here first (with shell built-ins only, to cost nothing), and offered for install.
# For tests: SPARROW_BIN, SPARROW_LIBDIRS, SPARROW_OS_RELEASE.
BIN=${SPARROW_BIN:-@BIN@}
DIRS=${SPARROW_LIBDIRS:-"/usr/lib64 /usr/lib/*-linux-* /usr/lib /usr/local/lib"}

have_lib() {
    for d in $DIRS; do [ -e "$d/$1" ] && return 0; done
    return 1
}
missing_libs() {
    MISSING=
    have_lib libwebkit2gtk-4.1.so.0 || MISSING="$MISSING webkit"
    have_lib libgtk-3.so.0          || MISSING="$MISSING gtk"
    have_lib libsoup-3.0.so.0       || MISSING="$MISSING soup"
}

missing_libs
[ -z "$MISSING" ] && exec "$BIN" "$@"
# Not where expected. The system may keep them elsewhere: ask the loader before complaining.
if [ -z "$SPARROW_LIBDIRS" ] && command -v ldd >/dev/null 2>&1; then
    out=$(ldd "$BIN" 2>/dev/null) || out=           # musl's says so only by failing
    case $out in *"not found"*|"") ;; *) exec "$BIN" "$@" ;; esac
fi

ID=; ID_LIKE=
[ -r "${SPARROW_OS_RELEASE:-/etc/os-release}" ] && . "${SPARROW_OS_RELEASE:-/etc/os-release}"
case " $ID $ID_LIKE " in
    *" fedora "*) family=fedora ;;
    *" alpine "*|*" postmarketos "*) family=alpine ;;
    *" debian "*|*" ubuntu "*) family=debian ;;
    *) family=; [ -e /etc/debian_version ] && family=debian ;;
esac
PKGS=
for m in $MISSING; do
    case $family:$m in
        fedora:webkit) PKGS="$PKGS webkit2gtk4.1" ;;
        fedora:gtk)    PKGS="$PKGS gtk3" ;;
        fedora:soup)   PKGS="$PKGS libsoup3" ;;
        alpine:webkit) PKGS="$PKGS webkit2gtk-4.1" ;;
        alpine:gtk)    PKGS="$PKGS gtk+3.0" ;;
        alpine:soup)   PKGS="$PKGS libsoup3" ;;
        # it needs the other two, whose own names differ between Debian versions
        *)             PKGS=" libwebkit2gtk-4.1-0" ;;
    esac
done
PKGS=${PKGS# }
case $family in
    fedora) ROOT="dnf install -y $PKGS"; ASK="dnf install $PKGS" ;;
    alpine) ROOT="apk add $PKGS"; ASK="apk add $PKGS" ;;
    debian) ROOT="export DEBIAN_FRONTEND=noninteractive; apt-get update; apt-get -o DPkg::Lock::Timeout=300 install -y $PKGS"
            ASK="apt-get update; apt-get install $PKGS" ;;
    *)      ROOT=; ASK= ;;
esac
SAY="Sparrow cannot start: libraries are missing from this system: $PKGS"
echo "$SAY" >&2
[ -n "$ROOT" ] || { echo "Install them with your package manager." >&2; exit 1; }

graphical() { [ -n "$DISPLAY$WAYLAND_DISPLAY" ]; }
# yes or no, with whatever dialog program this system has (GTK itself may be missing)
confirm() {
    q="$SAY

Install them now? You will be asked for your password."
    if graphical; then
        if command -v zenity >/dev/null 2>&1; then zenity --question --text="$q" 2>/dev/null; r=$?
            [ $r -le 1 ] && return $r; fi
        if command -v kdialog >/dev/null 2>&1; then kdialog --yesno "$q" 2>/dev/null; r=$?
            [ $r -le 1 ] && return $r; fi
        if command -v xmessage >/dev/null 2>&1; then xmessage -center -buttons "Install:0,Cancel:1" "$q"; r=$?
            return $r; fi
    fi
    if [ -t 0 ]; then
        printf 'Install them now? [y/N] '; read answer; case $answer in y*|Y*) return 0 ;; esac
        return 1
    fi
    return 2        # no way to ask: show the command in a terminal instead
}

# the password is typed in a terminal where the command can be read first
in_terminal() {
    if command -v sudo >/dev/null 2>&1; then run="sudo sh -c '$ASK'"
    elif command -v doas >/dev/null 2>&1; then run="doas sh -c '$ASK'"     # postmarketOS, Alpine
    else run="su -l -c '$ASK'"; fi          # -l: with the user's PATH, dpkg refuses to install
    script="echo '$SAY'; echo; echo 'Running: $ASK'; echo; $run; echo; echo 'Press Enter to close.'; read x"
    if [ -t 0 ]; then sh -c "$run"; return; fi
    for t in "x-terminal-emulator -e" "gnome-terminal --wait --" "ptyxis --" "konsole -e" \
             "xfce4-terminal --disable-server -x" "mate-terminal --disable-factory -x" \
             "qterminal -e" "lxterminal -e" "kgx --" "foot --" "xterm -e"; do
        command -v "${t%% *}" >/dev/null 2>&1 && { $t sh -c "$script"; return; }
    done
    return 1
}

confirm; answer=$?
[ $answer = 1 ] && exit 1
done_=1
if [ $answer = 0 ] && graphical && command -v pkexec >/dev/null 2>&1; then
    pkexec --disable-internal-agent sh -c "$ROOT"; r=$?
    [ $r = 126 ] && exit 1          # the password dialog was dismissed
    [ $r = 0 ] && done_=0
fi
[ $done_ = 0 ] || in_terminal || { echo "Run as root: $ASK" >&2; exit 1; }

missing_libs
[ -z "$MISSING" ] && exec "$BIN" "$@"
echo "Still missing:$MISSING. Run as root: $ASK" >&2
exit 1
