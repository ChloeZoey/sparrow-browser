#!/bin/bash
# An Alpine Linux root, the base of postmarketOS, to build and run Sparrow on musl without
# root and without a phone: packages are installed with Alpine's own static apk inside a user
# namespace (bwrap), into ~/.cache/sparrow-alpine/<version>/root. Safe to run again.
#   tests/alpine-env.sh                 Alpine 3.25 (postmarketOS v26.12), x86_64
#   ALPINE=v3.24 tests/alpine-env.sh    postmarketOS v26.06
#   tests/alpine-env.sh run CMD...      runs CMD inside that root: the project is at /src (read
#                                       only), /build is a work folder of its own
#   tests/alpine-env.sh build           copies the sources to /build and runs make there
#   ALPINE_ARCH=aarch64 tests/alpine-env.sh    an ARM root, as libraries only (nothing in it
#                                       can run here)
#   tests/alpine-env.sh cross           builds for aarch64 with the x86_64 root's clang against
#                                       that ARM root: a compile and link check, no more
set -e
V=${ALPINE:-v3.25}; ARCH=${ALPINE_ARCH:-x86_64}
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$T")
B="${SPARROW_ALPINE:-$HOME/.cache/sparrow-alpine}/$V-$ARCH"; R="$B/root"
MIRROR=https://dl-cdn.alpinelinux.org/alpine/$V
FOREIGN=; [ "$ARCH" != "$(uname -m)" ] && FOREIGN=1
PKGS="build-base pkgconf python3 webkit2gtk-4.1-dev bubblewrap xdg-dbus-proxy mpv
      gst-plugins-base gst-plugins-good font-dejavu adwaita-icon-theme glib-networking
      ca-certificates abuild xvfb xdotool dbus-x11 mesa-dri-gallium clang lld file
      hicolor-icon-theme gtk-update-icon-cache phoc cage grim"
[ -n "$FOREIGN" ] && PKGS="build-base webkit2gtk-4.1-dev"

if [ ! -f "$B/ready" ]; then
    rm -rf "$B"; mkdir -p "$B/dl" "$R/etc/apk/keys"
    get() {     # the newest file of a package, from the index page of a repository; apk
                # itself for this machine (it fills an ARM root just as well)
        H=$(uname -m)
        f=$(curl -fsL "$MIRROR/$1/$H/" | grep -o "\"$2-[0-9][^\"]*\.apk\"" | tr -d '"' | sort -V | tail -1)
        [ -n "$f" ] || { echo "no $2 in $MIRROR/$1/$H" >&2; exit 1; }
        curl -fsL -o "$B/dl/$2.apk" "$MIRROR/$1/$H/$f"
    }
    get main apk-tools-static; get main alpine-keys
    tar -xzf "$B/dl/apk-tools-static.apk" -C "$B/dl" sbin/apk.static 2>/dev/null
    tar -xzf "$B/dl/alpine-keys.apk" -C "$B/dl" usr/share/apk/keys 2>/dev/null || \
        tar -xzf "$B/dl/alpine-keys.apk" -C "$B/dl" etc/apk/keys 2>/dev/null
    cp "$B"/dl/usr/share/apk/keys/$ARCH/*.pub "$R/etc/apk/keys/" 2>/dev/null || \
        cp "$B"/dl/etc/apk/keys/*.pub "$R/etc/apk/keys/"
    printf '%s\n' "$MIRROR/main" "$MIRROR/community" > "$R/etc/apk/repositories"
    # root inside a user namespace only: file owners other than root become root, which
    # nothing here minds
    apk() { bwrap --unshare-user --uid 0 --gid 0 --bind / / --dev /dev --proc /proc \
        "$B/dl/sbin/apk.static" --root "$R" --arch "$ARCH" --keys-dir "$R/etc/apk/keys" \
        --repositories-file "$R/etc/apk/repositories" --no-cache "$@"; }
    # a file owner or attribute that cannot be kept in a user namespace counts as an error:
    # what matters is that the packages are there
    apk --initdb --no-scripts --quiet add alpine-base $PKGS || true
    apk info -e webkit2gtk-4.1-dev >/dev/null || { echo "Alpine packages did not install" >&2; exit 1; }
    if [ -n "$FOREIGN" ]; then touch "$B/ready"; echo "Alpine $V ($ARCH) root: $R"; exit 0; fi
    # what the package scripts and triggers would have done that matters here (busybox's
    # commands, the file type database that GTK's picture loading needs, ...)
    bwrap --unshare-user --uid 0 --gid 0 --bind "$R" / --dev /dev --proc /proc \
        /bin/sh -c '/bin/busybox --install -s; update-mime-database /usr/share/mime;
                    for t in /usr/share/icons/*/; do gtk-update-icon-cache -q -t "$t" 2>/dev/null; done; update-ca-certificates >/dev/null 2>&1; gdk-pixbuf-query-loaders --update-cache 2>/dev/null;
                    glib-compile-schemas /usr/share/glib-2.0/schemas 2>/dev/null; fc-cache -f >/dev/null 2>&1; true'
    cp /etc/resolv.conf "$R/etc/resolv.conf"
    touch "$B/ready"
fi

inside() {
    mkdir -p "$B/build" "$HOME/.cache/sparrow-test-runs"
    bwrap --bind "$R" / --dev /dev --proc /proc --tmpfs /tmp \
        --ro-bind /tmp/.X11-unix /tmp/.X11-unix --ro-bind "$PROJ" /src --bind "$B/build" /build \
        --ro-bind /etc/resolv.conf /etc/resolv.conf --bind "$HOME/.cache/sparrow-test-runs" /runs \
        --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv HOME /runs --chdir /build "$@"
}
if [ "$1" = run ]; then shift; inside "$@"; exit; fi
if [ "$1" = cross ]; then
    S="${SPARROW_ALPINE:-$HOME/.cache/sparrow-alpine}/$V-aarch64/root"
    [ -d "$S/usr/include/webkitgtk-4.1" ] || { echo "no ARM root: ALPINE_ARCH=aarch64 $0"; exit 1; }
    mkdir -p "$B/cross"; rm -rf "$B/cross"/*
    (cd "$PROJ" && cp -r *.c *.h *.js Makefile sparrow.desktop icons light filters portal tools "$B/cross/")
    rm -f "$B"/cross/*.js.h
    bwrap --bind "$R" / --dev /dev --proc /proc --tmpfs /tmp --ro-bind "$S" /sysroot \
        --bind "$B/cross" /build --setenv PATH /usr/bin:/bin --chdir /build \
        --setenv PKG_CONFIG_SYSROOT_DIR /sysroot \
        --setenv PKG_CONFIG_LIBDIR /sysroot/usr/lib/pkgconfig:/sysroot/usr/share/pkgconfig \
        make -s CC="clang --target=aarch64-alpine-linux-musl --sysroot=/sysroot -fuse-ld=lld"
    file "$B/cross/sparrow" "$B/cross/ext/sparrow-images.so" 2>/dev/null || ls -la "$B/cross/sparrow"
    exit
fi
if [ "$1" = build ]; then
    rm -rf "$B/build"; mkdir -p "$B/build"
    (cd "$PROJ" && cp -r *.c *.h *.js Makefile sparrow.desktop icons light filters portal tools "$B/build/")
    rm -f "$B"/build/*.js.h
    inside make -s; exit
fi
echo "Alpine $V ($ARCH) root: $R"
