#!/bin/sh
# Installs Sparrow for testing, on Debian, antiX and relatives, Fedora, or Alpine and
# postmarketOS.
#   sh install.sh              install what is needed, then Sparrow (already compiled
#                              where that suits this computer, else compiled here)
#   sh install.sh --build      always compile here
#   sh install.sh uninstall    remove Sparrow again (your settings are kept)
set -e
cd "$(dirname "$0")"

as_root() {
    if [ "$(id -u)" = 0 ]; then "$@"
    elif command -v sudo >/dev/null 2>&1; then sudo "$@"
    elif command -v doas >/dev/null 2>&1; then doas "$@"
    else                # one string for su: quote each word, the folder may be "sparrow (1)"
        words=
        for w in "$@"; do words="$words '$(printf %s "$w" | sed "s/'/'\\\\''/g")'"; done
        su -c "$words"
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

# The compiled program in this folder is for 64-bit PCs (Debian 12 / antiX 23 or newer, and
# Fedora). --build compiles it here instead.
compiled=
[ "$1" != --build ] && [ "$(uname -m)" = x86_64 ] && [ -f sparrow ] && [ -f ext/sparrow-images.so ] \
    && compiled=yes
# it is built for the usual C library (glibc); Alpine and postmarketOS use musl
ls /lib/ld-musl-* >/dev/null 2>&1 && compiled=

# packages: needed to run, needed only to compile, and extras Sparrow works without
case $family in
    debian)
        install="apt-get install -y"
        as_root apt-get update || echo "Not every package source could be read; continuing."
        run="make libwebkit2gtk-4.1-0 libgtk-3-0 libsoup-3.0-0 python3 adwaita-icon-theme glib-networking ca-certificates"
        dev="build-essential pkg-config libwebkit2gtk-4.1-dev"
        extra="mpv gstreamer1.0-plugins-base gstreamer1.0-plugins-good pkexec" ;;
    fedora)
        install="dnf install -y"
        run="make webkit2gtk4.1 gtk3 libsoup3 python3 adwaita-icon-theme glib-networking ca-certificates"
        dev="gcc pkgconf-pkg-config webkit2gtk4.1-devel"
        extra="mpv gstreamer1-plugins-base gstreamer1-plugins-good polkit" ;;
    alpine)
        install="apk add"; as_root apk update
        run="make webkit2gtk-4.1 gtk+3.0 libsoup3 python3 adwaita-icon-theme hicolor-icon-theme glib-networking ca-certificates bubblewrap xdg-dbus-proxy"
        dev="build-base pkgconf webkit2gtk-4.1-dev"
        extra="mpv gst-plugins-base gst-plugins-good gtk-update-icon-cache" ;;
    *)
        echo "This script knows Debian, antiX, Fedora, Alpine and postmarketOS. See README.md for what to install."
        exit 1 ;;
esac

as_root $install $run
# one that is unavailable is not fatal
for p in $extra; do as_root $install $p || echo "Could not install $p; continuing."; done

if [ "$compiled" ]; then
    chmod +x sparrow
    # does every library it wants exist here, in a new enough version?
    if ldd -r ./sparrow 2>&1 | grep -qE "not found|undefined symbol"; then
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
