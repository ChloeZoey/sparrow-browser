#!/bin/sh
# Installs Sparrow for testing, on Debian, antiX and relatives, Fedora, or Alpine and
# postmarketOS.
#   sh install.sh              install what is needed, then Sparrow (already compiled
#                              where that suits this computer, else compiled here)
#   sh install.sh --build      always compile here
#   sh install.sh uninstall    remove Sparrow again (your settings are kept)
set -e
CDPATH= cd -- "$(dirname -- "$0")"

as_root() {
    if [ "$(id -u)" = 0 ]; then "$@"
    elif command -v sudo >/dev/null 2>&1; then sudo "$@"
    elif command -v doas >/dev/null 2>&1; then doas "$@"
    else                # one string for su: quote each word, the folder may be "sparrow (1)".
        # -l gives root's own PATH: with the user's, Debian's dpkg refuses to install anything
        words=
        for w in "$@"; do words="$words '$(printf %s "$w" | sed "s/'/'\\\\''/g")'"; done
        su -l -c "$words"
    fi
}

if [ "$1" = uninstall ]; then
    as_root make -C "$PWD" uninstall
    echo "Sparrow is removed. Settings remain in ~/.config/sparrow and ~/.local/share/sparrow."
    exit 0
fi

ID=; ID_LIKE=
[ -r /etc/os-release ] && . /etc/os-release
case " $ID $ID_LIKE " in
    *" fedora "*) family=fedora ;;
    *" alpine "*|*" postmarketos "*) family=alpine ;;
    *" debian "*|*" ubuntu "*) family=debian ;;
    *) family=; [ -e /etc/debian_version ] && family=debian ;;
esac

# The compiled programs in this folder are for 64-bit PCs and, in arm64/, for 64-bit ARM such
# as Raspberry Pi OS (Debian 12 / antiX 23 or newer, and Fedora). --build compiles it here instead.
# A 64-bit kernel often runs a 32-bit system (32-bit Raspberry Pi OS does): both must be 64-bit.
compiled=
if [ "$1" != --build ] && [ "$(getconf LONG_BIT 2>/dev/null)" = 64 ]; then
    case $(uname -m) in
        x86_64) from=. ;;
        aarch64) from=arm64 ;;
        *) from= ;;
    esac
    [ "$from" ] && [ -f $from/sparrow ] && [ -f $from/ext/sparrow-images.so ] && compiled=yes
fi
# it is built for the usual C library (glibc); Alpine and postmarketOS use musl
ls /lib/ld-musl-* >/dev/null 2>&1 && compiled=

# packages: needed to run, needed only to compile, and extras Sparrow works without
case $family in
    debian)
        install="apt-get -o DPkg::Lock::Timeout=300 install -y"     # automatic updates may be busy
        refresh="apt-get update"
        # WebKitGTK brings GTK and libsoup, whose own package names differ (libgtk-3-0t64 on
        # 32-bit ARM since Debian 13)
        run="make libwebkit2gtk-4.1-0 python3 adwaita-icon-theme glib-networking ca-certificates"
        dev="build-essential pkg-config libwebkit2gtk-4.1-dev"
        extra="mpv gstreamer1.0-plugins-base gstreamer1.0-plugins-good pkexec" ;;
    fedora)
        install="dnf install -y"; refresh=true
        run="make webkit2gtk4.1 gtk3 libsoup3 python3 adwaita-icon-theme glib-networking ca-certificates"
        dev="gcc pkgconf-pkg-config webkit2gtk4.1-devel"
        extra="mpv gstreamer1-plugins-base gstreamer1-plugins-good polkit" ;;
    alpine)
        install="apk add"; refresh="apk update"
        run="make webkit2gtk-4.1 gtk+3.0 libsoup3 python3 adwaita-icon-theme hicolor-icon-theme glib-networking ca-certificates bubblewrap xdg-dbus-proxy"
        dev="build-base pkgconf webkit2gtk-4.1-dev"
        extra="mpv gst-plugins-base gst-plugins-good gtk-update-icon-cache" ;;
    *)
        echo "This script knows Debian, antiX, Fedora, Alpine and postmarketOS. See README.md for what to install."
        exit 1 ;;
esac

# In one go: without sudo and doas, each as_root asks for root's password again. An extra that
# is unavailable is not fatal.
as_root sh -c "$refresh || echo 'Not every package source could be read; continuing.'
    $install $run || exit 1
    for p in $extra; do $install \$p || echo \"Could not install \$p; continuing.\"; done"

if [ "$compiled" ]; then
    if [ "$from" != . ]; then
        mkdir -p ext; cp $from/sparrow sparrow; cp $from/ext/sparrow-images.so ext/
    fi
    chmod +x sparrow
    # is it for this kind of processor, and does every library it wants exist here, in a new
    # enough version?
    if ! ldd ./sparrow >/dev/null 2>&1 || ldd -r ./sparrow 2>&1 | grep -qE "not found|undefined symbol"; then
        echo "The compiled program does not suit this system; compiling it here instead."
        compiled=
    fi
fi
if [ -z "$compiled" ]; then
    as_root $install $dev
    echo "Building (a few minutes on a slow computer)..."
    make clean
    make
fi
as_root make -C "$PWD" install-files
echo
echo "Done. Start Sparrow from the menu, or run: sparrow"
