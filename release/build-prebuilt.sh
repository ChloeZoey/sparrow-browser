#!/bin/bash
# Compiles the program put in the testers' zip, against Debian 12's libraries (WebKitGTK of
# bookworm, glibc 2.36), so that one build runs on Debian 12 / antiX 23 and anything newer.
# Needs no root: the Debian 12 packages are fetched and unpacked into
# ~/.cache/sparrow-bookworm (first time only, a few hundred MB). x86_64 only.
set -e
REL=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$REL")      # not R: env.sh uses that name
B="${SPARROW_BOOKWORM:-$HOME/.cache/sparrow-bookworm}"; S="$B/root"
KEY=/usr/share/keyrings/debian-archive-keyring.gpg

if [ ! -f "$B/ready" ]; then
    rm -rf "$B"; mkdir -p "$B/lists/partial" "$B/archives/partial" "$B/etc/parts" "$S"
    : > "$B/status"                         # as if nothing at all were installed
    { echo "deb [signed-by=$KEY] http://deb.debian.org/debian bookworm main"
      echo "deb [signed-by=$KEY] http://deb.debian.org/debian bookworm-updates main"
      echo "deb [signed-by=$KEY] http://security.debian.org/debian-security bookworm-security main"
    } > "$B/etc/sources.list"
    apt() { apt-get -o Dir::Etc::sourcelist="$B/etc/sources.list" -o Dir::Etc::sourceparts="$B/etc/parts" \
        -o Dir::Etc::preferences=/dev/null -o Dir::Etc::preferencesparts="$B/etc/parts" \
        -o Dir::State="$B" -o Dir::State::status="$B/status" -o Dir::State::lists="$B/lists" \
        -o Dir::Cache="$B" -o Dir::Cache::archives="$B/archives" -o APT::Architecture=amd64 \
        -o APT::Architectures=amd64 "$@"; }
    apt update
    list=$(apt install --simulate --no-install-recommends libwebkit2gtk-4.1-dev libc6-dev \
               libgcc-12-dev | awk '/^Inst/{print $2}')
    (cd "$B/archives" && apt download $list)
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

OUT="$B/build"; rm -rf "$OUT"; mkdir -p "$OUT"
cp -p "$PROJ"/{*.c,*.h,Makefile} "$OUT/"
cp -p "$PROJ"/*.js "$OUT/" ; rm -f "$OUT"/*.js.h
cp -rp "$PROJ/portal" "$PROJ/tools" "$OUT/"
export PKG_CONFIG_LIBDIR="$S/usr/lib/x86_64-linux-gnu/pkgconfig:$S/usr/share/pkgconfig:$S/usr/lib/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$S"
if ! command -v pkg-config >/dev/null; then . "${SPARROW_DEV:-$HOME/.cache/sparrow-dev}/env.sh"
    export PKG_CONFIG_LIBDIR="$S/usr/lib/x86_64-linux-gnu/pkgconfig:$S/usr/share/pkgconfig:$S/usr/lib/pkgconfig"
    export PKG_CONFIG_SYSROOT_DIR="$S"; fi
make -C "$OUT" sparrow ext/sparrow-images.so CC="gcc --sysroot=$S" > "$B/build.log" 2>&1 ||
    { tail -30 "$B/build.log"; exit 1; }
rm -rf "$REL/prebuilt"; mkdir -p "$REL/prebuilt/ext"
strip -o "$REL/prebuilt/sparrow" "$OUT/sparrow"
strip -o "$REL/prebuilt/ext/sparrow-images.so" "$OUT/ext/sparrow-images.so"
chmod 755 "$REL/prebuilt/sparrow"
newest=$(objdump -T "$REL/prebuilt/sparrow" "$REL/prebuilt/ext/sparrow-images.so" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
echo "built for Debian 12 and newer (needs $newest at most); warnings: $(grep -c 'warning:' "$B/build.log")"
