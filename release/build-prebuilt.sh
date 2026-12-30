#!/bin/bash
# Compiles the program put in the testers' zip, against Debian 12's libraries (WebKitGTK of
# bookworm, glibc 2.36), so that one build runs on Debian 12 / antiX 23 and anything newer.
# Needs no root: the Debian 12 packages are fetched and unpacked into
# ~/.cache/sparrow-bookworm (first time only, a few hundred MB). Run it on x86_64.
#   release/build-prebuilt.sh          for 64-bit PCs, into release/prebuilt
#   release/build-prebuilt.sh arm64    for 64-bit ARM (Raspberry Pi OS and Debian), into
#                                      release/prebuilt/arm64, with Debian's cross-compiler,
#                                      fetched and unpacked the same way
set -e
ARCH=${1:-amd64}
case $ARCH in
    amd64) T=x86_64-linux-gnu; suffix= ;;
    arm64) T=aarch64-linux-gnu; suffix=-arm64 ;;
    *) echo "amd64 or arm64"; exit 1 ;;
esac
REL=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$REL")      # not R: env.sh uses that name
B="${SPARROW_BOOKWORM:-$HOME/.cache/sparrow-bookworm}$suffix"; S="$B/root"
KEY=/usr/share/keyrings/debian-archive-keyring.gpg

# Debian 12's packages, whatever system this is
apt() { apt-get -o Dir::Etc::sourcelist="$B/etc/sources.list" -o Dir::Etc::sourceparts="$B/etc/parts" \
    -o Dir::Etc::preferences=/dev/null -o Dir::Etc::preferencesparts="$B/etc/parts" \
    -o Dir::State="$B" -o Dir::State::status="$B/status" -o Dir::State::lists="$B/lists" \
    -o Dir::Cache="$B" -o Dir::Cache::archives="$B/archives" -o APT::Architecture=$ARCH \
    -o APT::Architectures=$ARCH "$@"; }
if [ ! -f "$B/ready" ]; then
    rm -rf "$B"; mkdir -p "$B/lists/partial" "$B/archives/partial" "$B/etc/parts" "$S"
    : > "$B/status"                         # as if nothing at all were installed
    { echo "deb [signed-by=$KEY] http://deb.debian.org/debian bookworm main"
      echo "deb [signed-by=$KEY] http://deb.debian.org/debian bookworm-updates main"
      echo "deb [signed-by=$KEY] http://security.debian.org/debian-security bookworm-security main"
    } > "$B/etc/sources.list"
    apt update
    list=$(apt install --simulate --no-install-recommends libwebkit2gtk-4.1-dev libc6-dev \
               libgcc-12-dev | awk '/^Inst/{print $2}')
    (cd "$B/archives" && apt download $list)      # apt checks them against the signed lists
    # Debian 13 style layout first, so that nothing lands in a real /lib beside it
    for d in lib lib64 bin sbin; do mkdir -p "$S/usr/$d"; ln -s "usr/$d" "$S/$d"; done
    for f in "$B"/archives/*.deb; do dpkg-deb --fsys-tarfile "$f" | tar -x --keep-directory-symlink -C "$S"; done
    # links that name an absolute path must stay inside this folder
    find "$S" -type l -lname '/*' -print0 | while IFS= read -r -d '' l; do
        ln -sfn "$S$(readlink "$l")" "$l"
    done
    rm -rf "$B/archives" "$B/lists" "$B"/*cache.bin         # only the unpacked tree is needed
    touch "$B/ready"
fi

if [ $ARCH = amd64 ] && [ ! -e "$S/usr/bin/sh" ]; then      # a shell, for the tests on this tree
    mkdir -p "$B/lists/partial" "$B/archives/partial"; apt update
    (cd "$B/archives" && apt download dash && dpkg-deb --fsys-tarfile dash_*.deb | tar -x --keep-directory-symlink -C "$S")
    ln -sfn dash "$S/usr/bin/sh"; rm -rf "$B/archives" "$B/lists" "$B"/*cache.bin
fi

if [ $ARCH = arm64 ] && [ ! -f "$B/cross-ready" ]; then     # the compiler, from this system's Debian
    rm -rf "$B/cross" "$B/cross-debs"; mkdir -p "$B/cross" "$B/cross-debs"
    v=$(apt-cache depends gcc-aarch64-linux-gnu | sed -n 's/.*Depends: gcc-\([0-9]*\)-aarch64.*/\1/p' | head -1)
    (cd "$B/cross-debs" && apt-get download gcc-$v-aarch64-linux-gnu cpp-$v-aarch64-linux-gnu \
        binutils-aarch64-linux-gnu libgcc-$v-dev-arm64-cross gcc-$v-cross-base)
    for f in "$B"/cross-debs/*.deb; do dpkg-deb -x "$f" "$B/cross"; done
    ln -sfn aarch64-linux-gnu-gcc-$v "$B/cross/usr/bin/aarch64-linux-gnu-gcc"
    rm -rf "$B/cross-debs"; touch "$B/cross-ready"
fi

OUT="$B/build"; rm -rf "$OUT"; mkdir -p "$OUT"
cp -p "$PROJ"/{*.c,*.h,Makefile} "$OUT/"
cp -p "$PROJ"/*.js "$OUT/" ; rm -f "$OUT"/*.js.h
cp -rp "$PROJ/portal" "$PROJ/tools" "$OUT/"
export PKG_CONFIG_LIBDIR="$S/usr/lib/$T/pkgconfig:$S/usr/share/pkgconfig:$S/usr/lib/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$S"
if ! command -v pkg-config >/dev/null; then . "${SPARROW_DEV:-$HOME/.cache/sparrow-dev}/env.sh"
    export PKG_CONFIG_LIBDIR="$S/usr/lib/$T/pkgconfig:$S/usr/share/pkgconfig:$S/usr/lib/pkgconfig"
    export PKG_CONFIG_SYSROOT_DIR="$S"; fi

CC=gcc; tool=; DEST="$REL/prebuilt"
if [ $ARCH = arm64 ]; then
    CC="$B/cross/usr/bin/$T-gcc"; tool="$B/cross/usr/bin/$T-"; DEST="$REL/prebuilt/arm64"
    # its own libraries, beside the linker and assembler it runs
    export LD_LIBRARY_PATH="$B/cross/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export PATH="$B/cross/usr/bin:$PATH"
fi
make -C "$OUT" sparrow ext/sparrow-images.so CC="$CC --sysroot=$S" > "$B/build.log" 2>&1 ||
    { tail -30 "$B/build.log"; exit 1; }
rm -rf "$DEST/sparrow" "$DEST/ext"; mkdir -p "$DEST/ext"
"${tool}strip" -o "$DEST/sparrow" "$OUT/sparrow"
"${tool}strip" -o "$DEST/ext/sparrow-images.so" "$OUT/ext/sparrow-images.so"
chmod 755 "$DEST/sparrow"
newest=$("${tool}objdump" -T "$DEST/sparrow" "$DEST/ext/sparrow-images.so" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
echo "$ARCH: built for Debian 12 and newer (needs $newest at most); warnings: $(grep -c 'warning:' "$B/build.log")"
