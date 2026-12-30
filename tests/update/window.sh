#!/bin/bash
# The reminder of a new version (newer.h) and "Update now", with a Sparrow that is really installed, a newer one that is
# really compiled, and a pretend GitHub (site.py). Each part has a cage of its own: the whole system read only, a fresh
# work folder in the place of /usr/local, no network, no real settings. The parts run side by side.
#   tests/update/window.sh [part...]     parts: see parts.sh    (it names the folder with pictures and logs)
#   BIN_FILE=~/.cache/sparrow-torture/asan/sparrow-asan tests/update/window.sh     with the memory checks (tests/torture/build.sh first)
T=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); PROJ=$(dirname "$(dirname "$T")"); RUNS=$HOME/.cache/sparrow-test-runs; REAL=$HOME
mkdir -p "$HOME/.cache/sparrow"     # hidden in the cages, like the real settings; and their environment starts empty
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
N=$RUNS/update-new; mkdir -p "$N"
# the newer version: compiled again only when the sources have changed
sum=$(cd "$PROJ" && cat *.c [a-z]*.h *.js Makefile tools/*.py release/install.sh | sha256sum)
if [ "$sum" != "$(cat "$N/made-of" 2>/dev/null)" ]; then
    B=$(mktemp -d "$N/build.XXXXXX"); mkdir "$B/sparrow"
    (cd "$PROJ" && cp -r *.c *.h *.js Makefile sparrow.desktop icons light portal tools filters release/install.sh "$B/sparrow/")
    sed -i 's/^\(#define SPARROW_VERSION "\).*"/\19.8.7"/' "$B/sparrow/sparrow.c"
    make -s -C "$B/sparrow" sparrow ext/sparrow-images.so > "$N/make.log" 2>&1 || { tail "$N/make.log"; exit 1; }
    (cd "$B" && python3 -I -m zipfile -c "$N/new.zip" sparrow) && echo "$sum" > "$N/made-of"
fi
W=$(mktemp -d "$RUNS/update-window.XXXXXX"); mkdir "$W/pic"
make -s -C "$PROJ" install-files DESTDIR="$W/installed" PREFIX=/usr/local > "$W/make.log" 2>&1
[ "$BIN_FILE" ] && cp "$BIN_FILE" "$W/installed/usr/local/bin/sparrow-bin"
[ $# = 0 ] && set -- $(sed -n 's/^part_\([a-z]*\)().*/\1/p' "$T/parts.sh")
for part in "$@"; do
    D=$W/$part; mkdir -p "$D"/{home/.config/sparrow,vartmp,bin,local/sbin}; cp -a "$W/installed/usr/local/." "$D/local/"; cp "$N/new.zip" "$D/"
    printf '#!/bin/sh\necho "apt-get $*" >> /var/tmp/apt.log\n' > "$D/local/sbin/apt-get"; chmod +x "$D/local/sbin/apt-get"; cp "$D/local/sbin/apt-get" "$D/bin/"
    bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp --tmpfs "$HOME/.config" --tmpfs "$HOME/.local" --bind "$D" "$D" --bind "$W/pic" "$W/pic" \
        --ro-bind "$D/local/bin/sparrow-bin" /usr/bin/yes --bind "$D/local" /usr/local --bind "$D/vartmp" /var/tmp --unshare-user --uid 0 --unshare-net --unshare-pid --die-with-parent \
        --tmpfs "$REAL/.cache/sparrow" --tmpfs /run/user env -i LANG="$LANG" ASAN_OPTIONS=detect_leaks=0 HOME="$D/home" DEVENV="$DEV/env.sh" bash "$T/inside.sh" "$D" "$W/pic" "$PROJ" $part > "$W/$part.txt" 2>&1 & sleep 0.5
done; wait
for part in "$@"; do echo "== $part"; cat "$W/$part.txt"; done
echo "critical lines: $(cat "$W"/*/app.log | grep -c CRITICAL), memory errors: $(cat "$W"/*/app.log | grep -cE 'ERROR: AddressSanitizer|runtime error')"
echo "pictures and logs: $W"
